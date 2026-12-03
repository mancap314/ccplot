/*
 * stat_contour (ggplot2's StatContour): isolines of z on an x/y grid by
 * marching squares, as isoband::isolines computes them.
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"
#include "raster/simd.h"
#include "stat/kde.h"
#include "runtime/thread.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Breaks                                                                   */
/* ------------------------------------------------------------------------ */

/*
 * pretty(c(lo, hi), n): about n + 1 equally spaced round values covering
 * [lo, hi] (the "pretty" breakpoints of Becker, Chambers and Wilks, The
 * New S Language, 1988, with R's documented defaults: min.n = n %/% 3,
 * shrink.sml = 0.75, high.u.bias h = 1.5, u5.bias = 0.5 + 1.5 h).
 *
 * The cell is the range over n (or, for a range of almost zero width, the
 * magnitude shrunk by shrink.sml over min.n). Its power of ten b gives the
 * candidate units b, 2b, 5b, 10b; a larger unit u' replaces the current u
 * while u' - cell < bias * (cell - u), the bias being h for the steps to 2b
 * and 10b and u5.bias for the step to 5b. The result runs over whole units
 * from below lo to above hi, widened symmetrically to min.n intervals.
 */
int cy_pretty(double lo, double hi, int n, double *out, int max)
{
    if (!(lo == lo) || !(hi == hi) || max < 1) return 0;
    const double h = 1.5, h5 = 0.5 + 1.5 * h, shrink = 0.75, fuzz = 1e-10;
    int min_n = n / 3;
    double mag = fmax(fabs(lo), fabs(hi));
    /* a range indistinguishable from zero width at this magnitude */
    double rel = 1 + 1.5 / (1 + h5);
    int tiny = (hi - lo == 0 && hi == 0) || hi - lo < mag * rel * (n > 1 ? n : 1) * DBL_EPSILON * 3;
    double cell;
    if (tiny) {
        cell = hi == 0 && lo == 0 ? 1 : mag;
        if (cell > 10) cell = 9 + cell / 10;
        cell = cell * shrink / (min_n > 1 ? min_n : 1);
    } else {
        cell = (hi - lo) / (n > 1 ? n : 1);
    }
    cell = fmin(fmax(cell, 20 * DBL_MIN), 0.1 * DBL_MAX);
    double b = pow(10.0, floor(log10(cell)));
    static const double step[3] = { 2, 5, 10 };
    const double bias[3] = { h, h5, h };
    double unit = b;
    for (int k = 0; k < 3; k++) {
        double next = step[k] * b;
        if (!(next - cell < bias[k] * (cell - unit))) break;
        unit = next;
    }
    double first = floor(lo / unit + fuzz), last = ceil(hi / unit - fuzz);
    while (first * unit > lo + fuzz * unit) first--;
    while (last * unit < hi - fuzz * unit) last++;
    int k = (int)(0.5 + last - first);
    if (k < min_n) { /* pad to min.n intervals, the extra one below when needed */
        int extra = min_n - k;
        if (first >= 0) last += extra / 2, first -= extra - extra / 2;
        else first -= extra / 2, last += extra - extra / 2;
        k = min_n;
    }
    double from = fmin(first * unit, lo), to = fmax(last * unit, hi);
    int m = k + 1 < max ? k + 1 : max;
    for (int i = 0; i < m; i++) out[i] = i == 0 ? from : i == k ? to : from + i * ((to - from) / k);
    for (int i = 0; i < m && k > 0; i++) /* exact zeros, not rounding residue */
        if (fabs(out[i]) < 1e-14 * (to - from) / k) out[i] = 0;
    return m;
}

/* seq(from, to, by = by): from, from + by, ... up to to (with a 1e-10
 * tolerance on the count), the last value clipped to `to`. */
int cy_seq_by(double from, double to, double by, double *out, int max)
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
    return cy_seq_by(floor(r[0] / size) * size, ceil(r[1] / size) * size, size, out, max);
}

/* signif(x, 1) */
static double signif1(double x)
{
    if (x == 0 || !isfinite(x)) return x;
    double p = pow(10.0, floor(log10(fabs(x))));
    return round(x / p) * p;
}

