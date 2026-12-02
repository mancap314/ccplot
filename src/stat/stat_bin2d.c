/*
 * stat_bin_2d (ggplot2 4.0's StatBin2d via StatSummary2d) and stat_bin_hex
 * (StatBinhex).
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* count, ncount, density, ndensity from the per-row counts */
static int add_counts(cy_ldata *res, const double *value, int m)
{
    double *cnt = cy_ldata_add_extra(res, "count"), *nc = cy_ldata_add_extra(res, "ncount");
    double *den = cy_ldata_add_extra(res, "density"), *nd = cy_ldata_add_extra(res, "ndensity");
    if (!cnt || !nc || !den || !nd) return -1;
    double mx = -INFINITY, sum = 0;
    for (int k = 0; k < m; k++) mx = fmax(mx, value[k]), sum += value[k];
    double dmx = mx / sum;
    for (int k = 0; k < m; k++) {
        cnt[k] = value[k];
        nc[k] = value[k] / mx;
        den[k] = value[k] / sum;
        nd[k] = den[k] / dmx;
    }
    return 0;
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* ------------------------------------------------------------------------ */
/* stat_bin_2d                                                              */
/* ------------------------------------------------------------------------ */

#define MAX_BINS 100000

/*
 * One axis of ggplot2 4.0's StatSummary2d: compute_bins() over the scale
 * dimension with boundary 0 (binwidth, else bins = 30), as stat_bin does.
 * Writes the breaks to b and their right-closed fuzzy versions (bins():
 * 1e-8 * median(diff)) to fz. Returns the count, 0 when there are too many.
 */
static int bin2d_breaks(const double range[2], double bins, double binwidth, double *b, double *fz, int max)
{
    int n;
    if (binwidth == binwidth) {
        if (!(binwidth > 0)) return 0;
        n = cy_bin_breaks_width(range, binwidth, NAN, 0, b, max);
    } else {
        n = cy_bin_breaks_bins(range, bins == bins ? (int)bins : 30, NAN, 0, b, max);
    }
    if (n < 2) return 0;
    double *d = malloc((size_t)(n - 1) * sizeof *d);
    if (!d) return 0;
    for (int i = 0; i < n - 1; i++) d[i] = b[i + 1] - b[i];
    qsort(d, (size_t)(n - 1), sizeof *d, cmp_double);
    double med = (n - 1) % 2 ? d[(n - 1) / 2] : 0.5 * (d[(n - 1) / 2 - 1] + d[(n - 1) / 2]);
    free(d);
    double fuzz = 1e-8 * med;
    if (!isfinite(fuzz)) fuzz = DBL_EPSILON * 1000;
    for (int i = 0; i < n; i++) fz[i] = b[i] + (i == 0 ? -fuzz : fuzz);
    return n;
}

/* cut(v, b, include.lowest = TRUE, right = TRUE, labels = FALSE) - 1, or -1 */
static int cut_bin(double v, const double *b, int n)
{
    if (!(v >= b[0]) || !(v <= b[n - 1])) return -1;
    int lo = 1, hi = n - 1;
    while (lo < hi) { /* first i with v <= b[i] */
        int mid = (lo + hi) / 2;
        if (v <= b[mid]) hi = mid;
        else lo = mid + 1;
    }
    return lo - 1;
}

static int bin2d_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                       char *err, size_t errsz)
{
    const double *x = cy_ldata_num(g, CY_A_X), *y = cy_ldata_num(g, CY_A_Y);
    const double *w = cy_ldata_num(g, CY_A_WEIGHT);
    if (!x || !y) return 0;
    int rc = -1;
    double *xb = malloc(MAX_BINS * sizeof *xb), *yb = malloc(MAX_BINS * sizeof *yb);
    double *xf = malloc(MAX_BINS * sizeof *xf), *yf = malloc(MAX_BINS * sizeof *yf);
    double *sum = NULL, *value = NULL;
    int *seen = NULL;
    if (!xb || !yb || !xf || !yf) goto oom;
    int nxb = bin2d_breaks(ctx->x_range, l->params.bins, l->params.binwidth, xb, xf, MAX_BINS);
    int nyb = bin2d_breaks(ctx->y_range, l->params.bins, l->params.binwidth, yb, yf, MAX_BINS);
    if (nxb < 2 || nyb < 2) {
        snprintf(err, errsz, "too many bins in stat_bin_2d (at most %d per axis)", MAX_BINS - 1);
        goto fail;
    }
    int nx = nxb - 1, ny = nyb - 1;
    if ((double)nx * ny > 1e8) {
        snprintf(err, errsz, "too many bins in stat_bin_2d (%d x %d)", nx, ny);
        goto fail;
    }
    sum = calloc((size_t)nx * (size_t)ny, sizeof *sum);
    seen = calloc((size_t)nx * (size_t)ny, sizeof *seen);
    if (!sum || !seen) goto oom;
    for (int i = 0; i < g->n; i++) {
        int bx = cut_bin(x[i], xf, nxb), by = cut_bin(y[i], yf, nyb);
        if (bx < 0 || by < 0) continue;
        size_t k = (size_t)by * (size_t)nx + (size_t)bx;
        sum[k] += w ? w[i] : 1;
        seen[k] = 1;
    }
    /* tapply_df(drop = TRUE): present x bins fastest, then y bins */
    int m = 0;
    for (size_t k = 0; k < (size_t)nx * (size_t)ny; k++) m += seen[k];
    res->n = m;
    if (m == 0) {
        rc = 0;
        goto done;
    }
    double *ox = cy_ldata_set_num(res, CY_A_X), *oy = cy_ldata_set_num(res, CY_A_Y);
    double *ow = cy_ldata_add_extra(res, "width"), *oh = cy_ldata_add_extra(res, "height");
    value = malloc((size_t)m * sizeof *value);
    if (!ox || !oy || !ow || !oh || !value) goto oom;
    int r = 0;
    for (int by = 0; by < ny; by++)
        for (int bx = 0; bx < nx; bx++) {
            size_t k = (size_t)by * (size_t)nx + (size_t)bx;
            if (!seen[k]) continue;
            ox[r] = 0.5 * (xb[bx] + xb[bx + 1]);
            ow[r] = xb[bx + 1] - xb[bx];
            oy[r] = 0.5 * (yb[by] + yb[by + 1]);
            oh[r] = yb[by + 1] - yb[by];
            value[r++] = sum[k];
        }
    if (add_counts(res, value, m)) goto oom;
    rc = 0;
    goto done;
oom:
    snprintf(err, errsz, "out of memory in stat_bin_2d");
fail:
done:
    free(xb);
    free(yb);
    free(xf);
    free(yf);
    free(sum);
    free(seen);
    free(value);
    return rc;
}

