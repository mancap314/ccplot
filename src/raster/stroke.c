/* SPDX-License-Identifier: MIT */
#include "raster/stroke.h"
#include "draw/dlist.h"

#include <stdlib.h>
#include <string.h>

/*
 * Outline stroker. Each open contour becomes one closed outline: the left
 * offset forwards, the end cap, the right offset backwards, the start cap.
 * Each closed contour becomes two loops, outer and inner, traversed in
 * opposite directions. Every outline has the same rotational sense whatever
 * the drawing direction, so crossings and overlapping sub-paths sum to
 * |winding| >= 1 and a non-zero fill gives their union. Inner joins pivot
 * through the vertex, which keeps the winding positive there too.
 *
 * Outlines have negative shoelace area. Dots are emitted the same way.
 */

cc_stroke_style cc_stroke_style_default(double width)
{
    cc_stroke_style st;
    memset(&st, 0, sizeof st);
    st.width = width;
    st.cap = CC_CAP_ROUND;
    st.join = CC_JOIN_ROUND;
    st.miter_limit = 10.0;
    return st;
}

static inline cc_pt pt(double x, double y)
{
    cc_pt p = { x, y };
    return p;
}

static inline cc_pt add_scaled(cc_pt a, cc_pt v, double k) { return pt(a.x + v.x * k, a.y + v.y * k); }

static inline cc_pt normal_of(cc_pt d) { return pt(-d.y, d.x); }

static cc_pt unit_dir(cc_pt a, cc_pt b)
{
    double dx = b.x - a.x, dy = b.y - a.y, len = sqrt(dx * dx + dy * dy);
    return pt(dx / len, dy / len);
}

/* Number of chords for an arc of radius r and |sweep| radians. */
static int arc_segments(double r, double sweep)
{
    double tol = CC_FLATTEN_TOL;
    double step = r > tol ? 2.0 * acos(1.0 - tol / r) : CC_PI / 2;
    /* the 1e-9 keeps sweeps that are exact multiples of a step (right-angle
     * joins) from gaining a chord through rounding, which depends on where
     * the shape is: the result does not change when the shape moves */
    int n = (int)ceil(sweep / step - 1e-9);
    int nmin = (int)ceil(sweep / (CC_PI / 4) - 1e-9);
    if (n < nmin) n = nmin;
    if (n < 1) n = 1;
    if (n > 1024) n = 1024;
    return n;
}

/*
 * Emits an arc around c from direction `from` to direction `to` (unit
 * vectors). The shorter way is taken unless the sweep is ~180 degrees; then
 * the arc passes through direction `through`. Intermediate vertices sit on an
 * area-preserving radius, so the chord polygon has the true sector area.
 */
static void emit_arc(cc_polyset *out, cc_pt c, double r, cc_pt from, cc_pt to, cc_pt through)
{
    double a0 = atan2(from.y, from.x), a1 = atan2(to.y, to.x);
    double sweep = a1 - a0;
    while (sweep > CC_PI) sweep -= 2 * CC_PI;
    while (sweep <= -CC_PI) sweep += 2 * CC_PI;
    if (fabs(sweep) > CC_PI - 1e-3) {
        double am = a0 + sweep / 2;
        if (cos(am) * through.x + sin(am) * through.y < 0)
            sweep += sweep > 0 ? -2 * CC_PI : 2 * CC_PI;
    }
    int n = arc_segments(r, fabs(sweep));
    if (n < 2) n = 2;
    double step = sweep / n, as = fabs(step);
    /* The end vertices stay on radius r (they meet the offset lines). The n-1
     * intermediate ones use radius rr chosen so the fan of n triangles around
     * c has exactly the sector's area:
     *   sin(step)/2 * (2 r rr + (n-2) rr^2) = r^2 n step / 2              */
    double rr = r;
    if (as > 1e-9) {
        double K = n * as / sin(as);
        rr = n == 2 ? r * K / 2.0 : r * (sqrt(1.0 + (n - 2) * K) - 1.0) / (n - 2);
    }
    cc_polyset_add(out, add_scaled(c, from, r));
    for (int i = 1; i < n; i++) {
        double a = a0 + step * i;
        cc_polyset_add(out, pt(c.x + rr * cos(a), c.y + rr * sin(a)));
    }
    cc_polyset_add(out, add_scaled(c, to, r));
}

