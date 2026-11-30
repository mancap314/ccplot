/* SPDX-License-Identifier: MIT */
#include "raster/raster.h"
#include "raster/simd.h"

#include <stdlib.h>
#include <string.h>

void cc_mask_init(cc_mask *m) { memset(m, 0, sizeof *m); }

void cc_mask_free(cc_mask *m)
{
    int simd = m->simd, wy0 = m->win_y0, wy1 = m->win_y1;
    free(m->cov);
    cc_mask_init(m);
    m->simd = simd, m->win_y0 = wy0, m->win_y1 = wy1;
}

/* floor() and ceil() of a finite value in int range, without the library
 * call they are on x86-64 without SSE4.1; the same results. */
static inline int ifloor(double v)
{
    int i = (int)v;
    return i - (v < i);
}
static inline int iceil(double v)
{
    int i = (int)v;
    return i + (v > i);
}

/*
 * Accumulates the signed area of edge (x0,y0)-(x1,y1), in mask-local
 * coordinates with 0 <= x <= w, into rows [r0, r1), stored from row r0.
 * This is the coverage-accumulation scheme popularised by font-rs
 * (R. Levien).
 */
static void acc_line(float *acc, int stride, int w, int r0, int r1, double x0, double y0, double x1, double y1)
{
    if (y0 == y1) return;
    double dir = 1.0;
    if (y0 > y1) {
        double t;
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
        dir = -1.0;
    }
    double dxdy = (x1 - x0) / (y1 - y0);
    int ys = ifloor(y0);
    int ye = iceil(y1);
    if (ys < r0) ys = r0;
    if (ye > r1) ye = r1;
    for (int y = ys; y < ye; y++) {
        double ya = y > y0 ? y : y0;
        double yb = y + 1 < y1 ? y + 1 : y1;
        double dy = yb - ya;
        if (dy <= 0) continue;
        double xa = x0 + (ya - y0) * dxdy;
        double xb = x0 + (yb - y0) * dxdy;
        /* guard against rounding just outside [0, w] */
        if (xa < 0) xa = 0; else if (xa > w) xa = w;
        if (xb < 0) xb = 0; else if (xb > w) xb = w;
        double d = dy * dir;
        double xl = xa < xb ? xa : xb, xr = xa < xb ? xb : xa;
        float *row = acc + (size_t)(y - r0) * stride;
        int xli = ifloor(xl);
        int xri = iceil(xr);
        if (xri <= xli + 1) {
            /* the edge stays within one pixel column */
            double xm = 0.5 * (xa + xb) - xli;
            row[xli] += (float)(d * (1.0 - xm));
            row[xli + 1] += (float)(d * xm);
        } else {
            double s = 1.0 / (xr - xl);
            double x0f = xl - xli;
            double a0 = 0.5 * s * (1.0 - x0f) * (1.0 - x0f);
            double x1f = xr - xri + 1.0;
            double am = 0.5 * s * x1f * x1f;
            row[xli] += (float)(d * a0);
            if (xri == xli + 2) {
                row[xli + 1] += (float)(d * (1.0 - a0 - am));
            } else {
                double a1 = s * (1.5 - x0f);
                row[xli + 1] += (float)(d * (a1 - a0));
                for (int xi = xli + 2; xi < xri - 1; xi++) row[xi] += (float)(d * s);
                double a2 = a1 + (xri - xli - 3) * s;
                row[xri - 1] += (float)(d * (1.0 - a2 - am));
            }
            row[xri] += (float)(d * am);
        }
    }
}

/* Adds an edge, clipping it horizontally to [0, w]. Parts left of 0 become
 * vertical edges at x = 0, which is exact for the accumulation: they would
 * only have added to cells left of the mask. Parts right of w are dropped,
 * since they never affect pixels < w. */
static void add_edge(float *acc, int stride, int w, int r0, int r1, double x0, double y0, double x1, double y1)
{
    if (y0 == y1) return;
    if (x0 >= w && x1 >= w) return;
    if (x0 <= 0 && x1 <= 0) {
        acc_line(acc, stride, w, r0, r1, 0, y0, 0, y1);
        return;
    }
    if (x0 >= 0 && x0 <= w && x1 >= 0 && x1 <= w) {
        /* inside [0, w]: no split point lies strictly between the ends, so
         * this is the one-piece case below, without its divisions */
        double xm = 0.5 * (x0 + x1);
        if (xm >= w) return;
        if (xm <= 0) x0 = x1 = 0;
        acc_line(acc, stride, w, r0, r1, x0, y0, x1, y1);
        return;
    }
    /* split points at x = 0 and x = w, as parameters t in (0,1) */
    double ts[4];
    int nt = 0;
    ts[nt++] = 0;
    double dx = x1 - x0;
    if (dx != 0) {
        double t0 = (0 - x0) / dx, tw = (w - x0) / dx;
        double a = t0 < tw ? t0 : tw, b = t0 < tw ? tw : t0;
        if (a > 0 && a < 1) ts[nt++] = a;
        if (b > 0 && b < 1) ts[nt++] = b;
    }
    ts[nt++] = 1;
    for (int i = 0; i + 1 < nt; i++) {
        double ta = ts[i], tb = ts[i + 1];
        double xa = x0 + dx * ta, ya = y0 + (y1 - y0) * ta;
        double xb = x0 + dx * tb, yb = y0 + (y1 - y0) * tb;
        if (i == 0) { xa = x0; ya = y0; }
        if (i + 2 == nt) { xb = x1; yb = y1; }
        double xm = 0.5 * (xa + xb);
        if (xm >= w) continue;
        if (xm <= 0) { xa = 0; xb = 0; }
        acc_line(acc, stride, w, r0, r1, xa, ya, xb, yb);
    }
}

