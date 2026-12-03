/*
 * stat_density and stat_ydensity (ggplot2's StatDensity, StatYdensity and
 * compute_density()) on a kernel density estimator that gives the same
 * results as R's stats::density(): the weights linearly binned on a grid of
 * max(512, n) points (a power of two above 512) over [from - 4 bw, to + 4 bw],
 * convolved with the kernel sampled on that grid, and interpolated linearly
 * onto the n requested points; bandwidths by Silverman's and Scott's rules
 * of thumb (bw.nrd0, bw.nrd).
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* sd() and IQR() (quantile type 7) of x[0..n-1], n >= 2. */
static int spread(const double *x, int n, double *sd, double *iqr)
{
    double mean = 0, ss = 0;
    for (int i = 0; i < n; i++) mean += x[i];
    mean /= n;
    for (int i = 0; i < n; i++) ss += (x[i] - mean) * (x[i] - mean);
    *sd = sqrt(ss / (n - 1));
    double *s = malloc((size_t)n * sizeof *s);
    if (!s) return -1;
    memcpy(s, x, (size_t)n * sizeof *s);
    qsort(s, (size_t)n, sizeof *s, cmp_d);
    *iqr = cy_quantile7(s, n, 0.75) - cy_quantile7(s, n, 0.25);
    free(s);
    return 0;
}

double cy_bw_nrd0(const double *x, int n)
{
    if (n < 2) return NAN;
    double hi, iqr;
    if (spread(x, n, &hi, &iqr)) return NAN;
    double lo = fmin(hi, iqr / 1.34);
    if (!(lo > 0)) { /* (lo <- hi) || (lo <- abs(x[1])) || (lo <- 1) */
        lo = hi;
        if (!(lo > 0)) lo = fabs(x[0]);
        if (!(lo > 0)) lo = 1;
    }
    return 0.9 * lo * pow((double)n, -0.2);
}

double cy_bw_nrd(const double *x, int n)
{
    if (n < 2) return NAN;
    double sd, iqr;
    if (spread(x, n, &sd, &iqr)) return NAN;
    return 1.06 * fmin(sd, iqr / 1.34) * pow((double)n, -0.2);
}

/* The kernels of R's density(), scaled so that their sd is bw. */
static double kernel_at(cy_kernel k, double u, double bw)
{
    double a, ax = fabs(u);
    switch (k) {
    case CY_KERNEL_RECTANGULAR:
        a = bw * sqrt(3.0);
        return ax < a ? 0.5 / a : 0;
    case CY_KERNEL_TRIANGULAR:
        a = bw * sqrt(6.0);
        return ax < a ? (1 - ax / a) / a : 0;
    case CY_KERNEL_EPANECHNIKOV:
        a = bw * sqrt(5.0);
        return ax < a ? 3.0 / 4 * (1 - (ax / a) * (ax / a)) / a : 0;
    case CY_KERNEL_BIWEIGHT:
        a = bw * sqrt(7.0);
        return ax < a ? 15.0 / 16 * (1 - (ax / a) * (ax / a)) * (1 - (ax / a) * (ax / a)) / a : 0;
    case CY_KERNEL_COSINE:
        a = bw / sqrt(1.0 / 3 - 2 / (M_PI * M_PI));
        return ax < a ? (1 + cos(M_PI * u / a)) / (2 * a) : 0;
    case CY_KERNEL_OPTCOSINE:
        a = bw / sqrt(1 - 8 / (M_PI * M_PI));
        return ax < a ? M_PI / 4 * cos(M_PI * u / (2 * a)) / a : 0;
    case CY_KERNEL_GAUSSIAN:
    default: {
        double z = u / bw;
        return 0.398942280401432677939946059934 * exp(-0.5 * z * z) / bw; /* dnorm(u, sd = bw) */
    }
    }
}

int cy_kernel_parse(const char *name, cy_kernel *k)
{
    static const char *names[] = { "gaussian", "rectangular", "triangular", "epanechnikov",
                                   "biweight", "cosine", "optcosine" };
    if (!name) {
        *k = CY_KERNEL_GAUSSIAN;
        return 0;
    }
    for (int i = 0; i < 7; i++)
        if (strcmp(name, names[i]) == 0) {
            *k = (cy_kernel)i;
            return 0;
        }
    /* R's single-letter abbreviations ("g", "e", ...) via match.arg */
    for (int i = 0; i < 7; i++)
        if (name[0] && strncmp(name, names[i], strlen(name)) == 0) {
            *k = (cy_kernel)i;
            return 0;
        }
    return -1;
}