/* A full dot (zero-length sub-path), negative shoelace area like outlines. */
static void emit_dot(cc_polyset *out, cc_pt c, double hw, cc_line_cap cap)
{
    if (cap == CC_CAP_BUTT) return;
    cc_polyset_begin(out);
    if (cap == CC_CAP_SQUARE) {
        cc_polyset_add(out, pt(c.x - hw, c.y - hw));
        cc_polyset_add(out, pt(c.x - hw, c.y + hw));
        cc_polyset_add(out, pt(c.x + hw, c.y + hw));
        cc_polyset_add(out, pt(c.x + hw, c.y - hw));
    } else {
        int n = arc_segments(hw, 2 * CC_PI);
        if (n < 8) n = 8;
        double step = 2 * CC_PI / n;
        double rr = hw * sqrt(step / sin(step));
        for (int i = 0; i < n; i++) {
            double a = -step * i; /* decreasing angle: negative area */
            cc_polyset_add(out, pt(c.x + rr * cos(a), c.y + rr * sin(a)));
        }
    }
    cc_polyset_set_closed(out, 1);
}

/* Join at v (path prev -> v -> next) on the +normal side of travel. Emits the
 * end of the incoming offset, the join geometry, and the start of the
 * outgoing offset. */
static void emit_join(cc_polyset *out, cc_pt prev, cc_pt v, cc_pt next, double hw,
                      cc_line_join join, double miter_limit)
{
    cc_pt din = unit_dir(prev, v), dout = unit_dir(v, next);
    cc_pt nin = normal_of(din), nout = normal_of(dout);
    cc_pt A = add_scaled(v, nin, hw), B = add_scaled(v, nout, hw);
    double cross = din.x * dout.y - din.y * dout.x;
    double dot = din.x * dout.x + din.y * dout.y;
    if (fabs(cross) < 1e-12 && dot > 0) { /* collinear */
        cc_polyset_add(out, A);
        return;
    }
    if (cross > 0) { /* turning towards +normal: inner side */
        /* Where both segments are long enough, the inner offsets meet at
         * P = v + hw (nin + nout) / (1 + dot), at distance hw tan(theta/2)
         * from v along each segment. Emitting P avoids a winding-2 overlap
         * at the inner corner, which would over-cover its edge pixels. */
        double t = 1.0 + dot > 1e-12 ? hw * cross / (1.0 + dot) : INFINITY;
        double lin = hypot(v.x - prev.x, v.y - prev.y);
        double lout = hypot(next.x - v.x, next.y - v.y);
        if (t <= 0.5 * lin && t <= 0.5 * lout) {
            double k = hw / (1.0 + dot);
            cc_polyset_add(out, pt(v.x + k * (nin.x + nout.x), v.y + k * (nin.y + nout.y)));
            return;
        }
        /* short segments or very sharp turn: pivot through the vertex */
        cc_polyset_add(out, A);
        cc_polyset_add(out, v);
        cc_polyset_add(out, B);
        return;
    }
    switch (join) {
    case CC_JOIN_ROUND:
        emit_arc(out, v, hw, nin, nout, din);
        break;
    case CC_JOIN_MITER: {
        double cos_half = sqrt(0.5 * (1.0 + dot));
        cc_polyset_add(out, A);
        if (cos_half > 1e-9 && 1.0 / cos_half <= miter_limit) {
            cc_pt m = pt(nin.x + nout.x, nin.y + nout.y);
            double ml = sqrt(m.x * m.x + m.y * m.y);
            cc_polyset_add(out, add_scaled(v, pt(m.x / ml, m.y / ml), hw / cos_half));
        }
        cc_polyset_add(out, B);
        break;
    }
    case CC_JOIN_BEVEL:
        cc_polyset_add(out, A);
        cc_polyset_add(out, B);
        break;
    }
}

/* Cap at end point e, travel direction d (pointing out of the line). Goes
 * from the +normal offset to the -normal offset. */
static void emit_cap(cc_polyset *out, cc_pt e, cc_pt d, double hw, cc_line_cap cap)
{
    cc_pt n = normal_of(d), mn = pt(-n.x, -n.y);
    switch (cap) {
    case CC_CAP_BUTT:
        cc_polyset_add(out, add_scaled(e, n, hw));
        cc_polyset_add(out, add_scaled(e, mn, hw));
        break;
    case CC_CAP_SQUARE: {
        cc_pt f = add_scaled(e, d, hw);
        cc_polyset_add(out, add_scaled(e, n, hw));
        cc_polyset_add(out, add_scaled(f, n, hw));
        cc_polyset_add(out, add_scaled(f, mn, hw));
        cc_polyset_add(out, add_scaled(e, mn, hw));
        break;
    }
    case CC_CAP_ROUND:
        emit_arc(out, e, hw, n, mn, d);
        break;
    }
}