static int bin2d_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    return cy_stat_by_group(l, in, out, ctx, bin2d_group, err, errsz);
}

const cy_stat CY_STAT_BIN_2D = { .name = "bin_2d", .compute = bin2d_compute, .default_fill = "count" };

/* ------------------------------------------------------------------------ */
/* stat_bin_hex                                                             */
/* ------------------------------------------------------------------------ */

/* hex_bounds(): binwidth multiples around the data, padded by 1e-6 */
static void hex_bounds(const double *v, int n, double bw, double out[2])
{
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < n; i++) lo = fmin(lo, v[i]), hi = fmax(hi, v[i]);
    out[0] = floor(lo / bw) * bw - 1e-6;
    out[1] = ceil(hi / bw) * bw + 1e-6;
}

/*
 * Hexagonal binning (Carr, Littlefield, Nicholson and Littlefield,
 * "Scatterplot matrix techniques for large N", JASA 82, 1987), on the grid
 * ggplot2's hexBinSummarise() asks hexbin for: bounds widened to binwidth
 * multiples, xbins = width / binwidth columns, shape = ybins / xbins.
 *
 * Hexagon centres lie on two offset lattices: even rows at x = x0 + j cx,
 * odd rows shifted by half a column, rows dy apart with
 * dy = (y range) sqrt(3) / (2 shape xbins). In units u = (x - x0) / cx and
 * v = (y - y0) / dy the hexagons are regular for the distance
 * du^2 + 0.75 dv^2, so each point belongs to the nearer of two candidate
 * centres: the nearest even-row centre (2 round(v / 2), round(u)) and the
 * odd-row centre of its half cell (2 floor(v / 2) + 1, floor(u) + 0.5);
 * an exact tie goes to the even row. Cells are reported row by row.
 */
