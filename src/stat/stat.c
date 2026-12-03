/* SPDX-License-Identifier: MIT */
#include "stat/stat.h"
#include "runtime/thread.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Per-group driver                                                          */
/* ------------------------------------------------------------------------ */

/* True if aesthetic `a` of `g` has one value in all rows (NA counts as a value). */
static int is_constant(const cy_vec *v)
{
    for (int i = 1; i < v->n; i++) {
        if (v->kind == CY_VEC_NUM) {
            double x = v->num[0], y = v->num[i];
            if (!(x == y || (x != x && y != y))) return 0;
        } else if (v->code[i] != v->code[0]) {
            return 0;
        }
    }
    return 1;
}

/* Fills `dst` (length n) with the first value of `src`, keeping levels. */
static int repeat_first(cy_vec *dst, const cy_vec *src, int n)
{
    int *idx = malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    if (!idx) return -1;
    for (int i = 0; i < n; i++) idx[i] = 0;
    int rc = cy_vec_subset(dst, src, idx, n);
    free(idx);
    return rc;
}

/* Groups are computed on the render's threads when there is enough data
 * (each into its own result, joined in group order afterwards). */
#define GROUP_THREADS_MIN_ROWS 2000
#define GROUP_ERR 300

typedef struct {
    const cy_layer *l;
    const cy_stat_ctx *ctx;
    cy_stat_group_fn fn;
    cy_ldata *sub, *res;
    int *rc;       /* per group: 0 done, -1 failed, 1 empty (skipped) */
    char *err;     /* GROUP_ERR per group */
} group_job;

static void run_group(void *c, int g)
{
    group_job *j = c;
    if (j->rc[g] == 1) return;
    memset(&j->res[g], 0, sizeof j->res[g]);
    j->rc[g] = j->fn(j->l, &j->sub[g], &j->res[g], j->ctx, j->err + (size_t)g * GROUP_ERR, GROUP_ERR) ? -1 : 0;
}

int cy_stat_by_group(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                     cy_stat_group_fn fn, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    int ng = in->ngroups > 0 ? in->ngroups : 0;
    size_t nb = (size_t)(ng > 0 ? ng : 1);
    int *idx = malloc((size_t)(in->n > 0 ? in->n : 1) * sizeof(int));
    cy_ldata *sub = calloc(nb, sizeof *sub), *res = calloc(nb, sizeof *res);
    int *rc = calloc(nb, sizeof *rc);
    char *errs = calloc(nb, GROUP_ERR);
    int ok = idx && sub && res && rc && errs;
    /* each group's rows */
    for (int g = 0; ok && g < ng; g++) {
        int m = 0;
        for (int i = 0; i < in->n; i++)
            if (in->group[i] == g) idx[m++] = i;
        if (m == 0) rc[g] = 1;
        else if (cy_ldata_subset(&sub[g], in, idx, m)) ok = 0;
    }
    free(idx);
    if (!ok) goto oom;
    group_job job = { l, ctx, fn, sub, res, rc, errs };
    struct cy_pool *pool = ng > 1 && in->n >= GROUP_THREADS_MIN_ROWS ? ctx->pool : NULL;
    cy_pool_run(pool, ng, run_group, &job);
    /* joined in group order; the first failing group reports */
    for (int g = 0; g < ng; g++)
        if (rc[g] < 0) {
            snprintf(err, errsz, "%s", errs + (size_t)g * GROUP_ERR);
            goto fail;
        }
    for (int g = 0; g < ng; g++) {
        if (rc[g] == 1) continue;
        cy_ldata *r = &res[g];
        /* carry constant aesthetics; set the group */
        for (int a = 0; a < CY_A_COUNT; a++) {
            if (r->aes[a].kind != CY_VEC_NONE || sub[g].aes[a].kind == CY_VEC_NONE) continue;
            if (a == CY_A_GROUP || is_constant(&sub[g].aes[a]))
                if (repeat_first(&r->aes[a], &sub[g].aes[a], r->n)) goto oom;
        }
        free(r->group);
        r->group = malloc((size_t)(r->n > 0 ? r->n : 1) * sizeof(int));
        if (!r->group) goto oom;
        for (int i = 0; i < r->n; i++) r->group[i] = g;
        r->ngroups = in->ngroups;
        r->no_group = in->no_group;
        if (r->n > 0 && cy_ldata_append(out, r)) goto oom;
    }
    for (int g = 0; g < ng; g++) cy_ldata_free(&sub[g]), cy_ldata_free(&res[g]);
    free(sub), free(res), free(rc), free(errs);
    out->ngroups = in->ngroups;
    out->no_group = in->no_group;
    if (!out->group) out->group = malloc(sizeof(int)); /* keep non-NULL */
    return 0;
oom:
    snprintf(err, errsz, "out of memory in stat");
fail:
    for (int g = 0; sub && res && g < ng; g++) cy_ldata_free(&sub[g]), cy_ldata_free(&res[g]);
    free(sub), free(res), free(rc), free(errs);
    cy_ldata_free(out);
    return -1;
}

