/*
 * stat_contour (ggplot2's StatContour): isolines of z on an x/y grid by
 * marching squares, as isoband::isolines computes them.
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Breaks                                                                   */
/* ------------------------------------------------------------------------ */

/* R_pretty() (src/appl/pretty.c) with pretty.default's arguments:
 * min.n = n %/% 3, shrink.sml = 0.75, high.u.bias = 1.5,
 * u5.bias = .5 + 1.5 * high.u.bias. */
int cc_pretty(double lo, double hi, int n, double *out, int max)
{
    if (!(lo == lo) || !(hi == hi) || max < 1) return 0;
    const double h = 1.5, h5 = 0.5 + 1.5 * h, shrink = 0.75, eps = 1e-10;
    int ndiv = n, min_n = n / 3;
    double dx = hi - lo, cell;
    int small;
    if (dx == 0 && hi == 0) {
        cell = 1;
        small = 1;
    } else {
        cell = fmax(fabs(lo), fabs(hi));
        double u = 1 + ((h5 >= 1.5 * h + 0.5) ? 1 / (1 + h) : 1.5 / (1 + h5));
        u *= (ndiv > 1 ? ndiv : 1) * DBL_EPSILON;
        small = dx < cell * u * 3;
    }
    if (small) {
        if (cell > 10) cell = 9 + cell / 10;
        cell *= shrink;
        if (min_n > 1) cell /= min_n;
    } else {
        cell = dx;
        if (ndiv > 1) cell /= ndiv;
    }
    if (cell < 20 * DBL_MIN) cell = 20 * DBL_MIN;
    else if (cell * 10 > DBL_MAX) cell = 0.1 * DBL_MAX;
    double base = pow(10.0, floor(log10(cell)));
    double unit = base, ns, nu;
    if ((ns = 2 * base) - cell < h * (cell - unit)) {
        unit = ns;
        if ((ns = 5 * base) - cell < h5 * (cell - unit)) {
            unit = ns;
            if ((ns = 10 * base) - cell < h * (cell - unit)) unit = ns;
        }
    }
    ns = floor(lo / unit + eps);
    nu = ceil(hi / unit - eps);
    while (ns * unit > lo + eps * unit) ns--;
    while (nu * unit < hi - eps * unit) nu++;
    int k = (int)(0.5 + nu - ns);
    if (k < min_n) {
        k = min_n - k;
        if (ns >= 0) {
            nu += k / 2;
            ns -= k / 2 + k % 2;
        } else {
            ns -= k / 2;
            nu += k / 2 + k % 2;
        }
        ndiv = min_n;
    } else {
        ndiv = k;
    }
    /* bounds = TRUE, then seq.int(l, u, length.out = ndiv + 1) */
    double l = fmin(ns * unit, lo), u = fmax(nu * unit, hi);
    int m = ndiv + 1 < max ? ndiv + 1 : max;
    double by = ndiv > 0 ? (u - l) / ndiv : 0;
    for (int i = 0; i < m; i++) out[i] = l + i * by;
    out[0] = l;
    if (m == ndiv + 1 && m > 1) out[m - 1] = u;
    /* values within rounding of zero are zero */
    if (ndiv > 0)
        for (int i = 0; i < m; i++)
            if (fabs(out[i]) < 1e-14 * (u - l) / ndiv) out[i] = 0;
    return m;
}

/* seq(from, to, by = by) as R's seq.default computes it. */
static int seq_by(double from, double to, double by, double *out, int max)
{
    double del = to - from;
    if (del == 0 && to == 0) {
        out[0] = to;
        return 1;
    }
    if (!(by > 0) || del < 0) return 0;
    double dd = fabs(del) / fmax(fabs(to), fabs(from));
    if (dd < 100 * DBL_EPSILON) {
        out[0] = from;
        return 1;
    }
    double nd = del / by + 1e-10;
    if (nd >= max) return 0;
    int n = (int)nd;
    for (int i = 0; i <= n; i++) out[i] = fmin(from + i * by, to);
    return n + 1;
}

/* scales::fullseq(range, size) */
static int fullseq(const double r[2], double size, double *out, int max)
{
    if (max < 2) return 0;
    if (fabs(r[1] - r[0]) <= 1000 * DBL_EPSILON * fmax(fabs(r[0]), fabs(r[1]))) {
        out[0] = r[0] - size / 2;
        out[1] = r[1] + size / 2;
        return 2;
    }
    return seq_by(floor(r[0] / size) * size, ceil(r[1] / size) * size, size, out, max);
}

/* signif(x, 1) */
static double signif1(double x)
{
    if (x == 0 || !isfinite(x)) return x;
    double p = pow(10.0, floor(log10(fabs(x))));
    return round(x / p) * p;
}

