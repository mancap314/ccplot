/*
 * stat_align: aligns groups on common x positions so areas can be stacked
 * (ggplot2's StatAlign, the default stat of geom_area()).
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int sort_unique(double *v, int n)
{
    qsort(v, (size_t)n, sizeof *v, cmp_d);
    int k = 0;
    for (int i = 0; i < n; i++)
        if (k == 0 || v[k - 1] != v[i]) v[k++] = v[i];
    return k;
}

typedef struct {
    double x, y;
} xy;

static int cmp_xy(const void *a, const void *b) { return cmp_d(&((const xy *)a)->x, &((const xy *)b)->x); }

static int align_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                       char *err, size_t errsz)
{
    const double *x = cc_ldata_num(g, CC_A_X), *y = cc_ldata_num(g, CC_A_Y);
    if (!x || !y) {
        snprintf(err, errsz, "stat_align() requires x and y aesthetics");
        return -1;
    }
    xy *p = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *p);
    if (!p) goto oom;
    int m = 0;
    for (int i = 0; i < g->n; i++)
        if (x[i] == x[i] && y[i] == y[i]) p[m].x = x[i], p[m].y = y[i], m++;
    qsort(p, (size_t)m, sizeof *p, cmp_xy); /* stable enough: ties keep x */
    /* several observations at one x: keep the first and last, the first
     * shifted left by `adjust` (a vertical step) */
    int k = 0;
    for (int i = 0; i < m;) {
        int j = i;
        while (j + 1 < m && p[j + 1].x == p[i].x) j++;
        if (j > i) {
            xy first = p[i], last = p[j];
            first.x -= ctx->adjust;
            p[k++] = first;
            p[k++] = last;
        } else {
            p[k++] = p[i];
        }
        i = j + 1;
    }
    int distinct = 0;
    for (int i = 0; i < k; i++)
        if (i == 0 || p[i].x != p[i - 1].x) distinct++;
    if (distinct < 2) { /* not enough data to align: empty result */
        free(p);
        res->n = 0;
        return 0;
    }
    /* linear interpolation (approxfun, rule 1) at the panel locations */
    double *ox = malloc((size_t)(ctx->nloc + 2) * sizeof *ox);
    double *oy = malloc((size_t)(ctx->nloc + 2) * sizeof *oy);
    if (!ox || !oy) {
        free(ox);
        free(oy);
        free(p);
        goto oom;
    }
    int n = 1, s = 0;
    for (int q = 0; q < ctx->nloc; q++) {
        double t = ctx->loc[q];
        if (t < p[0].x || t > p[k - 1].x) continue;
        while (s + 1 < k && p[s + 1].x < t) s++;
        double v;
        if (t == p[s].x) v = p[s].y;
        else if (s + 1 < k && t == p[s + 1].x) v = p[s + 1].y;
        else v = p[s].y + (p[s + 1].y - p[s].y) * (t - p[s].x) / (p[s + 1].x - p[s].x);
        ox[n] = t;
        oy[n] = v;
        n++;
    }
    ox[0] = ox[1] - ctx->adjust;
    oy[0] = 0;
    ox[n] = ox[n - 1] + ctx->adjust;
    oy[n] = 0;
    n++;
    free(p);

    res->n = n;
    double *rx = cc_ldata_set_num(res, CC_A_X), *ry = cc_ldata_set_num(res, CC_A_Y);
    double *pad = cc_ldata_add_extra(res, "align_padding");
    if (!rx || !ry || !pad) {
        free(ox);
        free(oy);
        goto oom;
    }
    for (int i = 0; i < n; i++) {
        rx[i] = ox[i];
        ry[i] = oy[i];
        pad[i] = i == 0 || i == n - 1;
    }
    free(ox);
    free(oy);
    return 0;
oom:
    snprintf(err, errsz, "out of memory in stat_align");
    return -1;
}

static int align_compute(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    const double *x = cc_ldata_num(in, CC_A_X);
    if (!x || !cc_ldata_num(in, CC_A_Y)) {
        snprintf(err, errsz, "stat_align() requires x and y aesthetics");
        return -1;
    }
    double *u = malloc((size_t)(3 * in->n + 1) * sizeof *u);
    if (!u) goto oom;
    int m = 0;
    for (int i = 0; i < in->n; i++)
        if (x[i] == x[i]) u[m++] = x[i];
    m = sort_unique(u, m);
    double adjust = 0;
    if (m >= 2) {
        adjust = (u[m - 1] - u[0]) * 0.001;
        for (int i = 1; i < m; i++) adjust = fmin(adjust, (u[i] - u[i - 1]) / 3);
    }
    int base = m;
    for (int i = 0; i < base; i++) u[m++] = u[i] - adjust, u[m++] = u[i] + adjust;
    m = sort_unique(u, m);

    cc_stat_ctx c2 = *ctx;
    c2.loc = u;
    c2.nloc = m;
    c2.adjust = adjust;
    int rc = cc_stat_by_group(l, in, out, &c2, align_group, err, errsz);
    free(u);
    return rc;
oom:
    snprintf(err, errsz, "out of memory in stat_align");
    return -1;
}

const cc_stat CC_STAT_ALIGN = { .name = "align", .compute = align_compute,
    .orient = { .ok = 1, .ambiguous = 1 } };