/* ------------------------------------------------------------------------ */
/* stat_identity                                                             */
/* ------------------------------------------------------------------------ */

static int identity_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out,
                            const cy_stat_ctx *ctx, char *err, size_t errsz)
{
    if (cy_ldata_subset(out, in, NULL, in->n)) {
        snprintf(err, errsz, "out of memory in stat_identity");
        return -1;
    }
    return 0;
}

const cy_stat CY_STAT_IDENTITY = { .name = "identity", .compute = identity_compute };

/* ------------------------------------------------------------------------ */
/* stat_count                                                                */
/* ------------------------------------------------------------------------ */

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int count_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                       char *err, size_t errsz)
{
    const double *x = cy_ldata_num(g, CY_A_X);
    if (!x) {
        snprintf(err, errsz, "stat_count() requires an x aesthetic");
        return -1;
    }
    const double *w = cy_ldata_num(g, CY_A_WEIGHT);
    double *u = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *u);
    if (!u) goto oom;
    int m = 0;
    for (int i = 0; i < g->n; i++)
        if (!(x[i] != x[i])) u[m++] = x[i]; /* NA x removed (na.rm) */
    qsort(u, (size_t)m, sizeof *u, cmp_d);
    int k = 0;
    for (int i = 0; i < m; i++)
        if (k == 0 || u[k - 1] != u[i]) u[k++] = u[i];

    res->n = k;
    double *rx = cy_ldata_set_num(res, CY_A_X);
    double *cnt = cy_ldata_add_extra(res, "count");
    double *prop = cy_ldata_add_extra(res, "prop");
    if (!rx || !cnt || !prop) goto oom;
    res->aes[CY_A_X].mapped_discrete = g->aes[CY_A_X].mapped_discrete;
    for (int j = 0; j < k; j++) rx[j] = u[j], cnt[j] = 0;
    for (int i = 0; i < g->n; i++) {
        if (x[i] != x[i]) continue;
        int lo = 0, hi = k - 1;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (u[mid] < x[i]) lo = mid + 1;
            else hi = mid;
        }
        double wi = w ? w[i] : 1.0;
        if (wi == wi) cnt[lo] += wi;
    }
    double total = 0;
    for (int j = 0; j < k; j++) total += fabs(cnt[j]);
    for (int j = 0; j < k; j++) prop[j] = total > 0 ? cnt[j] / total : NAN;
    if (l->params.width == l->params.width) {
        double *wd = cy_ldata_add_extra(res, "width");
        if (!wd) goto oom;
        for (int j = 0; j < k; j++) wd[j] = l->params.width;
    }
    free(u);
    return 0;
oom:
    free(u);
    snprintf(err, errsz, "out of memory in stat_count");
    return -1;
}

static int count_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                         char *err, size_t errsz)
{
    if (cy_ldata_has(in, CY_A_Y)) {
        snprintf(err, errsz, "stat_count() must only have an x or y aesthetic, not both");
        return -1;
    }
    return cy_stat_by_group(l, in, out, ctx, count_group, err, errsz);
}

const cy_stat CY_STAT_COUNT = { .name = "count", .compute = count_compute, .default_y = "count",
    .orient = { .ok = 1, .main_orth = CY_OR_NO } };

/* ------------------------------------------------------------------------ */
/* stat_bin (ggplot2's bin_breaks_* / bin_vector)                           */
/* ------------------------------------------------------------------------ */

static int is_set(double v) { return v == v; }