/* One side of an open polyline q[0..m-1], with offsets on the +normal side of
 * travel, from the first vertex to the last (exclusive of caps). */
static void emit_side(cc_polyset *out, const cc_pt *q, int m, int reverse, double hw,
                      cc_line_join join, double miter_limit)
{
#define Q(i) (reverse ? q[m - 1 - (i)] : q[(i)])
    cc_pt d0 = unit_dir(Q(0), Q(1));
    cc_polyset_add(out, add_scaled(Q(0), normal_of(d0), hw));
    for (int i = 1; i < m - 1; i++)
        emit_join(out, Q(i - 1), Q(i), Q(i + 1), hw, join,
                  miter_limit);
#undef Q
}

/* Copies contour c into *buf without near-duplicate points; returns count. */
static int clean_contour(const cc_polyset *in, int c, cc_pt **buf, int *cap)
{
    int n = cc_polyset_contour_len(in, c);
    if (n > *cap) {
        cc_pt *nb = realloc(*buf, (size_t)n * sizeof(cc_pt));
        if (!nb) return -1;
        *buf = nb;
        *cap = n;
    }
    const cc_pt *p = in->pts + in->starts[c];
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (m > 0 && fabs(p[i].x - (*buf)[m - 1].x) < 1e-9 && fabs(p[i].y - (*buf)[m - 1].y) < 1e-9)
            continue;
        (*buf)[m++] = p[i];
    }
    if (in->closed[c])
        while (m > 1 && fabs((*buf)[m - 1].x - (*buf)[0].x) < 1e-9 &&
               fabs((*buf)[m - 1].y - (*buf)[0].y) < 1e-9)
            m--;
    return m;
}

void cc_stroke_polyset(const cc_polyset *in, double width, cc_line_cap cap,
                       cc_line_join join, double miter_limit, cc_polyset *out)
{
    if (!(width > 0)) return;
    double hw = 0.5 * width;
    if (miter_limit <= 0) miter_limit = 10.0;
    cc_pt *q = NULL;
    int qcap = 0;

    for (int c = 0; c < in->ncont; c++) {
        int m = clean_contour(in, c, &q, &qcap);
        if (m <= 0) continue;
        if (m == 1) {
            emit_dot(out, q[0], hw, cap);
            continue;
        }
        if (in->closed[c] && m > 2) {
            /* two loops in opposite directions: outer and inner offsets */
            for (int side = 0; side < 2; side++) {
                cc_polyset_begin(out);
                for (int i = 0; i < m; i++) {
                    int ip = side ? (m - i + 1) % m : (i + m - 1) % m; /* prev */
                    int ic = side ? (m - i) % m : i;                   /* current */
                    int in_ = side ? (m - i - 1 + m) % m : (i + 1) % m; /* next */
                    emit_join(out, q[ip], q[ic], q[in_], hw,
                              join, miter_limit);
                }
                cc_polyset_set_closed(out, 1);
            }
            continue;
        }
        /* open: left side, end cap, right side (backwards), start cap */
        cc_polyset_begin(out);
        emit_side(out, q, m, 0, hw, join, miter_limit);
        emit_cap(out, q[m - 1], unit_dir(q[m - 2], q[m - 1]), hw, cap);
        emit_side(out, q, m, 1, hw, join, miter_limit);
        emit_cap(out, q[0], unit_dir(q[1], q[0]), hw, cap);
        cc_polyset_set_closed(out, 1);
    }
    free(q);
}

/* ------------------------------------------------------------------------ */
/* Dashes                                                                    */
/* ------------------------------------------------------------------------ */

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int cc_stroke_set_linetype(cc_stroke_style *st, const char *lty)
{
    static const char *names[] = { "blank", "solid", "dashed", "dotted",
                                   "dotdash", "longdash", "twodash" };
    static const char *codes[] = { NULL, "", "44", "13", "1343", "73", "2262" };
    st->ndash = 0;
    if (!lty) return -1;
    const char *hex = NULL;
    for (int i = 0; i < 7; i++) {
        char num[2] = { (char)('0' + i), 0 };
        if (strcmp(lty, names[i]) == 0 || strcmp(lty, num) == 0) {
            if (i == 0) return 1;
            hex = codes[i];
            break;
        }
    }
    if (!hex) hex = lty;
    size_t n = strlen(hex);
    if (n == 0) return 0; /* solid */
    if (n % 2 != 0 || n > 8) return -1;
    double unit = st->width > 1.0 ? st->width : 1.0;
    double d[8];
    for (size_t i = 0; i < n; i++) {
        int v = hexval(hex[i]);
        if (v <= 0) return -1; /* R rejects 0 digits too */
        d[i] = v * unit;
    }
    for (size_t i = 0; i < n; i++) st->dashes[i] = d[i];
    st->ndash = (int)n;
    return 0;
}