int cc_contour_breaks(const double z_range[2], double bins, double binwidth, double *out, int max)
{
    if (!(bins == bins) && !(binwidth == binwidth)) return cc_pretty(z_range[0], z_range[1], 10, out, max);
    if (bins == bins) {
        double r[2] = { z_range[0], z_range[1] };
        double acc = signif1(r[1] - r[0]) / 10;
        if (acc > 0) {
            r[0] = floor(r[0] / acc) * acc;
            r[1] = ceil(r[1] / acc) * acc;
        }
        if (bins == 1) {
            if (max < 2) return 0;
            out[0] = r[0];
            out[1] = r[1];
            return 2;
        }
        int n = fullseq(r, (r[1] - r[0]) / (bins - 1), out, max);
        /* sometimes one bin too few */
        if (n < bins + 1) n = fullseq(r, (r[1] - r[0]) / bins, out, max);
        return n;
    }
    return fullseq(z_range, binwidth, out, max);
}

/* ------------------------------------------------------------------------ */
/* Marching squares                                                         */
/* ------------------------------------------------------------------------ */

/*
 * Edges carry the crossing points: edge id 2 * (iy * nx + ix) runs from grid
 * point (ix, iy) to (ix + 1, iy), id + 1 from (ix, iy) to (ix, iy + 1).
 * Segments join two edge points; each edge point belongs to at most two
 * segments (the cells on either side), so lines follow by walking from
 * segment to segment.
 */
typedef struct {
    int a, b; /* edge ids */
} seg;

typedef struct {
    double *x, *y;
    int n, cap;
} ptbuf;

static int pt_push(ptbuf *p, double x, double y)
{
    if (p->n == p->cap) {
        int cap = p->cap ? 2 * p->cap : 16;
        double *nx = realloc(p->x, (size_t)cap * sizeof *nx);
        if (!nx) return -1;
        p->x = nx;
        double *ny = realloc(p->y, (size_t)cap * sizeof *ny);
        if (!ny) return -1;
        p->y = ny;
        p->cap = cap;
    }
    p->x[p->n] = x;
    p->y[p->n] = y;
    p->n++;
    return 0;
}

/* Crossing point of `level` on edge `e`. */
static void edge_point(const double *xs, int nx, const double *ys, const double *z, int e,
                       double level, double *px, double *py)
{
    int cell = e / 2, ix = cell % nx, iy = cell / nx;
    double z0 = z[cell];
    if (e % 2 == 0) {
        double z1 = z[cell + 1];
        double t = z1 != z0 ? (level - z0) / (z1 - z0) : 0.5;
        *px = xs[ix] + t * (xs[ix + 1] - xs[ix]);
        *py = ys[iy];
    } else {
        double z1 = z[cell + nx];
        double t = z1 != z0 ? (level - z0) / (z1 - z0) : 0.5;
        *px = xs[ix];
        *py = ys[iy] + t * (ys[iy + 1] - ys[iy]);
    }
}