int cy_bin_breaks_width(const double range[2], double width, double center, double boundary,
                        double *breaks, int maxb)
{
    if (!(width > 0)) return 0;
    if (!is_set(boundary)) boundary = is_set(center) ? center - width / 2 : width / 2;
    double shift = floor((range[0] - boundary) / width);
    double origin = boundary + shift * width;
    /* small correction so max(x) == a break does not add an extra bin */
    double max_x = range[1] + (1 - 1e-08) * width;
    if ((max_x - origin) / width > 1e6) return -1;
    int nb = 0;
    for (int i = 0;; i++) { /* seq(origin, max_x, width) */
        double b = origin + i * width;
        if (b > max_x + 1e-10 * width) break;
        if (nb >= maxb) return -1;
        breaks[nb++] = b;
    }
    if (nb == 1 && maxb >= 2) breaks[nb++] = breaks[0] + width;
    return nb;
}

/* R's x %% y for doubles (myfmod) */
static double rmod(double x, double y)
{
    double t = x - floor(x / y) * y;
    return t - floor(t / y) * y;
}

int cy_bin_breaks_bins(const double range[2], int bins, double center, double boundary,
                       double *breaks, int maxb)
{
    double width;
    if (range[1] - range[0] < 1e-10 * fmax(1.0, fabs(range[0]))) {
        width = 0.1;
    } else if (bins == 1) {
        width = range[1] - range[0];
        boundary = range[0];
        center = NAN;
    } else {
        width = (range[1] - range[0]) / (bins - 1);
        /* ggplot2 >= 4.0: boundary <- boundary %||% (x_range[1] - width / 2) */
        if (!is_set(center) && !is_set(boundary)) boundary = range[0] - width / 2;
        /* a range end on the bin grid would add a bin: use bins intervals */
        if (is_set(boundary) && (rmod(range[0], width) == rmod(boundary, width) ||
                                 rmod(range[1], width) == rmod(boundary, width)))
            width = (range[1] - range[0]) / bins;
    }
    return cy_bin_breaks_width(range, width, center, boundary, breaks, maxb);
}

static int cmp_d2(const void *a, const void *b) { return cmp_d(a, b); }

