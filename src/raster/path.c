/* SPDX-License-Identifier: MIT */
#include "raster/path.h"

#include <stdlib.h>
#include <string.h>

/* Grows *buf so it can hold `need` elements of `size` bytes. */
static int grow(void **buf, int *cap, int need, size_t size)
{
    if (need <= *cap) return 0;
    int ncap = *cap ? *cap : 16;
    while (ncap < need) ncap *= 2;
    void *nb = realloc(*buf, (size_t)ncap * size);
    if (!nb) return -1;
    *buf = nb;
    *cap = ncap;
    return 0;
}

void cc_path_init(CcPath *p) { memset(p, 0, sizeof *p); }

void cc_path_reset(CcPath *p)
{
    p->nverbs = 0;
    p->npts = 0;
    p->has_cur = 0;
    p->oom = 0;
}

void cc_path_free(CcPath *p)
{
    free(p->verbs);
    free(p->pts);
    cc_path_init(p);
}

static int push(CcPath *p, cc_verb v, const cc_pt *pts, int n)
{
    if (p->oom) return -1;
    if (grow((void **)&p->verbs, &p->verbs_cap, p->nverbs + 1, 1) ||
        grow((void **)&p->pts, &p->pts_cap, p->npts + n, sizeof(cc_pt))) {
        p->oom = 1;
        return -1;
    }
    p->verbs[p->nverbs++] = (unsigned char)v;
    for (int i = 0; i < n; i++) p->pts[p->npts++] = pts[i];
    return 0;
}

void cc_path_move_to(CcPath *p, double x, double y)
{
    cc_pt pt = { x, y };
    /* Consecutive move_to: replace the previous one. */
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CC_VERB_MOVE) {
        p->pts[p->npts - 1] = pt;
    } else if (push(p, CC_VERB_MOVE, &pt, 1)) {
        return;
    }
    p->cur = p->start = pt;
    p->has_cur = 1;
}

static void ensure_cur(CcPath *p, double x, double y)
{
    if (!p->has_cur) cc_path_move_to(p, x, y);
}

void cc_path_line_to(CcPath *p, double x, double y)
{
    ensure_cur(p, x, y);
    cc_pt pt = { x, y };
    if (push(p, CC_VERB_LINE, &pt, 1)) return;
    p->cur = pt;
}

void cc_path_cubic_to(CcPath *p, double c1x, double c1y, double c2x, double c2y,
                      double x, double y)
{
    ensure_cur(p, c1x, c1y);
    cc_pt pts[3] = { { c1x, c1y }, { c2x, c2y }, { x, y } };
    if (push(p, CC_VERB_CUBIC, pts, 3)) return;
    p->cur = pts[2];
}

void cc_path_quad_to(CcPath *p, double cx, double cy, double x, double y)
{
    ensure_cur(p, cx, cy);
    /* Exact degree elevation: c1 = p0 + 2/3 (c - p0), c2 = p1 + 2/3 (c - p1). */
    cc_pt p0 = p->cur;
    cc_path_cubic_to(p, p0.x + 2.0 / 3.0 * (cx - p0.x), p0.y + 2.0 / 3.0 * (cy - p0.y),
                     x + 2.0 / 3.0 * (cx - x), y + 2.0 / 3.0 * (cy - y), x, y);
}

void cc_path_close(CcPath *p)
{
    if (!p->has_cur) return;
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CC_VERB_CLOSE) return;
    if (push(p, CC_VERB_CLOSE, NULL, 0)) return;
    p->cur = p->start;
    /* After close, drawing continues from the sub-path start (a new sub-path
     * begins implicitly on the next line_to, as in PostScript). */
    p->has_cur = 0;
    cc_path_move_to(p, p->start.x, p->start.y);
}

void cc_path_arc(CcPath *p, double cx, double cy, double r, double a0, double a1)
{
    double sweep = a1 - a0;
    cc_pt s = { cx + r * cos(a0), cy + r * sin(a0) };
    if (p->has_cur && p->nverbs > 0 && p->verbs[p->nverbs - 1] != CC_VERB_MOVE)
        cc_path_line_to(p, s.x, s.y);
    else
        cc_path_move_to(p, s.x, s.y);
    if (r <= 0 || sweep == 0) return;

    int n = (int)ceil(fabs(sweep) / (CC_PI / 2) - 1e-9);
    if (n < 1) n = 1;
    double step = sweep / n;
    double k = 4.0 / 3.0 * tan(step / 4); /* control-point distance factor */
    double a = a0;
    for (int i = 0; i < n; i++) {
        double b = (i == n - 1) ? a1 : a + step;
        double ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b);
        cc_path_cubic_to(p, cx + r * (ca - k * sa), cy + r * (sa + k * ca),
                         cx + r * (cb + k * sb), cy + r * (sb - k * cb),
                         cx + r * cb, cy + r * sb);
        a = b;
    }
}

void cc_path_rect(CcPath *p, double x, double y, double w, double h)
{
    cc_path_move_to(p, x, y);
    cc_path_line_to(p, x + w, y);
    cc_path_line_to(p, x + w, y + h);
    cc_path_line_to(p, x, y + h);
    cc_path_close(p);
}

void cc_path_circle(CcPath *p, double cx, double cy, double r)
{
    p->has_cur = 0; /* start a fresh sub-path, no connecting line */
    cc_path_arc(p, cx, cy, r, 0, 2 * CC_PI);
    cc_path_close(p);
}