int cc_isolines(const double *xs, int nx, const double *ys, int ny, const double *z, double level,
                cc_isoline **lines)
{
    *lines = NULL;
    if (nx < 2 || ny < 2) return 0;
    seg *segs = NULL;
    int nseg = 0, capseg = 0;
    for (int iy = 0; iy < ny - 1; iy++) {
        for (int ix = 0; ix < nx - 1; ix++) {
            int c = iy * nx + ix;
            double z00 = z[c], z10 = z[c + 1], z11 = z[c + nx + 1], z01 = z[c + nx];
            if (!(z00 == z00) || !(z10 == z10) || !(z11 == z11) || !(z01 == z01)) continue;
            int idx = (z00 >= level) | (z10 >= level) << 1 | (z11 >= level) << 2 | (z01 >= level) << 3;
            if (idx == 0 || idx == 15) continue;
            /* bottom, right, top, left edges */
            int eb = 2 * c, er = 2 * (c + 1) + 1, et = 2 * (c + nx), el = 2 * c + 1;
            int s[4], ns = 0;
            int high_centre = 0.25 * (z00 + z10 + z11 + z01) >= level;
            switch (idx) {
            case 1: case 14: s[0] = el, s[1] = eb, ns = 2; break;
            case 2: case 13: s[0] = eb, s[1] = er, ns = 2; break;
            case 3: case 12: s[0] = el, s[1] = er, ns = 2; break;
            case 4: case 11: s[0] = er, s[1] = et, ns = 2; break;
            case 6: case 9: s[0] = eb, s[1] = et, ns = 2; break;
            case 7: case 8: s[0] = el, s[1] = et, ns = 2; break;
            case 5: /* 00 and 11 high: joined through a high centre */
                if (high_centre) s[0] = eb, s[1] = er, s[2] = et, s[3] = el;
                else s[0] = el, s[1] = eb, s[2] = er, s[3] = et;
                ns = 4;
                break;
            case 10: /* 10 and 01 high */
                if (high_centre) s[0] = el, s[1] = eb, s[2] = er, s[3] = et;
                else s[0] = eb, s[1] = er, s[2] = et, s[3] = el;
                ns = 4;
                break;
            default: break;
            }
            for (int k = 0; k < ns; k += 2) {
                if (nseg == capseg) {
                    capseg = capseg ? 2 * capseg : 64;
                    seg *ns2 = realloc(segs, (size_t)capseg * sizeof *ns2);
                    if (!ns2) goto oom;
                    segs = ns2;
                }
                segs[nseg].a = s[k];
                segs[nseg].b = s[k + 1];
                nseg++;
            }
        }
    }
    if (nseg == 0) return 0;

    /* edge id -> the (up to two) segments touching it */
    size_t ne = (size_t)2 * (size_t)nx * (size_t)ny;
    int *touch = malloc(ne * 2 * sizeof *touch);
    char *used = calloc((size_t)nseg, 1);
    cc_isoline *out = NULL;
    int nout = 0, capout = 0;
    if (!touch || !used) {
        free(touch);
        free(used);
        goto oom;
    }
    for (int k = 0; k < nseg; k++) {
        touch[2 * segs[k].a] = touch[2 * segs[k].a + 1] = -1;
        touch[2 * segs[k].b] = touch[2 * segs[k].b + 1] = -1;
    }
    for (int k = 0; k < nseg; k++) {
        int e[2] = { segs[k].a, segs[k].b };
        for (int j = 0; j < 2; j++) touch[2 * e[j] + (touch[2 * e[j]] >= 0)] = k;
    }

    /* open lines first (from an end touched once), then closed loops */
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < nseg; k++) {
            if (used[k]) continue;
            int start;
            if (pass == 0) {
                if (touch[2 * segs[k].a + 1] < 0) start = segs[k].a;
                else if (touch[2 * segs[k].b + 1] < 0) start = segs[k].b;
                else continue;
            } else {
                start = segs[k].a;
            }
            ptbuf pb = { 0 };
            double px, py;
            edge_point(xs, nx, ys, z, start, level, &px, &py);
            if (pt_push(&pb, px, py)) goto oom_line;
            int cur = k, at = start;
            while (cur >= 0 && !used[cur]) {
                used[cur] = 1;
                int next = segs[cur].a == at ? segs[cur].b : segs[cur].a;
                edge_point(xs, nx, ys, z, next, level, &px, &py);
                if (pt_push(&pb, px, py)) goto oom_line;
                at = next;
                int t0 = touch[2 * at], t1 = touch[2 * at + 1];
                cur = t0 == cur ? t1 : t0;
            }
            if (nout == capout) {
                capout = capout ? 2 * capout : 8;
                cc_isoline *no = realloc(out, (size_t)capout * sizeof *no);
                if (!no) goto oom_line;
                out = no;
            }
            out[nout].x = pb.x;
            out[nout].y = pb.y;
            out[nout].n = pb.n;
            nout++;
            continue;
        oom_line:
            free(pb.x);
            free(pb.y);
            for (int i = 0; i < nout; i++) free(out[i].x), free(out[i].y);
            free(out);
            free(touch);
            free(used);
            goto oom;
        }
    }
    free(touch);
    free(used);
    free(segs);
    *lines = out;
    return nout;
oom:
    free(segs);
    return -1;
}

/* ------------------------------------------------------------------------ */
/* The stat                                                                 */
/* ------------------------------------------------------------------------ */

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* Sorted unique finite values of v; returns the count. */
static int sorted_unique(const double *v, int n, double *out)
{
    int m = 0;
    for (int i = 0; i < n; i++)
        if (isfinite(v[i])) out[m++] = v[i];
    qsort(out, (size_t)m, sizeof *out, cmp_double);
    int u = 0;
    for (int i = 0; i < m; i++)
        if (u == 0 || out[i] != out[u - 1]) out[u++] = out[i];
    return u;
}

static int find_value(const double *s, int n, double v)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (s[mid] < v) lo = mid + 1;
        else if (s[mid] > v) hi = mid - 1;
        else return mid;
    }
    return -1;
}

#define MAX_BREAKS 1024