int cy_contour_breaks(const double z_range[2], double bins, double binwidth, double *out, int max)
{
    if (!(bins == bins) && !(binwidth == binwidth)) return cy_pretty(z_range[0], z_range[1], 10, out, max);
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

int cy_isolines(const double *xs, int nx, const double *ys, int ny, const double *z, double level,
                cy_isoline **lines)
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
    cy_isoline *out = NULL;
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
                cy_isoline *no = realloc(out, (size_t)capout * sizeof *no);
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

/* Isolines of the heights zv over one group's x/y grid (compute_group). */
static int contour_xyz(const cy_layer *l, const cy_ldata *g, const double *zv, cy_ldata *res,
                       const cy_stat_ctx *ctx, char *err, size_t errsz)
{
    const double *x = cy_ldata_num(g, CY_A_X), *y = cy_ldata_num(g, CY_A_Y);
    if (!x || !y || !zv) return 0;
    double breaks[MAX_BREAKS];
    int nb;
    if (l->params.breaks.n > 0) {
        nb = l->params.breaks.n < MAX_BREAKS ? l->params.breaks.n : MAX_BREAKS;
        memcpy(breaks, l->params.breaks.v, (size_t)nb * sizeof *breaks);
    } else {
        nb = cy_contour_breaks(ctx->z_range, l->params.bins, l->params.binwidth, breaks, MAX_BREAKS);
    }

    int n = g->n;
    double *xs = malloc((size_t)(n > 0 ? n : 1) * sizeof *xs);
    double *ys = malloc((size_t)(n > 0 ? n : 1) * sizeof *ys);
    double *z = NULL;
    cy_isoline **lines = calloc((size_t)(nb > 0 ? nb : 1), sizeof *lines);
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
        nlines[b] = cy_isolines(xs, nx, ys, ny, z, breaks[b], &lines[b]);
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
    double *ox = cy_ldata_set_num(res, CY_A_X), *oy = cy_ldata_set_num(res, CY_A_Y);
    double *olevel = cy_ldata_add_extra(res, "level"), *onlevel = cy_ldata_add_extra(res, "nlevel");
    double *opiece = cy_ldata_add_extra(res, "piece");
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

static int contour_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    return contour_xyz(l, g, cy_ldata_num(g, CY_A_Z), res, ctx, err, errsz);
}

/* Each isoline becomes its own group (ggplot2: group-level-piece). */
static void group_by_piece(cy_ldata *out)
{
    const double *piece = cy_ldata_extra(out, "piece");
    int ng = 0, prev = -1;
    for (int i = 0; i < out->n; i++) {
        int g = out->group[i];
        if (i == 0 || g != prev || piece[i] != piece[i - 1]) ng++;
        prev = g;
        out->group[i] = ng - 1;
    }
    out->ngroups = ng;
    out->no_group = 0;
}

static int compute_contour(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    if (in->n > 0 && !cy_ldata_has(in, CY_A_Z)) {
        snprintf(err, errsz, "stat_contour() requires the z aesthetic");
        return -1;
    }
    if (cy_stat_by_group(l, in, out, ctx, contour_group, err, errsz)) return -1;
    group_by_piece(out);
    return 0;
}

const cy_stat CY_STAT_CONTOUR = { .name = "contour", .compute = compute_contour };

/* ------------------------------------------------------------------------ */
/* stat_density_2d                                                          */
/* ------------------------------------------------------------------------ */

/*
 * MASS::kde2d(x, y, h, n, lims): a product Gaussian kernel with standard
 * deviations h / 4 on an nx x ny grid over lims; z[j * nx + i] at
 * (gx[i], gy[j]).
 *
 * z[j][i] = sum_k ax[i][k] ay[j][k] / (n hx hy) with ax[i][k] the kernel
 * at (gx[i] - x[k]) / hx. The kernel values are made for KDE_TILE points
 * at a time (small enough to stay in cache) and each z entry adds up its
 * products in point order, so the result does not depend on the tiling or
 * on the SIMD level (stat/kde.h).
 */
#define KDE_TILE 128

typedef struct {
    int level;
    const double *x, *y;
    int n, nx, ny, nrows; /* nrows: grid rows per job */
    double hx, hy;
    const double *gx, *gy;
    double *z;
    unsigned char failed[CY_POOL_MAX_THREADS]; /* per job */
} kde_job;

/* Grid rows j0 .. j1 - 1: z there, from all the points. */
static void kde_rows(void *ctx, int job)
{
    kde_job *k = ctx;
    int j0 = job * k->nrows, j1 = j0 + k->nrows < k->ny ? j0 + k->nrows : k->ny;
    if (j1 <= j0) return;
    int nx = k->nx, ny = j1 - j0;
    double *bx = malloc((size_t)KDE_TILE * nx * sizeof *bx); /* [kk][i]: x kernels of the tile */
    double *ay = malloc((size_t)ny * KDE_TILE * sizeof *ay); /* [j][kk]: y kernels of the tile */
    double *z = k->z + (size_t)j0 * nx;
    if (!bx || !ay) {
        free(bx);
        free(ay);
        k->failed[job] = 1;
        return;
    }
    for (size_t m = 0; m < (size_t)nx * ny; m++) z[m] = 0;
    for (int k0 = 0; k0 < k->n; k0 += KDE_TILE) {
        int kt = k->n - k0 < KDE_TILE ? k->n - k0 : KDE_TILE;
        for (int kk = 0; kk < kt; kk++) cy_kde_span_gq(k->level, k->gx, nx, k->x[k0 + kk], k->hx, bx + (size_t)kk * nx);
        for (int j = 0; j < ny; j++)
            cy_kde_span_qx(k->level, k->gy[j0 + j], k->y + k0, kt, k->hy, ay + (size_t)j * KDE_TILE);
        cy_kde_gram(k->level, z, ay, KDE_TILE, bx, ny, nx, kt);
    }
    double norm = k->n * k->hx * k->hy;
    for (size_t m = 0; m < (size_t)nx * ny; m++) z[m] = z[m] / norm;
    free(bx);
    free(ay);
}

int cy_kde2d_pool(struct cy_pool *pool, int level, const double *x, const double *y, int n, const double h[2],
                  int nx, int ny, const double lims[4], double *gx, double *gy, double *z)
{
    for (int i = 0; i < nx; i++) gx[i] = nx > 1 ? lims[0] + i * ((lims[1] - lims[0]) / (nx - 1)) : lims[0];
    for (int j = 0; j < ny; j++) gy[j] = ny > 1 ? lims[2] + j * ((lims[3] - lims[2]) / (ny - 1)) : lims[2];
    if (nx > 1) gx[nx - 1] = lims[1];
    if (ny > 1) gy[ny - 1] = lims[3];
    /* bands of grid rows, one per thread when the work is large enough
     * (each band recomputes the x kernels, about 1/ny of its cost) */
    int threads = (double)n * nx * ny >= 4e6 ? cy_pool_threads(pool) : 1;
    int nrows = (ny + threads - 1) / threads;
    int njobs = (ny + nrows - 1) / nrows; /* at most `threads` */
    kde_job k = { level, x, y, n, nx, ny, nrows, h[0] / 4, h[1] / 4, gx, gy, z, { 0 } };
    cy_pool_run(threads > 1 ? pool : NULL, njobs, kde_rows, &k);
    for (int j = 0; j < njobs; j++)
        if (k.failed[j]) return -1;
    return 0;
}

int cy_kde2d_level(int level, const double *x, const double *y, int n, const double h[2], int nx, int ny,
                   const double lims[4], double *gx, double *gy, double *z)
{
    return cy_kde2d_pool(NULL, level, x, y, n, h, nx, ny, lims, gx, gy, z);
}

int cy_kde2d(const double *x, const double *y, int n, const double h[2], int nx, int ny, const double lims[4],
             double *gx, double *gy, double *z)
{
    return cy_kde2d_level(cy_simd_best(), x, y, n, h, nx, ny, lims, gx, gy, z);
}

/* StatDensity2d$compute_group: the density grid of one group. */
static int density2d_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    const double *x0 = cy_ldata_num(g, CY_A_X), *y0 = cy_ldata_num(g, CY_A_Y);
    if (!x0 || !y0) return 0;
    double *x = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *x);
    double *y = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *y);
    if (!x || !y) {
        free(x);
        free(y);
        snprintf(err, errsz, "out of memory in stat_density_2d");
        return -1;
    }
    int n = 0;
    for (int i = 0; i < g->n; i++)
        if (isfinite(x0[i]) && isfinite(y0[i])) x[n] = x0[i], y[n] = y0[i], n++;
    /* precompute_2d_bw(): MASS::bandwidth.nrd = 4 * bw.nrd, times adjust */
    double h[2];
    const CyDoubles *hp = &l->params.h;
    if (hp->n > 0) {
        h[0] = hp->v[0];
        h[1] = hp->v[hp->n > 1 ? 1 : 0];
    } else {
        double adj = l->params.adjust == l->params.adjust ? l->params.adjust : 1;
        h[0] = n >= 2 ? 4 * cy_bw_nrd(x, n) * adj : NAN;
        h[1] = n >= 2 ? 4 * cy_bw_nrd(y, n) * adj : NAN;
    }
    if (!(h[0] > 0) || !(h[1] > 0)) {
        free(x);
        free(y);
        snprintf(err, errsz, "stat_density_2d(.h): the bandwidth must be positive (too few unique x or y values?)");
        return -1;
    }
    int grid = l->params.n == l->params.n && l->params.n >= 2 ? (int)l->params.n : 100;
    double lims[4] = { ctx->x_range[0], ctx->x_range[1], ctx->y_range[0], ctx->y_range[1] };
    int m = grid * grid, rc = -1;
    double *gx = malloc((size_t)grid * sizeof *gx), *gy = malloc((size_t)grid * sizeof *gy);
    double *z = malloc((size_t)m * sizeof *z);
    if (!gx || !gy || !z || cy_kde2d_pool(ctx->pool, cy_simd_best(), x, y, n, h, grid, grid, lims, gx, gy, z)) goto done;
    res->n = m;
    double *ox = cy_ldata_set_num(res, CY_A_X), *oy = cy_ldata_set_num(res, CY_A_Y);
    double *dens = cy_ldata_add_extra(res, "density"), *nd = cy_ldata_add_extra(res, "ndensity");
    double *cnt = cy_ldata_add_extra(res, "count"), *nn = cy_ldata_add_extra(res, "n");
    if (!ox || !oy || !dens || !nd || !cnt || !nn) goto done;
    double zmax = 0;
    for (int k = 0; k < m; k++) zmax = fmax(zmax, z[k]);
    /* expand.grid(x, y): x varies fastest */
    for (int k = 0; k < m; k++) {
        ox[k] = gx[k % grid];
        oy[k] = gy[k / grid];
        dens[k] = z[k];
        nd[k] = z[k] / zmax;
        cnt[k] = n * z[k];
        nn[k] = n;
    }
    rc = 0;