int cy_density(const double *x, const double *w, int nx, double bw, cy_kernel kern, int n_user,
               double from, double to, double *out_x, double *out_y)
{
    int n = n_user > 512 ? n_user : 512;
    if (n > 512) n = 1 << (int)ceil(log2((double)n)); /* fast FFT sizes in R */
    double lo = from - 4 * bw, up = to + 4 * bw;
    double *y = calloc((size_t)n, sizeof *y), *k = malloc((size_t)n * sizeof *k);
    double *dens = malloc((size_t)n * sizeof *dens);
    if (!y || !k || !dens) {
        free(y), free(k), free(dens);
        return -1;
    }
    /* Linear binning (Silverman 1982; Wand and Jones 1995, appendix D): a
     * point at fractional grid position p = node + f gives 1 - f of its
     * weight to `node` and f to `node + 1`; shares that would land on
     * nodes outside the grid are dropped. */
    double xdelta = (up - lo) / (n - 1);
    for (int i = 0; i < nx; i++) {
        if (!isfinite(x[i])) continue;
        double p = (x[i] - lo) / xdelta, wi = w ? w[i] : 1.0 / nx;
        double node = floor(p), f = p - node;
        const double share[2] = { 1 - f, f };
        for (int s = 0; s < 2; s++) {
            double at = node + s;
            if (at >= 0 && at <= n - 1) y[(int)at] += wi * share[s];
        }
    }
    /* the binned weights convolved with the kernel sampled on the grid */
    for (int j = 0; j < n; j++) k[j] = kernel_at(kern, j * xdelta, bw);
    for (int i = 0; i < n; i++) {
        double s = 0;
        for (int j = 0; j < n; j++) s += y[j] * k[i > j ? i - j : j - i];
        dens[i] = s > 0 ? s : 0;
    }
    /* linear interpolation onto n_user equally spaced points from..to */
    for (int i = 0; i < n_user; i++) {
        double v = n_user > 1 ? from + i * ((to - from) / (n_user - 1)) : from;
        if (i == n_user - 1) v = to;
        out_x[i] = v;
        double pos = (v - lo) / xdelta;
        int a = (int)floor(pos);
        if (a < 0) a = 0;
        if (a > n - 2) a = n - 2;
        double xa = lo + a * xdelta, xb = lo + (a + 1) * xdelta;
        out_y[i] = dens[a] + (dens[a + 1] - dens[a]) * ((v - xa) / (xb - xa));
    }
    free(y);
    free(k);
    free(dens);
    return 0;
}

/* approxfun(x, y, yleft = 0, yright = 0) at v, x ascending and equally spaced. */
static double interp0(const double *x, const double *y, int n, double v)
{
    if (!(v >= x[0] && v <= x[n - 1])) return 0;
    double step = (x[n - 1] - x[0]) / (n - 1);
    int a = step > 0 ? (int)floor((v - x[0]) / step) : 0;
    if (a > n - 2) a = n - 2;
    if (a < 0) a = 0;
    return y[a] + (y[a + 1] - y[a]) * ((v - x[a]) / (x[a + 1] - x[a]));
}

/* The output of compute_density() for one group. */
typedef struct {
    int n;          /* points */
    double *x, *y;  /* evaluation points and density values */
    int nx;         /* data points used */
    double w_sum;   /* sum of the weights (nx without weights) */
} kde_result;

static void kde_free(kde_result *r)
{
    free(r->x);
    free(r->y);
    memset(r, 0, sizeof *r);
}

/* The bandwidth rule or value of a layer (ggplot2's precompute_bw()), on
 * x[0..n-1]. NaN with `err` set if unknown. */
static double layer_bw(const CyLayerArgs *p, const double *x, int n, const char *fn, char *err, size_t errsz)
{
    if (p->bw == p->bw) return p->bw;
    int nrd = p->bw_rule && strcmp(p->bw_rule, "nrd") == 0;
    if (p->bw_rule && !nrd && strcmp(p->bw_rule, "nrd0") != 0) {
        snprintf(err, errsz, "%s(): unknown bandwidth rule \"%s\"", fn, p->bw_rule);
        return NAN;
    }
    return nrd ? cy_bw_nrd(x, n) : cy_bw_nrd0(x, n);
}

/*
 * ggplot2's compute_density(x, w, from, to, bw, adjust, kernel, n, bounds)
 * for the non-NA values of x (and w). `bw` is a value (NaN: the layer's
 * rule). Returns 0 with out->n = 0 when fewer than two points remain, or
 * -1 with `err` set.
 */