static int contour_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    const double *x = cc_ldata_num(g, CC_A_X), *y = cc_ldata_num(g, CC_A_Y), *zv = cc_ldata_num(g, CC_A_Z);
    if (!x || !y || !zv) return 0;
    double breaks[MAX_BREAKS];
    int nb;
    if (l->params.breaks.n > 0) {
        nb = l->params.breaks.n < MAX_BREAKS ? l->params.breaks.n : MAX_BREAKS;
        memcpy(breaks, l->params.breaks.v, (size_t)nb * sizeof *breaks);
    } else {
        nb = cc_contour_breaks(ctx->z_range, l->params.bins, l->params.binwidth, breaks, MAX_BREAKS);
    }

    int n = g->n;
    double *xs = malloc((size_t)(n > 0 ? n : 1) * sizeof *xs);
    double *ys = malloc((size_t)(n > 0 ? n : 1) * sizeof *ys);
    double *z = NULL;
    cc_isoline **lines = calloc((size_t)(nb > 0 ? nb : 1), sizeof *lines);
    int *nlines = calloc((size_t)(nb > 0 ? nb : 1), sizeof *nlines);
    int rc = -1;
    if (!xs || !ys || !lines || !nlines) goto done;
    int nx = sorted_unique(x, n, xs), ny = sorted_unique(y, n, ys);
    z = malloc((size_t)(nx > 0 ? nx : 1) * (size_t)(ny > 0 ? ny : 1) * sizeof *z);
    if (!z) goto done;
    for (size_t i = 0; i < (size_t)nx * (size_t)ny; i++) z[i] = NAN;
    for (int i = 0; i < n; i++) {
        int ix = find_value(xs, nx, x[i]), iy = find_value(ys, ny, y[i]);
        if (ix >= 0 && iy >= 0) z[(size_t)iy * (size_t)nx + (size_t)ix] = zv[i];
    }

    /* isolines per level; rows in (level, line) order */
    int total = 0;
    double maxlevel = -INFINITY;
    for (int b = 0; b < nb; b++) {
        nlines[b] = cc_isolines(xs, nx, ys, ny, z, breaks[b], &lines[b]);
        if (nlines[b] < 0) {
            nlines[b] = 0;
            goto done;
        }
        for (int k = 0; k < nlines[b]; k++) total += lines[b][k].n;
        if (nlines[b] > 0 && breaks[b] > maxlevel) maxlevel = breaks[b];
    }
    res->n = total;
    if (total == 0) {
        rc = 0;
        goto done;
    }
    double *ox = cc_ldata_set_num(res, CC_A_X), *oy = cc_ldata_set_num(res, CC_A_Y);
    double *olevel = cc_ldata_add_extra(res, "level"), *onlevel = cc_ldata_add_extra(res, "nlevel");
    double *opiece = cc_ldata_add_extra(res, "piece");
    if (!ox || !oy || !olevel || !onlevel || !opiece) goto done;
    int r = 0, piece = 0;
    for (int b = 0; b < nb; b++) {
        for (int k = 0; k < nlines[b]; k++) {
            piece++;
            for (int i = 0; i < lines[b][k].n; i++, r++) {
                ox[r] = lines[b][k].x[i];
                oy[r] = lines[b][k].y[i];
                olevel[r] = breaks[b];
                onlevel[r] = breaks[b] / maxlevel; /* rescale_max */
                opiece[r] = piece;
            }
        }
    }
    rc = 0;
done:
    for (int b = 0; lines && b < nb; b++) {
        for (int k = 0; k < nlines[b]; k++) free(lines[b][k].x), free(lines[b][k].y);
        free(lines[b]);
    }
    free(lines);
    free(nlines);
    free(xs);
    free(ys);
    free(z);
    if (rc) snprintf(err, errsz, "out of memory in stat_contour");
    return rc;
}

/* Each isoline becomes its own group (ggplot2: group-level-piece). */
static int compute_contour(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    if (in->n > 0 && !cc_ldata_has(in, CC_A_Z)) {
        snprintf(err, errsz, "stat_contour() requires the z aesthetic");
        return -1;
    }
    if (cc_stat_by_group(l, in, out, ctx, contour_group, err, errsz)) return -1;
    const double *piece = cc_ldata_extra(out, "piece");
    int ng = 0, prev = -1;
    for (int i = 0; i < out->n; i++) {
        int g = out->group[i];
        if (i == 0 || g != prev || piece[i] != piece[i - 1]) ng++;
        prev = g;
        out->group[i] = ng - 1;
    }
    out->ngroups = ng;
    out->no_group = 0;
    return 0;
}

const cc_stat CC_STAT_CONTOUR = { .name = "contour", .compute = compute_contour };
