/*
 * stat_density (ggplot2's StatDensity and compute_density()) on top of a
 * port of R's stats::density() and its bandwidth rules.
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
    *iqr = cc_quantile7(s, n, 0.75) - cc_quantile7(s, n, 0.25);
    free(s);
    return 0;
}

double cc_bw_nrd0(const double *x, int n)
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

double cc_bw_nrd(const double *x, int n)
{
    if (n < 2) return NAN;
    double sd, iqr;
    if (spread(x, n, &sd, &iqr)) return NAN;
    return 1.06 * fmin(sd, iqr / 1.34) * pow((double)n, -0.2);
}

/* The kernels of R's density(), scaled so that their sd is bw. */
static double kernel_at(cc_kernel k, double u, double bw)
{
    double a, ax = fabs(u);
    switch (k) {
    case CC_KERNEL_RECTANGULAR:
        a = bw * sqrt(3.0);
        return ax < a ? 0.5 / a : 0;
    case CC_KERNEL_TRIANGULAR:
        a = bw * sqrt(6.0);
        return ax < a ? (1 - ax / a) / a : 0;
    case CC_KERNEL_EPANECHNIKOV:
        a = bw * sqrt(5.0);
        return ax < a ? 3.0 / 4 * (1 - (ax / a) * (ax / a)) / a : 0;
    case CC_KERNEL_BIWEIGHT:
        a = bw * sqrt(7.0);
        return ax < a ? 15.0 / 16 * (1 - (ax / a) * (ax / a)) * (1 - (ax / a) * (ax / a)) / a : 0;
    case CC_KERNEL_COSINE:
        a = bw / sqrt(1.0 / 3 - 2 / (M_PI * M_PI));
        return ax < a ? (1 + cos(M_PI * u / a)) / (2 * a) : 0;
    case CC_KERNEL_OPTCOSINE:
        a = bw / sqrt(1 - 8 / (M_PI * M_PI));
        return ax < a ? M_PI / 4 * cos(M_PI * u / (2 * a)) / a : 0;
    case CC_KERNEL_GAUSSIAN:
    default: {
        double z = u / bw;
        return 0.398942280401432677939946059934 * exp(-0.5 * z * z) / bw; /* dnorm(u, sd = bw) */
    }
    }
}

int cc_kernel_parse(const char *name, cc_kernel *k)
{
    static const char *names[] = { "gaussian", "rectangular", "triangular", "epanechnikov",
                                   "biweight", "cosine", "optcosine" };
    if (!name) {
        *k = CC_KERNEL_GAUSSIAN;
        return 0;
    }
    for (int i = 0; i < 7; i++)
        if (strcmp(name, names[i]) == 0) {
            *k = (cc_kernel)i;
            return 0;
        }
    /* R's single-letter abbreviations ("g", "e", ...) via match.arg */
    for (int i = 0; i < 7; i++)
        if (name[0] && strncmp(name, names[i], strlen(name)) == 0) {
            *k = (cc_kernel)i;
            return 0;
        }
    return -1;
}