static int compute_density(const CyLayerArgs *p, const double *x, const double *w, int nrow, double bw,
                           double from, double to, const char *fn, kde_result *out, char *err,
                           size_t errsz)
{
    memset(out, 0, sizeof *out);
    double b0 = p->bounds[0] == p->bounds[0] ? p->bounds[0] : -INFINITY;
    double b1 = p->bounds[1] == p->bounds[1] ? p->bounds[1] : INFINITY;
    int n_out = p->n == p->n ? (int)p->n : 512;
    cy_kernel kern;
    if (cy_kernel_parse(p->kernel, &kern)) {
        snprintf(err, errsz, "%s(): unknown kernel \"%s\"", fn, p->kernel);
        return -1;
    }
    if (n_out < 2) {
        snprintf(err, errsz, "%s(): n must be at least 2", fn);
        return -1;
    }
    double *xs = malloc((size_t)(nrow > 0 ? nrow : 1) * sizeof *xs);
    double *ws = malloc((size_t)(nrow > 0 ? nrow : 1) * sizeof *ws);
    double *fx = NULL, *fy = NULL;
    if (!xs || !ws) goto oom;
    int nx = 0;
    double wsum = 0;
    for (int i = 0; i < nrow; i++) {
        if (x[i] != x[i] || (w && w[i] != w[i])) continue;
        xs[nx] = x[i];
        ws[nx] = w ? w[i] : 1;
        wsum += ws[nx];
        nx++;
    }
    out->w_sum = w ? wsum : nx;
    /* fit_data_to_bounds(): drop points outside, renormalise the weights */
    int m = 0;
    double wk = 0;
    for (int i = 0; i < nx; i++)
        if (xs[i] >= b0 && xs[i] <= b1) xs[m] = xs[i], ws[m] = ws[i], wk += ws[i], m++;
    for (int i = 0; i < m; i++) ws[i] = wk > 0 ? ws[i] / wk : 0;
    if (m < 2) { /* ggplot2 drops groups with fewer than two points */
        free(xs), free(ws);
        return 0;
    }
    if (!(bw == bw)) bw = layer_bw(p, xs, m, fn, err, errsz);
    if (!(bw == bw)) {
        free(xs), free(ws);
        return -1;
    }
    bw *= p->adjust == p->adjust ? p->adjust : 1;
    if (!(bw > 0) || !isfinite(bw)) {
        free(xs), free(ws);
        snprintf(err, errsz, "%s(): the bandwidth must be positive", fn);
        return -1;
    }
    int nb = isfinite(b0) + isfinite(b1);
    if (nb) n_out *= nb + 1; /* the range grows by its width per finite bound */
    out->x = malloc((size_t)n_out * sizeof *out->x);
    out->y = malloc((size_t)n_out * sizeof *out->y);
    if (!out->x || !out->y) goto oom;
    if (nb) {
        /* compute_density() + reflect_density(): the density over the range
         * widened beyond each finite bound, folded back at the bounds */
        double width = to - from;
        double r0 = from - (isfinite(b0) ? width : 0), r1 = to + (isfinite(b1) ? width : 0);
        fx = malloc((size_t)n_out * sizeof *fx);
        fy = malloc((size_t)n_out * sizeof *fy);
        if (!fx || !fy || cy_density(xs, ws, m, bw, kern, n_out, r0, r1, fx, fy)) goto oom;
        double left = fmax(r0, b0), right = fmin(r1, b1);
        for (int i = 0; i < n_out; i++) {
            double v = left + i * ((right - left) / (n_out - 1));
            if (i == n_out - 1) v = right;
            out->x[i] = v;
            out->y[i] = interp0(fx, fy, n_out, v) + interp0(fx, fy, n_out, b0 + (b0 - v)) +
                        interp0(fx, fy, n_out, b1 + (b1 - v));
        }
    } else if (cy_density(xs, ws, m, bw, kern, n_out, from, to, out->x, out->y)) {
        goto oom;
    }
    out->n = n_out;
    out->nx = m;
    free(xs), free(ws), free(fx), free(fy);
    return 0;
oom:
    free(xs), free(ws), free(fx), free(fy);
    kde_free(out);
    snprintf(err, errsz, "out of memory in %s()", fn);
    return -1;
}

/* Writes the computed variables of a density into res (n rows from row 0):
 * density, scaled, ndensity, count, wdensity and n. */