int cy_hexbin(const double *x, const double *y, const double *w, int n, const double binwidth[2],
              double **ox, double **oy, double **value)
{
    *ox = *oy = *value = NULL;
    if (n <= 0) return 0;
    double xb[2], yb[2];
    hex_bounds(x, n, binwidth[0], xb);
    hex_bounds(y, n, binwidth[1], yb);
    double xbins = (xb[1] - xb[0]) / binwidth[0], ybins = (yb[1] - yb[0]) / binwidth[1];
    double shape = ybins / xbins;
    double cx = (xb[1] - xb[0]) / xbins;
    double dy = (yb[1] - yb[0]) * sqrt(3.0) / (2 * shape * xbins);
    int ncol = (int)ceil(xbins) + 2, nrow = (int)ceil((yb[1] - yb[0]) / dy) + 3;
    if ((double)ncol * nrow > 1e8) return -2;
    size_t cells = (size_t)ncol * (size_t)nrow;
    double *sum = calloc(cells, sizeof *sum);
    char *hit = calloc(cells, 1);
    if (!sum || !hit) {
        free(sum);
        free(hit);
        return -1;
    }
    for (int k = 0; k < n; k++) {
        double u = (x[k] - xb[0]) / cx, v = (y[k] - yb[0]) / dy;
        double ev_row = 2 * floor(v / 2 + 0.5), ev_col = floor(u + 0.5);
        double od_row = 2 * floor(v / 2) + 1, od_col = floor(u);
        double de = (u - ev_col) * (u - ev_col) + 0.75 * (v - ev_row) * (v - ev_row);
        double dd = (u - od_col - 0.5) * (u - od_col - 0.5) + 0.75 * (v - od_row) * (v - od_row);
        int row = (int)(de <= dd ? ev_row : od_row), col = (int)(de <= dd ? ev_col : od_col);
        if (row < 0 || row >= nrow || col < 0 || col >= ncol) continue;
        size_t c = (size_t)row * (size_t)ncol + (size_t)col;
        sum[c] += w ? w[k] : 1;
        hit[c] = 1;
    }
    int m = 0;
    for (size_t c = 0; c < cells; c++) m += hit[c];
    *ox = malloc((size_t)(m > 0 ? m : 1) * sizeof **ox);
    *oy = malloc((size_t)(m > 0 ? m : 1) * sizeof **oy);
    *value = malloc((size_t)(m > 0 ? m : 1) * sizeof **value);
    if (!*ox || !*oy || !*value) {
        free(*ox), free(*oy), free(*value);
        *ox = *oy = *value = NULL;
        free(sum);
        free(hit);
        return -1;
    }
    int r = 0;
    for (size_t c = 0; c < cells; c++) {
        if (!hit[c]) continue;
        int row = (int)(c / (size_t)ncol), col = (int)(c % (size_t)ncol);
        (*ox)[r] = xb[0] + cx * (col + (row % 2 ? 0.5 : 0));
        (*oy)[r] = yb[0] + dy * row;
        (*value)[r] = sum[c];
        r++;
    }
    free(sum);
    free(hit);
    return m;
}

static int binhex_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                        char *err, size_t errsz)
{
    const double *x0 = cy_ldata_num(g, CY_A_X), *y0 = cy_ldata_num(g, CY_A_Y);
    const double *w0 = cy_ldata_num(g, CY_A_WEIGHT);
    if (!x0 || !y0) return 0;
    /* hex_binwidth(): the scale dimensions / bins */
    double bins = l->params.bins == l->params.bins ? l->params.bins : 30;
    double bw[2];
    if (l->params.binwidth == l->params.binwidth) {
        bw[0] = bw[1] = l->params.binwidth;
    } else {
        bw[0] = (ctx->x_range[1] - ctx->x_range[0]) / bins;
        bw[1] = (ctx->y_range[1] - ctx->y_range[0]) / bins;
    }
    if (!(bw[0] > 0) || !(bw[1] > 0)) {
        snprintf(err, errsz, "stat_bin_hex needs a positive binwidth (x and y must vary)");
        return -1;
    }
    double *x = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *x);
    double *y = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *y);
    double *w = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *w);
    double *ox = NULL, *oy = NULL, *value = NULL;
    int rc = -1, n = 0;
    if (!x || !y || !w) goto oom;
    for (int i = 0; i < g->n; i++)
        if (isfinite(x0[i]) && isfinite(y0[i])) x[n] = x0[i], y[n] = y0[i], w[n] = w0 ? w0[i] : 1, n++;
    int m = cy_hexbin(x, y, w, n, bw, &ox, &oy, &value);
    if (m == -2) {
        snprintf(err, errsz, "too many hexagons in stat_bin_hex");
        goto done;
    }
    if (m < 0) goto oom;
    res->n = m;
    if (m > 0) {
        double *rx = cy_ldata_set_num(res, CY_A_X), *ry = cy_ldata_set_num(res, CY_A_Y);
        double *rw = cy_ldata_add_extra(res, "width"), *rh = cy_ldata_add_extra(res, "height");
        if (!rx || !ry || !rw || !rh) goto oom;
        for (int k = 0; k < m; k++) rx[k] = ox[k], ry[k] = oy[k], rw[k] = bw[0], rh[k] = bw[1];
        if (add_counts(res, value, m)) goto oom;
    }
    rc = 0;
    goto done;
oom:
    snprintf(err, errsz, "out of memory in stat_bin_hex");
done:
    free(x);
    free(y);
    free(w);
    free(ox);
    free(oy);
    free(value);
    return rc;
}

static int binhex_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                          char *err, size_t errsz)
{
    return cy_stat_by_group(l, in, out, ctx, binhex_group, err, errsz);
}

const cy_stat CY_STAT_BIN_HEX = { .name = "binhex", .compute = binhex_compute, .default_fill = "count" };
