/*
 * stat_bin_2d (ggplot2's StatBin2d) and stat_bin_hex (StatBinhex, with
 * hexbin's cell assignment).
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* count, ncount, density, ndensity from the per-row counts */
static int add_counts(cc_ldata *res, const double *value, int m)
{
    double *cnt = cc_ldata_add_extra(res, "count"), *nc = cc_ldata_add_extra(res, "ncount");
    double *den = cc_ldata_add_extra(res, "density"), *nd = cc_ldata_add_extra(res, "ndensity");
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
 * bin2d_breaks(): bins of `binwidth` (default range / bins) from the
 * multiple of binwidth below the range, the last dropped when it lies
 * wholly outside; then adjust_breaks() (right-closed fuzz). Discrete
 * positions get one bin per level. Returns the count, or 0.
 */
static int bin2d_breaks(const double range[2], int discrete, double bins, double binwidth, double *b, int max)
{
    int n;
    if (discrete) {
        n = (int)(range[1] - range[0] + 0.5) + 2;
        if (n > max) return 0;
        for (int i = 0; i < n; i++) b[i] = range[0] - 0.5 + i;
        return n;
    }
    double bw = binwidth == binwidth ? binwidth : (range[1] - range[0]) / (bins == bins ? bins : 30);
    if (!(bw > 0)) bw = 1; /* zero-width range */
    double origin = floor(range[0] / bw) * bw;
    n = cc_seq_by(origin, range[1] + bw, bw, b, max);
    if (n > 1 && b[n - 2] >= range[1]) n--;
    if (n < 2) return 0;
    /* adjust_breaks(right = TRUE): 1e-7 * median(diff) */
    double *d = malloc((size_t)(n - 1) * sizeof *d);
    if (!d) return 0;
    for (int i = 0; i < n - 1; i++) d[i] = b[i + 1] - b[i];
    qsort(d, (size_t)(n - 1), sizeof *d, cmp_double);
    double med = (n - 1) % 2 ? d[(n - 1) / 2] : 0.5 * (d[(n - 1) / 2 - 1] + d[(n - 1) / 2]);
    free(d);
    double diddle = 1e-7 * med;
    b[0] -= diddle;
    for (int i = 1; i < n; i++) b[i] += diddle;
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

static int bin2d_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                       char *err, size_t errsz)
{
    const double *x = cc_ldata_num(g, CC_A_X), *y = cc_ldata_num(g, CC_A_Y);
    const double *w = cc_ldata_num(g, CC_A_WEIGHT);
    if (!x || !y) return 0;
    int rc = -1;
    double *xb = malloc(MAX_BINS * sizeof *xb), *yb = malloc(MAX_BINS * sizeof *yb);
    double *sum = NULL, *value = NULL;
    int *seen = NULL;
    if (!xb || !yb) goto oom;
    int nxb = bin2d_breaks(ctx->x_range, g->aes[CC_A_X].mapped_discrete, l->params.bins, l->params.binwidth,
                           xb, MAX_BINS);
    int nyb = bin2d_breaks(ctx->y_range, g->aes[CC_A_Y].mapped_discrete, l->params.bins, l->params.binwidth,
                           yb, MAX_BINS);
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
        int bx = cut_bin(x[i], xb, nxb), by = cut_bin(y[i], yb, nyb);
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
    double *ox = cc_ldata_set_num(res, CC_A_X), *oy = cc_ldata_set_num(res, CC_A_Y);
    double *ow = cc_ldata_add_extra(res, "width"), *oh = cc_ldata_add_extra(res, "height");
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
    free(sum);
    free(seen);
    free(value);
    return rc;
}

static int bin2d_compute(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    return cc_stat_by_group(l, in, out, ctx, bin2d_group, err, errsz);
}

const cc_stat CC_STAT_BIN_2D = { .name = "bin_2d", .compute = bin2d_compute, .default_fill = "count" };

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

int cc_hexbin(const double *x, const double *y, const double *w, int n, const double binwidth[2],
              double **ox, double **oy, double **value)
{
    *ox = *oy = *value = NULL;
    if (n <= 0) return 0;
    double xbnds[2], ybnds[2];
    hex_bounds(x, n, binwidth[0], xbnds);
    hex_bounds(y, n, binwidth[1], ybnds);
    double xbins = (xbnds[1] - xbnds[0]) / binwidth[0];
    double ybins = (ybnds[1] - ybnds[0]) / binwidth[1];
    double shape = ybins / xbins;
    /* hexbin(): lattice dimensions */
    int jmax = (int)floor(xbins + 1.5001);
    double c1 = 2 * floor((xbins * shape) / sqrt(3.0) + 1.5001);
    int imax = (int)trunc((jmax * c1 - 1) / jmax + 1);
    if ((double)imax * jmax > 1e8) return -2;
    size_t lmax = (size_t)imax * (size_t)jmax;
    double *cnt = calloc(lmax + 1, sizeof *cnt);
    char *used = calloc(lmax + 1, 1);
    if (!cnt || !used) {
        free(cnt);
        free(used);
        return -1;
    }
    /* hbin.f, with its single-precision constants */
    double size = xbins, xr = xbnds[1] - xbnds[0], yr = ybnds[1] - ybnds[0];
    double cx = size / xr, cy = size * shape / (yr * (double)sqrtf(3.0f));
    int jinc = jmax, lat = jinc + 1, iinc = 2 * jinc;
    double con1 = 0.25, con2 = (double)(1.0f / 3.0f);
    for (int k = 0; k < n; k++) {
        double sx = cx * (x[k] - xbnds[0]), sy = cy * (y[k] - ybnds[0]);
        int j1 = (int)(sx + 0.5), i1 = (int)(sy + 0.5);
        double dist1 = (sx - j1) * (sx - j1) + 3.0 * (sy - i1) * (sy - i1);
        long L;
        if (dist1 < con1) {
            L = (long)i1 * iinc + j1 + 1;
        } else if (dist1 > con2) {
            L = (long)(int)sy * iinc + (int)sx + lat;
        } else {
            int j2 = (int)sx, i2 = (int)sy;
            double dist2 = (sx - j2 - 0.5) * (sx - j2 - 0.5) + 3.0 * (sy - i2 - 0.5) * (sy - i2 - 0.5);
            L = dist1 <= dist2 ? (long)i1 * iinc + j1 + 1 : (long)i2 * iinc + j2 + lat;
        }
        if (L < 1 || (size_t)L > lmax) continue;
        cnt[L] += w ? w[k] : 1;
        used[L] = 1;
    }
    int m = 0;
    for (size_t L = 1; L <= lmax; L++) m += used[L];
    *ox = malloc((size_t)(m > 0 ? m : 1) * sizeof **ox);
    *oy = malloc((size_t)(m > 0 ? m : 1) * sizeof **oy);
    *value = malloc((size_t)(m > 0 ? m : 1) * sizeof **value);
    if (!*ox || !*oy || !*value) {
        free(*ox), free(*oy), free(*value);
        *ox = *oy = *value = NULL;
        free(cnt);
        free(used);
        return -1;
    }
    /* hcell2xy(): cell centres, odd rows shifted half a cell */
    double c3 = (xbnds[1] - xbnds[0]) / xbins;
    double c4 = ((ybnds[1] - ybnds[0]) * sqrt(3.0)) / (2 * shape * xbins);
    int r = 0;
    for (size_t L = 1; L <= lmax; L++) {
        if (!used[L]) continue;
        size_t cell = L - 1;
        size_t i = cell / (size_t)jmax, j = cell % (size_t)jmax;
        (*oy)[r] = c4 * (double)i + ybnds[0];
        (*ox)[r] = c3 * (i % 2 == 0 ? (double)j : (double)j + 0.5) + xbnds[0];
        (*value)[r] = cnt[L];
        r++;
    }
    free(cnt);
    free(used);
    return m;
}

static int binhex_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                        char *err, size_t errsz)
{
    const double *x0 = cc_ldata_num(g, CC_A_X), *y0 = cc_ldata_num(g, CC_A_Y);
    const double *w0 = cc_ldata_num(g, CC_A_WEIGHT);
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
    int m = cc_hexbin(x, y, w, n, bw, &ox, &oy, &value);
    if (m == -2) {
        snprintf(err, errsz, "too many hexagons in stat_bin_hex");
        goto done;
    }
    if (m < 0) goto oom;
    res->n = m;
    if (m > 0) {
        double *rx = cc_ldata_set_num(res, CC_A_X), *ry = cc_ldata_set_num(res, CC_A_Y);
        double *rw = cc_ldata_add_extra(res, "width"), *rh = cc_ldata_add_extra(res, "height");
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

static int binhex_compute(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                          char *err, size_t errsz)
{
    return cc_stat_by_group(l, in, out, ctx, binhex_group, err, errsz);
}

const cc_stat CC_STAT_BIN_HEX = { .name = "binhex", .compute = binhex_compute, .default_fill = "count" };