int cc_density(const double *x, const double *w, int nx, double bw, cc_kernel kern, int n_user,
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
    /* BinDist(): linear binning of the weights onto n grid points */
    double xdelta = (up - lo) / (n - 1);
    for (int i = 0; i < nx; i++) {
        if (!isfinite(x[i])) continue;
        double xpos = (x[i] - lo) / xdelta;
        int ix = (int)floor(xpos);
        double fx = xpos - ix, wi = w ? w[i] : 1.0 / nx;
        if (0 <= ix && ix <= n - 2) {
            y[ix] += wi * (1 - fx);
            y[ix + 1] += wi * fx;
        } else if (ix == -1) {
            y[0] += wi * fx;
        } else if (ix == n - 1) {
            y[ix] += wi * (1 - fx);
        }
    }
    /* convolution with the kernel on the same grid (R uses an FFT) */
    for (int j = 0; j < n; j++) k[j] = kernel_at(kern, j * xdelta, bw);
    for (int i = 0; i < n; i++) {
        double s = 0;
        for (int j = 0; j < n; j++) s += y[j] * k[i > j ? i - j : j - i];
        dens[i] = s > 0 ? s : 0;
    }
    /* approx() onto seq(from, to, length.out = n_user) */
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

static int density_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    const CcLayerArgs *p = &l->params;
    const double *x = cc_ldata_num(g, CC_A_X), *w = cc_ldata_num(g, CC_A_WEIGHT);
    double b0 = p->bounds[0] == p->bounds[0] ? p->bounds[0] : -INFINITY;
    double b1 = p->bounds[1] == p->bounds[1] ? p->bounds[1] : INFINITY;
    int n_out = p->n == p->n ? (int)p->n : 512;
    cc_kernel kern;
    if (cc_kernel_parse(p->kernel, &kern)) {
        snprintf(err, errsz, "stat_density(): unknown kernel \"%s\"", p->kernel);
        return -1;
    }
    if (n_out < 2) {
        snprintf(err, errsz, "stat_density(): n must be at least 2");
        return -1;
    }
    double *xs = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *xs);
    double *ws = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *ws);
    double *ox = malloc((size_t)n_out * sizeof *ox), *oy = malloc((size_t)n_out * sizeof *oy);
    double *fx = NULL, *fy = NULL;
    if (!xs || !ws || !ox || !oy) goto oom;
    /* non-NA rows; weights normalised (ggplot2: w / sum(w), else 1 / n) */
    int nx = 0;
    double wsum = 0, range_lo = INFINITY, range_hi = -INFINITY;
    for (int i = 0; i < g->n; i++) {
        if (x[i] != x[i] || (w && w[i] != w[i])) continue;
        range_lo = fmin(range_lo, x[i]);
        range_hi = fmax(range_hi, x[i]);
        xs[nx] = x[i];
        ws[nx] = w ? w[i] : 1;
        wsum += ws[nx];
        nx++;
    }
    double w_sum = w ? wsum : nx;
    /* fit_data_to_bounds(): drop points outside the bounds */
    int m = 0;
    double wk = 0;
    for (int i = 0; i < nx; i++)
        if (xs[i] >= b0 && xs[i] <= b1) xs[m] = xs[i], ws[m] = ws[i], wk += ws[i], m++;
    for (int i = 0; i < m; i++) ws[i] = wk > 0 ? ws[i] / wk : 0;
    if (m < 2) { /* ggplot2 drops groups with fewer than two points */
        free(xs), free(ws), free(ox), free(oy);
        res->n = 0;
        return 0;
    }
    double bw = p->bw;
    if (!(bw == bw)) {
        int nrd = p->bw_rule && strcmp(p->bw_rule, "nrd") == 0;
        if (p->bw_rule && !nrd && strcmp(p->bw_rule, "nrd0") != 0) {
            free(xs), free(ws), free(ox), free(oy);
            snprintf(err, errsz, "stat_density(): unknown bandwidth rule \"%s\"", p->bw_rule);
            return -1;
        }
        bw = nrd ? cc_bw_nrd(xs, m) : cc_bw_nrd0(xs, m);
    }
    bw *= p->adjust == p->adjust ? p->adjust : 1;
    if (!(bw > 0) || !isfinite(bw)) {
        free(xs), free(ws), free(ox), free(oy);
        snprintf(err, errsz, "stat_density(): the bandwidth must be positive");
        return -1;
    }
    /* evaluation range: the x scale (trim = 0) or the data */
    double from = p->trim ? range_lo : ctx->x_range[0], to = p->trim ? range_hi : ctx->x_range[1];
    if (isfinite(b0) || isfinite(b1)) {
        /* density on R's default range, then reflected at the bounds */
        double dlo = INFINITY, dhi = -INFINITY;
        for (int i = 0; i < m; i++) dlo = fmin(dlo, xs[i]), dhi = fmax(dhi, xs[i]);
        fx = malloc((size_t)n_out * sizeof *fx);
        fy = malloc((size_t)n_out * sizeof *fy);
        if (!fx || !fy || cc_density(xs, ws, m, bw, kern, n_out, dlo - 3 * bw, dhi + 3 * bw, fx, fy))
            goto oom;
        double left = fmax(from, b0), right = fmin(to, b1);
        for (int i = 0; i < n_out; i++) {
            double v = left + i * ((right - left) / (n_out - 1));
            if (i == n_out - 1) v = right;
            ox[i] = v;
            oy[i] = interp0(fx, fy, n_out, v) + interp0(fx, fy, n_out, b0 + (b0 - v)) +
                    interp0(fx, fy, n_out, b1 + (b1 - v));
        }
    } else if (cc_density(xs, ws, m, bw, kern, n_out, from, to, ox, oy)) {
        goto oom;
    }
    res->n = n_out;
    double *rx = cc_ldata_set_num(res, CC_A_X);
    double *dens = cc_ldata_add_extra(res, "density");
    double *scaled = cc_ldata_add_extra(res, "scaled");
    double *nd = cc_ldata_add_extra(res, "ndensity");
    double *cnt = cc_ldata_add_extra(res, "count");
    double *wd = cc_ldata_add_extra(res, "wdensity");
    double *nn = cc_ldata_add_extra(res, "n");
    if (!rx || !dens || !scaled || !nd || !cnt || !wd || !nn) goto oom;
    double maxd = 0;
    for (int i = 0; i < n_out; i++)
        if (oy[i] > maxd) maxd = oy[i];
    for (int i = 0; i < n_out; i++) {
        rx[i] = ox[i];
        dens[i] = oy[i];
        scaled[i] = nd[i] = maxd > 0 ? oy[i] / maxd : NAN;
        cnt[i] = oy[i] * m;
        wd[i] = oy[i] * w_sum;
        nn[i] = m;
    }
    free(xs), free(ws), free(ox), free(oy), free(fx), free(fy);
    return 0;
oom:
    free(xs), free(ws), free(ox), free(oy), free(fx), free(fy);
    snprintf(err, errsz, "out of memory in stat_density");
    return -1;
}

static int density_compute(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    if (!cc_ldata_num(in, CC_A_X) || in->aes[CC_A_X].mapped_discrete) {
        memset(out, 0, sizeof *out);
        snprintf(err, errsz, "stat_density() requires a continuous x aesthetic");
        return -1;
    }
    if (cc_ldata_has(in, CC_A_Y)) {
        memset(out, 0, sizeof *out);
        snprintf(err, errsz, "stat_density() must only have an x or y aesthetic, not both");
        return -1;
    }
    return cc_stat_by_group(l, in, out, ctx, density_group, err, errsz);
}

const cc_stat CC_STAT_DENSITY = { "density", density_compute, "density" };