static int density_vars(cy_ldata *res, const kde_result *k)
{
    double *dens = cy_ldata_add_extra(res, "density");
    double *scaled = cy_ldata_add_extra(res, "scaled");
    double *nd = cy_ldata_add_extra(res, "ndensity");
    double *cnt = cy_ldata_add_extra(res, "count");
    double *wd = cy_ldata_add_extra(res, "wdensity");
    double *nn = cy_ldata_add_extra(res, "n");
    if (!dens || !scaled || !nd || !cnt || !wd || !nn) return -1;
    double maxd = 0;
    for (int i = 0; i < k->n; i++)
        if (k->y[i] > maxd) maxd = k->y[i];
    for (int i = 0; i < k->n; i++) {
        dens[i] = k->y[i];
        scaled[i] = nd[i] = maxd > 0 ? k->y[i] / maxd : NAN;
        cnt[i] = k->y[i] * k->nx;
        wd[i] = k->y[i] * k->w_sum;
        nn[i] = k->nx;
    }
    return 0;
}

static int density_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    const CyLayerArgs *p = &l->params;
    const double *x = cy_ldata_num(g, CY_A_X), *w = cy_ldata_num(g, CY_A_WEIGHT);
    /* evaluation range: the x scale, or the data with trim = 1 */
    double from = ctx->x_range[0], to = ctx->x_range[1];
    if (p->trim == 1) {
        from = INFINITY, to = -INFINITY;
        for (int i = 0; i < g->n; i++)
            if (x[i] == x[i] && !(w && w[i] != w[i])) from = fmin(from, x[i]), to = fmax(to, x[i]);
    }
    kde_result k;
    if (compute_density(p, x, w, g->n, NAN, from, to, "stat_density", &k, err, errsz)) return -1;
    res->n = k.n;
    if (k.n == 0) return 0;
    double *rx = cy_ldata_set_num(res, CY_A_X);
    if (!rx || density_vars(res, &k)) {
        kde_free(&k);
        snprintf(err, errsz, "out of memory in stat_density");
        return -1;
    }
    memcpy(rx, k.x, (size_t)k.n * sizeof *rx);
    kde_free(&k);
    return 0;
}

static int density_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    if (!cy_ldata_num(in, CY_A_X) || in->aes[CY_A_X].mapped_discrete) {
        memset(out, 0, sizeof *out);
        snprintf(err, errsz, "stat_density() requires a continuous x aesthetic");
        return -1;
    }
    if (cy_ldata_has(in, CY_A_Y)) {
        memset(out, 0, sizeof *out);
        snprintf(err, errsz, "stat_density() must only have an x or y aesthetic, not both");
        return -1;
    }
    return cy_stat_by_group(l, in, out, ctx, density_group, err, errsz);
}

const cy_stat CY_STAT_DENSITY = { .name = "density", .compute = density_compute, .default_y = "density",
    .orient = { .ok = 1, .main_orth = CY_OR_NO, .main_cont = 1 } };

/* ------------------------------------------------------------------------ */
/* stat_ydensity (ggplot2's StatYdensity, for geom_violin)                   */
/* ------------------------------------------------------------------------ */