void cc_path_polygon(CcPath *p, const cc_pt *pts, int n)
{
    if (n <= 0) return;
    cc_path_move_to(p, pts[0].x, pts[0].y);
    for (int i = 1; i < n; i++) cc_path_line_to(p, pts[i].x, pts[i].y);
    cc_path_close(p);
}

/* ------------------------------------------------------------------------ */
/* Polysets and flattening                                                   */
/* ------------------------------------------------------------------------ */

void cc_polyset_init(cc_polyset *s) { memset(s, 0, sizeof *s); }

void cc_polyset_reset(cc_polyset *s)
{
    s->npts = 0;
    s->ncont = 0;
    s->oom = 0;
}

void cc_polyset_free(cc_polyset *s)
{
    free(s->pts);
    free(s->starts);
    free(s->closed);
    cc_polyset_init(s);
}

/* Drops the last contour if it has no points. */
static void drop_empty_last(cc_polyset *s)
{
    if (s->ncont > 0 && s->starts[s->ncont - 1] == s->npts) s->ncont--;
}

void cc_polyset_begin(cc_polyset *s)
{
    if (s->oom) return;
    drop_empty_last(s);
    int cap = s->cont_cap;
    if (grow((void **)&s->starts, &cap, s->ncont + 1, sizeof(int))) { s->oom = 1; return; }
    cap = s->cont_cap;
    if (grow((void **)&s->closed, &cap, s->ncont + 1, 1)) { s->oom = 1; return; }
    s->cont_cap = cap;
    s->starts[s->ncont] = s->npts;
    s->closed[s->ncont] = 0;
    s->ncont++;
}

void cc_polyset_add(cc_polyset *s, cc_pt p)
{
    if (s->oom) return;
    if (s->ncont == 0) cc_polyset_begin(s);
    if (s->npts > s->starts[s->ncont - 1]) {
        cc_pt q = s->pts[s->npts - 1];
        if (q.x == p.x && q.y == p.y) return;
    }
    if (grow((void **)&s->pts, &s->pts_cap, s->npts + 1, sizeof(cc_pt))) { s->oom = 1; return; }
    s->pts[s->npts++] = p;
}

void cc_polyset_set_closed(cc_polyset *s, int closed)
{
    if (s->ncont == 0) return;
    int i = s->ncont - 1;
    /* A closed contour does not repeat its first point at the end. */
    if (closed) {
        int st = s->starts[i];
        while (s->npts - st > 1 && s->pts[s->npts - 1].x == s->pts[st].x &&
               s->pts[s->npts - 1].y == s->pts[st].y)
            s->npts--;
    }
    s->closed[i] = (unsigned char)(closed != 0);
}

static void flatten_cubic(cc_polyset *out, cc_pt p0, cc_pt p1, cc_pt p2, cc_pt p3, double tol)
{
    /* Wang's formula: n = ceil(sqrt(3*2/8 * L / tol)),
     * L = max |p_i - 2 p_{i+1} + p_{i+2}|. */
    double ax = p0.x - 2 * p1.x + p2.x, ay = p0.y - 2 * p1.y + p2.y;
    double bx = p1.x - 2 * p2.x + p3.x, by = p1.y - 2 * p2.y + p3.y;
    /* (fmax and ceil spelled out: they are library calls on x86-64 without
     * SSE4.1; the same results) */
    double la = ax * ax + ay * ay, lb = bx * bx + by * by;
    double L = sqrt(la > lb || lb != lb ? la : lb);
    double v = sqrt(0.75 * L / tol);
    int n;
    if (v > 512) {
        n = 512;
    } else {
        n = (int)v;
        n += v > n;
    }
    if (n < 1) n = 1;
    for (int i = 1; i <= n; i++) {
        double t = (double)i / n, u = 1 - t;
        double b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
        cc_pt q = { b0 * p0.x + b1 * p1.x + b2 * p2.x + b3 * p3.x,
                    b0 * p0.y + b1 * p1.y + b2 * p2.y + b3 * p3.y };
        if (i == n) q = p3; /* exact end point */
        cc_polyset_add(out, q);
    }
}

void cc_path_flatten(const CcPath *p, cc_affine m, double tol, cc_polyset *out)
{
    if (tol <= 0) tol = CC_FLATTEN_TOL;
    int k = 0;
    /* A contour starts only when something is drawn after a move, so a bare
     * move (e.g. the implicit one after close) never yields a stray point. */
    int open = 0;
    cc_pt last = { 0, 0 };
    for (int i = 0; i < p->nverbs; i++) {
        cc_verb v = (cc_verb)p->verbs[i];
        if ((v == CC_VERB_LINE || v == CC_VERB_CUBIC) && !open) {
            cc_polyset_begin(out);
            cc_polyset_add(out, last);
            open = 1;
        }
        switch (v) {
        case CC_VERB_MOVE:
            last = cc_affine_apply(m, p->pts[k++]);
            open = 0;
            break;
        case CC_VERB_LINE:
            last = cc_affine_apply(m, p->pts[k++]);
            cc_polyset_add(out, last);
            break;
        case CC_VERB_CUBIC: {
            cc_pt c1 = cc_affine_apply(m, p->pts[k]);
            cc_pt c2 = cc_affine_apply(m, p->pts[k + 1]);
            cc_pt e = cc_affine_apply(m, p->pts[k + 2]);
            k += 3;
            flatten_cubic(out, last, c1, c2, e, tol);
            last = e;
            break;
        }
        case CC_VERB_CLOSE:
            if (open) cc_polyset_set_closed(out, 1);
            open = 0;
            break;
        }
    }
    drop_empty_last(out);
}
