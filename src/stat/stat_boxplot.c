/*
 * stat_boxplot (ggplot2's StatBoxplot): five-number summaries per group,
 * Tukey whiskers and outliers.
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* R's quantile(x, p, type = 7) of sorted x[0..n-1], n >= 1, with R's
 * arithmetic: (1 - h) * x[lo] + h * x[hi]. */
double cy_quantile7(const double *x, int n, double p)
{
    double index = 1 + (n - 1) * p;
    int lo = (int)floor(index), hi = (int)ceil(index);
    double qs = x[lo - 1];
    if (index > lo && x[hi - 1] != qs) {
        double h = index - lo;
        qs = (1 - h) * qs + h * x[hi - 1];
    }
    return qs;
}

/* ggplot2's resolution(x, zero = TRUE, discrete = TRUE). */
static double resolution_zero(const cy_vec *v)
{
    if (v->mapped_discrete || v->n == 0) return 1;
    double *u = malloc(((size_t)v->n + 1) * sizeof *u);
    if (!u) return 1;
    int m = 0;
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < v->n; i++)
        if (isfinite(v->num[i])) {
            u[m++] = v->num[i];
            lo = fmin(lo, v->num[i]);
            hi = fmax(hi, v->num[i]);
        }
    if (m == 0 || hi - lo <= 1000 * DBL_EPSILON * fmax(fabs(lo), fabs(hi))) {
        free(u);
        return 1; /* zero_range() */
    }
    u[m++] = 0;
    qsort(u, (size_t)m, sizeof *u, cmp_d);
    double r = INFINITY, tol = sqrt(DBL_EPSILON);
    for (int i = 1; i < m; i++)
        if (u[i] - u[i - 1] > tol && u[i] - u[i - 1] < r) r = u[i] - u[i - 1];
    free(u);
    return isfinite(r) ? r : 1;
}

static int boxplot_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    const double *y = cy_ldata_num(g, CY_A_Y), *x = cy_ldata_num(g, CY_A_X);
    double *ys = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *ys);
    if (!ys) goto oom;
    int m = 0;
    for (int i = 0; i < g->n; i++)
        if (y[i] == y[i]) ys[m++] = y[i]; /* NA removed (na.rm) */
    if (m == 0) { /* nothing to summarise */
        free(ys);
        res->n = 0;
        return 0;
    }
    qsort(ys, (size_t)m, sizeof *ys, cmp_d);
    double q[5];
    for (int k = 0; k < 5; k++) q[k] = cy_quantile7(ys, m, k * 0.25);
    double coef = l->params.coef == l->params.coef ? l->params.coef : 1.5;
    double iqr = q[3] - q[1];
    double lo_fence = q[1] - coef * iqr, hi_fence = q[3] + coef * iqr;
    int nout = 0;
    for (int i = 0; i < g->n; i++)
        if (y[i] == y[i] && (y[i] < lo_fence || y[i] > hi_fence)) nout++;
    if (nout > 0) { /* whiskers: range(c(lower, middle, upper, non-outliers)) */
        double a = fmin(q[1], fmin(q[2], q[3])), b = fmax(q[1], fmax(q[2], q[3]));
        for (int k = 0; k < m; k++)
            if (!(ys[k] < lo_fence || ys[k] > hi_fence)) a = fmin(a, ys[k]), b = fmax(b, ys[k]);
        q[0] = a;
        q[4] = b;
    }
    double width = ctx->width, xlo = INFINITY, xhi = -INFINITY;
    for (int i = 0; i < g->n; i++)
        if (x[i] == x[i]) xlo = fmin(xlo, x[i]), xhi = fmax(xhi, x[i]);
    if (xhi > xlo) width = (xhi - xlo) * 0.9; /* several x in one group */

    res->n = 1;
    cy_aes_id ids[5] = { CY_A_YMIN, CY_A_LOWER, CY_A_MIDDLE, CY_A_UPPER, CY_A_YMAX };
    for (int k = 0; k < 5; k++) {
        double *v = cy_ldata_set_num(res, ids[k]);
        if (!v) goto oom;
        v[0] = q[k];
    }
    double *rx = cy_ldata_set_num(res, CY_A_X);
    double *wd = cy_ldata_add_extra(res, "width");
    double *rel = cy_ldata_add_extra(res, "relvarwidth");
    double *nu = cy_ldata_add_extra(res, "notchupper");
    double *nl = cy_ldata_add_extra(res, "notchlower");
    if (!rx || !wd || !rel || !nu || !nl || cy_ldata_add_outliers(res)) goto oom;
    res->aes[CY_A_X].mapped_discrete = g->aes[CY_A_X].mapped_discrete;
    rx[0] = (xlo + xhi) / 2; /* mean(range(x)) */
    wd[0] = width;
    rel[0] = sqrt((double)m);
    nu[0] = q[2] + 1.58 * iqr / sqrt((double)m);
    nl[0] = q[2] - 1.58 * iqr / sqrt((double)m);
    if (nout > 0) { /* in data order, as data$y[outliers] */
        if (!(res->outl[0] = malloc((size_t)nout * sizeof(double)))) goto oom;
        for (int i = 0; i < g->n; i++)
            if (y[i] == y[i] && (y[i] < lo_fence || y[i] > hi_fence))
                res->outl[0][res->noutl[0]++] = y[i];
    }
    free(ys);
    return 0;
oom:
    free(ys);
    snprintf(err, errsz, "out of memory in stat_boxplot");
    return -1;
}

static int boxplot_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                           char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    if (!cy_ldata_num(in, CY_A_Y)) {
        snprintf(err, errsz, "stat_boxplot() requires a continuous y aesthetic");
        return -1;
    }
    if (cy_ldata_has(in, CY_A_WEIGHT)) {
        snprintf(err, errsz, "stat_boxplot(): weights are not supported");
        return -1;
    }
    /* setup_data: x defaults to 0 (one box) */
    cy_ldata tmp;
    if (cy_ldata_subset(&tmp, in, NULL, in->n)) goto oom;
    if (!cy_ldata_has(&tmp, CY_A_X)) {
        double *x = cy_ldata_set_num(&tmp, CY_A_X);
        if (!x) {
            cy_ldata_free(&tmp);
            goto oom;
        }
        for (int i = 0; i < tmp.n; i++) x[i] = 0;
    } else if (!cy_ldata_num(&tmp, CY_A_X)) {
        cy_ldata_free(&tmp);
        snprintf(err, errsz, "stat_boxplot(): x must be numeric or discrete");
        return -1;
    }
    /* setup_params: width = resolution(x, discrete = TRUE) * 0.75 */
    cy_stat_ctx c = *ctx;
    c.width = l->params.width == l->params.width ? l->params.width
                                                 : resolution_zero(&tmp.aes[CY_A_X]) * 0.75;
    int rc = cy_stat_by_group(l, &tmp, out, &c, boxplot_group, err, errsz);
    cy_ldata_free(&tmp);
    return rc;
oom:
    snprintf(err, errsz, "out of memory in stat_boxplot");
    return -1;
}

const cy_stat CY_STAT_BOXPLOT = { .name = "boxplot", .compute = boxplot_compute,
    .orient = { .ok = 1, .main_orth = CY_OR_YES, .group_equal = 1 } };