static int cmp_double_asc(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int ydensity_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                          char *err, size_t errsz)
{
    const CyLayerArgs *p = &l->params;
    const double *x = cy_ldata_num(g, CY_A_X), *y = cy_ldata_num(g, CY_A_Y);
    const double *w = cy_ldata_num(g, CY_A_WEIGHT);
    double *ys = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *ys);
    if (!ys) goto oom;
    int m = 0;
    double lo = INFINITY, hi = -INFINITY, xlo = INFINITY, xhi = -INFINITY;
    for (int i = 0; i < g->n; i++) {
        if (y[i] != y[i]) continue;
        ys[m++] = y[i];
        lo = fmin(lo, y[i]);
        hi = fmax(hi, y[i]);
        if (x[i] == x[i]) xlo = fmin(xlo, x[i]), xhi = fmax(xhi, x[i]);
    }
    if (m < 2) { /* drop = TRUE: groups with fewer than two points */
        free(ys);
        res->n = 0;
        return 0;
    }
    /* calc_bw() on y; the range extends by 3 un-adjusted bandwidths
     * unless trim (the default) */
    double bw = layer_bw(p, ys, m, "stat_ydensity", err, errsz);
    free(ys);
    if (!(bw == bw)) return -1;
    double mod = p->trim == 0 ? 3 : 0;
    kde_result k;
    if (compute_density(p, y, w, g->n, bw, lo - mod * bw, hi + mod * bw, "stat_ydensity", &k, err, errsz))
        return -1;
    res->n = k.n;
    if (k.n == 0) return 0;
    double *ry = cy_ldata_set_num(res, CY_A_Y), *rx = cy_ldata_set_num(res, CY_A_X);
    double *wd = cy_ldata_add_extra(res, "width");
    double *qy = cy_ldata_add_extra(res, "quantile_y");
    if (!ry || !rx || !wd || !qy || density_vars(res, &k)) {
        kde_free(&k);
        goto oom;
    }
    /* ggplot2 4.0: the quantiles of the data (type 7), in the first rows of
     * the group's quantile_y column (NA elsewhere) */
    {
        double probs[8];
        int np = 0;
        if (p->quantiles.n > 0) {
            for (int i = 0; i < p->quantiles.n && np < 8; i++) probs[np++] = p->quantiles.v[i];
        } else if (p->draw_quantiles[0] > 0 && p->draw_quantiles[0] <= 1) {
            while (np < 8 && p->draw_quantiles[np] > 0 && p->draw_quantiles[np] <= 1)
                probs[np] = p->draw_quantiles[np], np++;
        } else {
            probs[0] = 0.25, probs[1] = 0.5, probs[2] = 0.75, np = 3;
        }
        for (int i = 0; i < k.n; i++) qy[i] = NAN;
        double *sv = malloc((size_t)g->n * sizeof *sv);
        if (!sv) {
            kde_free(&k);
            goto oom;
        }
        int ns = 0;
        for (int i = 0; i < g->n; i++)
            if (y[i] == y[i]) sv[ns++] = y[i];
        qsort(sv, (size_t)ns, sizeof *sv, cmp_double_asc);
        for (int q = 0; q < np && q < k.n && ns > 0; q++) {
            double pr = probs[q];
            if (!(pr >= 0 && pr <= 1)) continue;
            double h = (ns - 1) * pr;
            int lq = (int)floor(h);
            qy[q] = lq + 1 < ns ? sv[lq] + (h - lq) * (sv[lq + 1] - sv[lq]) : sv[ns - 1];
        }
        free(sv);
    }
    res->aes[CY_A_X].mapped_discrete = g->aes[CY_A_X].mapped_discrete;
    for (int i = 0; i < k.n; i++) {
        ry[i] = k.x[i];
        rx[i] = (xlo + xhi) / 2; /* mean(range(x)) */
        wd[i] = xhi > xlo ? (xhi - xlo) * 0.9 : NAN;
    }
    kde_free(&k);
    return 0;
oom:
    snprintf(err, errsz, "out of memory in stat_ydensity");
    return -1;
}

static int ydensity_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                            char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    if (!cy_ldata_num(in, CY_A_Y) || in->aes[CY_A_Y].mapped_discrete) {
        snprintf(err, errsz, "stat_ydensity() requires a continuous y aesthetic");
        return -1;
    }
    if (!cy_ldata_num(in, CY_A_X)) {
        snprintf(err, errsz, "stat_ydensity() requires an x aesthetic");
        return -1;
    }
    const char *scale = l->params.scale ? l->params.scale : "area";
    int mode = strcmp(scale, "area") == 0 ? 0 : strcmp(scale, "count") == 0 ? 1 : strcmp(scale, "width") == 0 ? 2 : -1;
    if (mode < 0) {
        snprintf(err, errsz, "stat_ydensity(.scale): scale must be \"area\", \"count\" or \"width\"");
        return -1;
    }
    if (cy_stat_by_group(l, in, out, ctx, ydensity_group, err, errsz)) return -1;
    if (out->n == 0) return 0;
    /* violinwidth: how violins are scaled relative to each other */
    const double *dens = cy_ldata_extra(out, "density"), *sc = cy_ldata_extra(out, "scaled");
    const double *nn = cy_ldata_extra(out, "n");
    double *vw = cy_ldata_add_extra(out, "violinwidth");
    if (!vw) {
        cy_ldata_free(out);
        snprintf(err, errsz, "out of memory in stat_ydensity");
        return -1;
    }
    double maxd = 0, maxn = 0;
    for (int i = 0; i < out->n; i++) {
        if (dens[i] > maxd) maxd = dens[i];
        if (nn[i] > maxn) maxn = nn[i];
    }
    for (int i = 0; i < out->n; i++)
        vw[i] = mode == 2 ? sc[i] : mode == 1 ? dens[i] / maxd * nn[i] / maxn : dens[i] / maxd;
    return 0;
}

const cy_stat CY_STAT_YDENSITY = { .name = "ydensity", .compute = ydensity_compute,
    .orient = { .ok = 1, .main_orth = CY_OR_YES, .group_equal = 1 } };