/* Fraction of the unit interval [i, i+1) inside [lo, hi). */
static float span_frac(int i, double lo, double hi)
{
    double a = i > lo ? i : lo, b = i + 1 < hi ? i + 1 : hi;
    return b > a ? (float)(b - a) : 0.0f;
}

int cc_raster_coverage(const cc_polyset *s, cc_rect clip, cc_fill_rule rule, cc_mask *m)
{
    m->w = m->h = 0;
    if (s->npts == 0 || cc_rect_empty(clip)) return 0;

    cc_rect bb = { INFINITY, INFINITY, -INFINITY, -INFINITY };
    for (int i = 0; i < s->npts; i++) {
        cc_pt p = s->pts[i];
        if (!(p.x == p.x) || !(p.y == p.y)) return 0; /* NaN guard */
        if (p.x < bb.x0) bb.x0 = p.x;
        if (p.y < bb.y0) bb.y0 = p.y;
        if (p.x > bb.x1) bb.x1 = p.x;
        if (p.y > bb.y1) bb.y1 = p.y;
    }
    cc_rect r = cc_rect_intersect(bb, clip);
    if (cc_rect_empty(r)) return 0;

    int X0 = (int)floor(r.x0), Y0 = (int)floor(r.y0);
    int X1 = (int)ceil(r.x1), Y1 = (int)ceil(r.y1);
    int w = X1 - X0, h = Y1 - Y0;
    if (w <= 0 || h <= 0) return 0;
    int stride = w + 2;
    /* a band: only its rows, in the full mask's coordinates */
    int r0 = 0, r1 = h;
    if (m->win_y1 > m->win_y0) {
        if (m->win_y0 > Y0) r0 = m->win_y0 - Y0;
        if (m->win_y1 < Y0 + h) r1 = m->win_y1 - Y0;
        if (r1 <= r0) return 0;
    }
    int nh = r1 - r0;
    size_t need = (size_t)stride * nh;
    if (need > m->cap) {
        float *nb = realloc(m->cov, need * sizeof(float));
        if (!nb) return -1;
        m->cov = nb;
        m->cap = need;
    }
    memset(m->cov, 0, need * sizeof(float));
    m->x0 = X0; m->y0 = Y0 + r0; m->w = w; m->h = nh; m->stride = stride;

    for (int c = 0; c < s->ncont; c++) {
        int st = s->starts[c], n = cc_polyset_contour_len(s, c);
        if (n < 3) continue; /* no area */
        for (int i = 0; i < n; i++) {
            cc_pt a = s->pts[st + i], b = s->pts[st + (i + 1) % n];
            add_edge(m->cov, stride, w, r0, r1, a.x - X0, a.y - Y0, b.x - X0, b.y - Y0);
        }
    }

    /* Prefix sums -> coverage, then fractional clip edges (only the first
     * and last rows and columns can be cut: the box lies inside the clip) */
    if (rule == CC_FILL_NONZERO) {
        float fxa = span_frac(X0, clip.x0, clip.x1), fxb = span_frac(X0 + w - 1, clip.x0, clip.x1);
        float fya = span_frac(m->y0, clip.y0, clip.y1), fyb = span_frac(m->y0 + nh - 1, clip.y0, clip.y1);
        cc_simd_coverage_nonzero(m->simd, m->cov, stride, w, nh, fxa, fxb, fya, fyb);
        for (int y = 0; y < nh; y++) m->cov[(size_t)y * stride + w] = m->cov[(size_t)y * stride + w + 1] = 0.0f;
        return 1;
    }
    for (int y = 0; y < nh; y++) {
        float *row = m->cov + (size_t)y * stride;
        float fy = span_frac(m->y0 + y, clip.y0, clip.y1);
        float run = 0.0f;
        for (int x = 0; x < w; x++) {
            run += row[x];
            float a = run < 0 ? -run : run;
            float cov;
            if (rule == CC_FILL_EVENODD) {
                float f = a - 2.0f * floorf(a * 0.5f);
                cov = f <= 1.0f ? f : 2.0f - f;
            } else {
                cov = a < 1.0f ? a : 1.0f;
            }
            if (x == 0 || x == w - 1) cov *= span_frac(X0 + x, clip.x0, clip.x1);
            row[x] = cov * fy;
        }
        row[w] = row[w + 1] = 0.0f;
    }
    return 1;
}