void cc_dash_polyset(const cc_polyset *in, const double *dashes, int ndash, double offset,
                     cc_polyset *out)
{
    double total = 0;
    for (int i = 0; i < ndash; i++) total += dashes[i] > 0 ? dashes[i] : 0;
    if (ndash <= 0 || !(total > 1e-6)) { /* degenerate pattern: solid */
        for (int c = 0; c < in->ncont; c++) {
            cc_polyset_begin(out);
            const cc_pt *p = in->pts + in->starts[c];
            int n = cc_polyset_contour_len(in, c);
            for (int i = 0; i < n; i++) cc_polyset_add(out, p[i]);
            cc_polyset_set_closed(out, in->closed[c]);
        }
        return;
    }
    for (int c = 0; c < in->ncont; c++) {
        const cc_pt *p = in->pts + in->starts[c];
        int n = cc_polyset_contour_len(in, c);
        int nseg = in->closed[c] ? n : n - 1;
        if (n < 2) continue;

        /* phase: which dash we are in and how much of it remains */
        int k = 0, on = 1;
        double rem = dashes[0] > 0 ? dashes[0] : 0;
        double off = fmod(offset, total);
        if (off < 0) off += total;
        while (off > 0) {
            if (off >= rem) {
                off -= rem;
                k = (k + 1) % ndash;
                rem = dashes[k] > 0 ? dashes[k] : 0;
                on = !on;
            } else {
                rem -= off;
                off = 0;
            }
        }
        if (on) {
            cc_polyset_begin(out);
            cc_polyset_add(out, p[0]);
        }
        for (int i = 0; i < nseg; i++) {
            cc_pt a = p[i], b = p[(i + 1) % n];
            double len = hypot(b.x - a.x, b.y - a.y), pos = 0;
            while (len - pos > rem) { /* strict: no empty dash at a contour end */
                pos += rem;
                double t = len > 0 ? pos / len : 0;
                cc_pt q = { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
                if (on) {
                    cc_polyset_add(out, q); /* end of an "on" dash */
                } else {
                    cc_polyset_begin(out); /* start of the next "on" dash */
                    cc_polyset_add(out, q);
                }
                on = !on;
                k = (k + 1) % ndash;
                rem = dashes[k] > 0 ? dashes[k] : 0;
            }
            rem -= len - pos;
            if (on) cc_polyset_add(out, b);
        }
    }
}

void cc_canvas_stroke_path(CcCanvas *cv, const CcPath *p, const cc_stroke_style *st,
                           cc_rgba c)
{
    if (cv->rec) {
        cc_dl_stroke(cv->rec, p, st, c);
        return;
    }
    const cc_gstate *gs = cc_canvas_state(cv);
    double scale = cc_affine_scale_factor(gs->m);
    /* how far the outline reaches from the path: half the width, times the
     * miter limit for miter joins (square caps reach sqrt 2) */
    double reach = 0.5 * st->width * scale * (st->miter_limit > 1.5 ? st->miter_limit : 1.5) + 2;
    if (cc_canvas_misses_band(cv, p, reach)) return;
    cc_polyset *flat = &cv->scratch_poly;
    cc_polyset *outline = &cv->scratch_poly2;
    cc_polyset_reset(flat);
    cc_polyset_reset(outline);
    cc_path_flatten(p, gs->m, CC_FLATTEN_TOL, flat);
    if (st->ndash > 0) {
        double d[CC_MAX_DASHES];
        int nd = st->ndash < CC_MAX_DASHES ? st->ndash : CC_MAX_DASHES;
        for (int i = 0; i < nd; i++) d[i] = st->dashes[i] * scale;
        cc_polyset dashed;
        cc_polyset_init(&dashed);
        cc_dash_polyset(flat, d, nd, st->dash_offset * scale, &dashed);
        cc_stroke_polyset(&dashed, st->width * scale, st->cap, st->join, st->miter_limit,
                          outline);
        cc_polyset_free(&dashed);
    } else {
        cc_stroke_polyset(flat, st->width * scale, st->cap, st->join, st->miter_limit,
                          outline);
    }
    cc_canvas_fill_polyset(cv, outline, CC_FILL_NONZERO, c);
}