static int bin_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                     char *err, size_t errsz)
{
    const double *x = cy_ldata_num(g, CY_A_X);
    if (!x || g->aes[CY_A_X].mapped_discrete) {
        snprintf(err, errsz, "stat_bin() requires a continuous x aesthetic");
        return -1;
    }
    const CyLayerArgs *p = &l->params;
    double range[2] = { ctx->x_range[0], ctx->x_range[1] };
    enum { MAXB = 100002 };
    double *br = malloc(MAXB * sizeof *br);
    if (!br) goto oom;
    int nb;
    if (is_set(p->binwidth)) {
        if (!(p->binwidth > 0)) {
            free(br);
            snprintf(err, errsz, "stat_bin(.binwidth): binwidth must be positive");
            return -1;
        }
        nb = cy_bin_breaks_width(range, p->binwidth, p->center, p->boundary, br, MAXB);
    } else {
        int bins = is_set(p->bins) ? (int)p->bins : 30;
        if (bins < 1) {
            free(br);
            snprintf(err, errsz, "stat_bin(.bins): bins must be at least 1");
            return -1;
        }
        nb = cy_bin_breaks_bins(range, bins, p->center, p->boundary, br, MAXB);
    }
    if (nb < 2) {
        free(br);
        snprintf(err, errsz, "stat_bin(.bins, .binwidth): too many or too few bins");
        return -1;
    }
    int nbin = nb - 1;
    int right = !(p->closed && strcmp(p->closed, "left") == 0);

    /* fuzzy breaks, as ggplot2's bin_breaks(): eps = 1e-08 * median(diff) */
    double *d = malloc((size_t)nbin * sizeof *d), *fz = malloc((size_t)nb * sizeof *fz);
    if (!d || !fz) {
        free(d);
        free(fz);
        goto oom;
    }
    for (int i = 0; i < nbin; i++) d[i] = br[i + 1] - br[i];
    qsort(d, (size_t)nbin, sizeof *d, cmp_d2);
    double med = nbin % 2 ? d[nbin / 2] : 0.5 * (d[nbin / 2 - 1] + d[nbin / 2]);
    double eps = 1e-08 * med;
    for (int i = 0; i < nb; i++) {
        double f = right ? (i == 0 ? -eps : eps) : (i == nb - 1 ? eps : -eps);
        fz[i] = br[i] + f;
    }
    free(d);

    int pad = p->pad == 1; /* geom_freqpoly: an empty bin at each end */
    res->n = nbin + 2 * pad;
    double *rx = cy_ldata_set_num(res, CY_A_X);
    double *xmin = cy_ldata_set_num(res, CY_A_XMIN);
    double *xmax = cy_ldata_set_num(res, CY_A_XMAX);
    double *cnt = cy_ldata_add_extra(res, "count");
    double *dens = cy_ldata_add_extra(res, "density");
    double *ncnt = cy_ldata_add_extra(res, "ncount");
    double *nden = cy_ldata_add_extra(res, "ndensity");
    double *wd = cy_ldata_add_extra(res, "width");
    if (!rx || !xmin || !xmax || !cnt || !dens || !ncnt || !nden || !wd) {
        free(fz);
        goto oom;
    }
    /* the real bins start after the leading pad row */
    rx += pad, xmin += pad, xmax += pad, cnt += pad, dens += pad, ncnt += pad, nden += pad, wd += pad;
    const double *w = cy_ldata_num(g, CY_A_WEIGHT);
    for (int i = 0; i < g->n; i++) {
        double v = x[i];
        if (v != v) continue;
        /* cut(include.lowest = TRUE): right-closed (a, b], first [a, b] */
        int lo = 0, hi = nbin - 1, k = -1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            double a = fz[mid], b = fz[mid + 1];
            int inside = right ? ((v > a || (mid == 0 && v >= a)) && v <= b)
                               : (v >= a && (v < b || (mid == nbin - 1 && v <= b)));
            if (inside) { k = mid; break; }
            if (right ? v <= a : v < a) hi = mid - 1;
            else lo = mid + 1;
        }
        if (k < 0) continue; /* outside the scale range */
        double wi = w ? w[i] : 1.0;
        if (wi == wi) cnt[k] += wi;
    }
    double total = 0, maxc = 0, maxd = 0;
    for (int k = 0; k < nbin; k++) total += fabs(cnt[k]);
    for (int k = 0; k < nbin; k++) {
        wd[k] = br[k + 1] - br[k];
        rx[k] = 0.5 * (br[k] + br[k + 1]);
        xmin[k] = rx[k] - wd[k] / 2;
        xmax[k] = rx[k] + wd[k] / 2;
        dens[k] = total > 0 ? cnt[k] / wd[k] / total : 0;
        if (fabs(cnt[k]) > maxc) maxc = fabs(cnt[k]);
        if (fabs(dens[k]) > maxd) maxd = fabs(dens[k]);
    }
    for (int k = 0; k < nbin; k++) {
        ncnt[k] = maxc > 0 ? cnt[k] / maxc : 0;
        nden[k] = maxd > 0 ? dens[k] / maxd : 0;
    }
    if (pad) { /* zero-count bins one width beyond each end */
        int e[2] = { -1, nbin };
        double pw[2] = { wd[0], wd[nbin - 1] };
        double c0[2] = { rx[0] - pw[0], rx[nbin - 1] + pw[1] };
        for (int k = 0; k < 2; k++) {
            int j = e[k];
            rx[j] = c0[k];
            wd[j] = pw[k];
            xmin[j] = c0[k] - pw[k] / 2;
            xmax[j] = c0[k] + pw[k] / 2;
            cnt[j] = dens[j] = ncnt[j] = nden[j] = 0;
        }
    }
    free(fz);
    free(br);
    return 0;
oom:
    free(br);
    snprintf(err, errsz, "out of memory in stat_bin");
    return -1;
}

static int bin_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                       char *err, size_t errsz)
{
    if (cy_ldata_has(in, CY_A_Y)) {
        snprintf(err, errsz, "stat_bin() must only have an x or y aesthetic, not both");
        return -1;
    }
    return cy_stat_by_group(l, in, out, ctx, bin_group, err, errsz);
}

const cy_stat CY_STAT_BIN = { .name = "bin", .compute = bin_compute, .default_y = "count",
    .orient = { .ok = 1, .main_orth = CY_OR_NO } };

/* ------------------------------------------------------------------------ */
/* Lookup                                                                    */
/* ------------------------------------------------------------------------ */

const cy_stat *cy_stat_find(const char *name)
{
    const cy_stat *all[] = { &CY_STAT_IDENTITY, &CY_STAT_COUNT, &CY_STAT_BIN, &CY_STAT_ALIGN,
                             &CY_STAT_BOXPLOT, &CY_STAT_DENSITY,
                             &CY_STAT_YDENSITY, &CY_STAT_SMOOTH, &CY_STAT_CONTOUR, &CY_STAT_DENSITY_2D,
                             &CY_STAT_BIN_2D, &CY_STAT_BIN_HEX };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (name && strcmp(name, all[i]->name) == 0) return all[i];
    return NULL;
}