done:
    if (rc) snprintf(err, errsz, "out of memory in stat_density_2d");
    free(gx);
    free(gy);
    free(z);
    free(x);
    free(y);
    return rc;
}

static int density2d_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                             char *err, size_t errsz)
{
    const char *cv = l->params.contour_var;
    if (cv && strcmp(cv, "density") && strcmp(cv, "ndensity") && strcmp(cv, "count")) {
        snprintf(err, errsz, "stat_density_2d(.contour_var): contour_var must be \"density\", \"ndensity\" or \"count\", not \"%s\"", cv);
        return -1;
    }
    return cy_stat_by_group(l, in, out, ctx, density2d_group, err, errsz);
}

static int density2d_contour_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res,
                                   const cy_stat_ctx *ctx, char *err, size_t errsz)
{
    const char *cv = l->params.contour_var ? l->params.contour_var : "density";
    return contour_xyz(l, g, cy_ldata_extra(g, cv), res, ctx, err, errsz);
}

/* StatDensity2d$compute_layer: contours of the density, with breaks from
 * its range over the whole layer. */
static int density2d_finish(const cy_layer *l, cy_ldata *const *panels, int np, char *err, size_t errsz)
{
    if (!l->params.contour) return 0;
    const char *cv = l->params.contour_var ? l->params.contour_var : "density";
    cy_stat_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.z_range[0] = INFINITY;
    ctx.z_range[1] = -INFINITY;
    for (int q = 0; q < np; q++) {
        const double *z = cy_ldata_extra(panels[q], cv);
        for (int i = 0; z && i < panels[q]->n; i++)
            if (isfinite(z[i])) {
                ctx.z_range[0] = fmin(ctx.z_range[0], z[i]);
                ctx.z_range[1] = fmax(ctx.z_range[1], z[i]);
            }
    }
    for (int q = 0; q < np; q++) {
        cy_ldata out;
        if (cy_stat_by_group(l, panels[q], &out, &ctx, density2d_contour_group, err, errsz)) return -1;
        group_by_piece(&out);
        cy_ldata_free(panels[q]);
        *panels[q] = out;
    }
    return 0;
}

const cy_stat CY_STAT_DENSITY_2D = { .name = "density_2d", .compute = density2d_compute,
                                     .finish = density2d_finish };
