/* SPDX-License-Identifier: MIT */
#include "grammar/ldata.h"
#include "grammar/plot.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cc_ldata_free(cc_ldata *d)
{
    for (int a = 0; a < CC_A_COUNT; a++) cc_vec_free(&d->aes[a]);
    free(d->group);
    for (int k = 0; k < d->nextra; k++) free(d->extra[k].v);
    if (d->outl)
        for (int i = 0; i < d->n; i++) free(d->outl[i]);
    free(d->outl);
    free(d->noutl);
    free(d->colour_v);
    free(d->fill_v);
    free(d->size_v);
    free(d->alpha_v);
    free(d->linewidth_v);
    free(d->shape_v);
    free(d->linetype_v);
    memset(d, 0, sizeof *d);
}

double *cc_ldata_set_num(cc_ldata *d, cc_aes_id id)
{
    cc_vec_free(&d->aes[id]);
    if (cc_vec_new_num(&d->aes[id], d->n)) return NULL;
    return d->aes[id].num;
}

double *cc_ldata_extra(const cc_ldata *d, const char *name)
{
    for (int k = 0; k < d->nextra; k++)
        if (strcmp(d->extra[k].name, name) == 0) return d->extra[k].v;
    return NULL;
}

double *cc_ldata_add_extra(cc_ldata *d, const char *name)
{
    double *v = cc_ldata_extra(d, name);
    if (v) return v;
    if (d->nextra >= CC_LDATA_MAX_EXTRA) return NULL;
    v = calloc((size_t)(d->n > 0 ? d->n : 1), sizeof(double));
    if (!v) return NULL;
    snprintf(d->extra[d->nextra].name, sizeof d->extra[0].name, "%s", name);
    d->extra[d->nextra++].v = v;
    return v;
}

int cc_ldata_add_outliers(cc_ldata *d)
{
    if (d->outl) return 0;
    size_t m = (size_t)(d->n > 0 ? d->n : 1);
    d->outl = calloc(m, sizeof *d->outl);
    d->noutl = calloc(m, sizeof *d->noutl);
    if (!d->outl || !d->noutl) {
        free(d->outl);
        free(d->noutl);
        d->outl = NULL;
        d->noutl = NULL;
        return -1;
    }
    return 0;
}

/* Copies list `k` of `src` into row `i` of `dst`. */
static int copy_outliers(cc_ldata *dst, int i, const cc_ldata *src, int k)
{
    int n = src->noutl[k];
    dst->noutl[i] = n;
    dst->outl[i] = NULL;
    if (n == 0) return 0;
    dst->outl[i] = malloc((size_t)n * sizeof(double));
    if (!dst->outl[i]) return -1;
    memcpy(dst->outl[i], src->outl[k], (size_t)n * sizeof(double));
    return 0;
}

/* Copies selected rows of a double array (idx NULL = all m). */
static double *pick(const double *src, const int *idx, int m)
{
    double *r = malloc((size_t)(m > 0 ? m : 1) * sizeof(double));
    if (r)
        for (int i = 0; i < m; i++) r[i] = src[idx ? idx[i] : i];
    return r;
}

int cc_ldata_subset(cc_ldata *dst, const cc_ldata *src, const int *idx, int m)
{
    memset(dst, 0, sizeof *dst);
    dst->n = m;
    dst->ngroups = src->ngroups;
    dst->no_group = src->no_group;
    for (int a = 0; a < CC_A_COUNT; a++)
        if (src->aes[a].kind != CC_VEC_NONE && cc_vec_subset(&dst->aes[a], &src->aes[a], idx, m))
            goto oom;
    if (src->group) {
        dst->group = malloc((size_t)(m > 0 ? m : 1) * sizeof(int));
        if (!dst->group) goto oom;
        for (int i = 0; i < m; i++) dst->group[i] = src->group[idx ? idx[i] : i];
    }
    for (int k = 0; k < src->nextra; k++) {
        snprintf(dst->extra[k].name, sizeof dst->extra[k].name, "%s", src->extra[k].name);
        if (!(dst->extra[k].v = pick(src->extra[k].v, idx, m))) goto oom;
        dst->nextra = k + 1;
    }
    if (src->outl) {
        if (cc_ldata_add_outliers(dst)) goto oom;
        for (int i = 0; i < m; i++)
            if (copy_outliers(dst, i, src, idx ? idx[i] : i)) goto oom;
    }
    return 0;
oom:
    cc_ldata_free(dst);
    return -1;
}

/* A vector shaped like `like` (kind, levels) holding n NA values. */
static int na_vec(cc_vec *dst, const cc_vec *like, int n)
{
    if (like->kind == CC_VEC_NUM) {
        if (cc_vec_new_num(dst, n)) return -1;
        for (int i = 0; i < n; i++) dst->num[i] = NAN;
        dst->mapped_discrete = like->mapped_discrete;
        return 0;
    }
    if (cc_vec_subset(dst, like, NULL, 0)) return -1; /* levels, no rows */
    int *c = realloc(dst->code, (size_t)(n > 0 ? n : 1) * sizeof(int));
    if (!c) {
        cc_vec_free(dst);
        return -1;
    }
    for (int i = 0; i < n; i++) c[i] = -1;
    dst->code = c;
    dst->n = n;
    return 0;
}

/* Appends src's vector to dst's (both of the same kind). */
static int append_vec(cc_vec *dst, const cc_vec *src)
{
    int n = dst->n + src->n;
    if (dst->kind == CC_VEC_NUM) {
        double *nv = realloc(dst->num, (size_t)(n > 0 ? n : 1) * sizeof(double));
        if (!nv) return -1;
        dst->num = nv;
        memcpy(nv + dst->n, src->num, (size_t)src->n * sizeof(double));
    } else if (dst->kind == CC_VEC_DISC) {
        int *nc = realloc(dst->code, (size_t)(n > 0 ? n : 1) * sizeof(int));
        if (!nc) return -1;
        dst->code = nc;
        /* levels are shared by construction (same source column) */
        memcpy(nc + dst->n, src->code, (size_t)src->n * sizeof(int));
    }
    dst->n = n;
    return 0;
}

int cc_ldata_append(cc_ldata *dst, const cc_ldata *src)
{
    if (dst->n == 0 && dst->nextra == 0) {
        int any = 0;
        for (int a = 0; a < CC_A_COUNT; a++) any |= dst->aes[a].kind != CC_VEC_NONE;
        if (!any) { /* empty destination: becomes a copy */
            cc_ldata_free(dst);
            return cc_ldata_subset(dst, src, NULL, src->n);
        }
    }
    /* like vctrs::vec_rbind(): a column missing on one side is NA there */
    for (int a = 0; a < CC_A_COUNT; a++) {
        cc_vec *dv = &dst->aes[a];
        const cc_vec *sv = &src->aes[a];
        if (dv->kind == CC_VEC_NONE && sv->kind == CC_VEC_NONE) continue;
        if (dv->kind == CC_VEC_NONE && na_vec(dv, sv, dst->n)) return -1;
        if (sv->kind == CC_VEC_NONE) {
            cc_vec pad;
            if (na_vec(&pad, dv, src->n)) return -1;
            int rc = append_vec(dv, &pad);
            cc_vec_free(&pad);
            if (rc) return -1;
            continue;
        }
        if (dv->kind != sv->kind || append_vec(dv, sv)) return -1;
    }
    int n = dst->n + src->n;
    if (dst->group || src->group) {
        int *ng = realloc(dst->group, (size_t)(n > 0 ? n : 1) * sizeof(int));
        if (!ng) return -1;
        dst->group = ng;
        for (int i = 0; i < src->n; i++) ng[dst->n + i] = src->group ? src->group[i] : 0;
    }
    for (int k = 0; k < dst->nextra; k++) /* extras only in dst: NA rows */
        if (!cc_ldata_extra(src, dst->extra[k].name)) {
            double *nv = realloc(dst->extra[k].v, (size_t)(n > 0 ? n : 1) * sizeof(double));
            if (!nv) return -1;
            dst->extra[k].v = nv;
            for (int i = dst->n; i < n; i++) nv[i] = NAN;
        }
    for (int k = 0; k < src->nextra; k++) {
        if (!cc_ldata_extra(dst, src->extra[k].name)) { /* only in src: NA above */
            double *v = cc_ldata_add_extra(dst, src->extra[k].name);
            if (!v) return -1;
            for (int i = 0; i < dst->n; i++) v[i] = NAN;
        }
        int j = 0;
        while (strcmp(dst->extra[j].name, src->extra[k].name) != 0) j++;
        double *nv = realloc(dst->extra[j].v, (size_t)(n > 0 ? n : 1) * sizeof(double));
        if (!nv) return -1;
        dst->extra[j].v = nv;
        memcpy(nv + dst->n, src->extra[k].v, (size_t)src->n * sizeof(double));
    }
    if ((dst->outl != NULL) != (src->outl != NULL)) return -1;
    if (src->outl) {
        size_t m = (size_t)(n > 0 ? n : 1);
        double **no = realloc(dst->outl, m * sizeof *no);
        if (!no) return -1;
        dst->outl = no;
        int *nn = realloc(dst->noutl, m * sizeof *nn);
        if (!nn) return -1;
        dst->noutl = nn;
        for (int i = 0; i < src->n; i++) {
            dst->outl[dst->n + i] = NULL; /* keeps free() safe on failure */
            dst->noutl[dst->n + i] = 0;
        }
        for (int i = 0; i < src->n; i++)
            if (copy_outliers(dst, dst->n + i, src, i)) {
                dst->n = n; /* the copied rows are owned now */
                return -1;
            }
    }
    dst->n = n;
    return 0;
}

int cc_ldata_add_group(cc_ldata *d)
{
    const cc_vec *cols[CC_A_COUNT];
    int nc = 0;
    if (d->aes[CC_A_GROUP].kind != CC_VEC_NONE) {
        cols[nc++] = &d->aes[CC_A_GROUP];
    } else {
        for (int a = 0; a < CC_A_COUNT; a++)
            if (a != CC_A_LABEL && d->aes[a].kind == CC_VEC_DISC) cols[nc++] = &d->aes[a];
    }
    free(d->group);
    d->group = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof(int));
    if (!d->group) return -1;
    d->no_group = nc == 0;
    d->ngroups = cc_vec_group_ids(cols, nc, d->n, d->group);
    return d->ngroups < 0 ? -1 : 0;
}

int cc_layer_compute_aesthetics(const cc_plot_impl *plot, const cc_layer *layer, cc_ldata *out,
                                char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    const CcDataFrame *df = layer->data ? layer->data : plot->data;
    CcAes m = cc_aes_merge(&plot->mapping, &layer->mapping, layer->params.inherit_aes);
    out->n = df ? cc_df_nrow(df) : 0;
    for (int a = 0; a < CC_A_COUNT; a++) {
        const char *expr = cc_aes_get(&m, (cc_aes_id)a);
        if (!expr) continue;
        char e[200];
        cc_stage st;
        if (cc_stage_parse(expr, &st, e, sizeof e)) {
            snprintf(err, errsz, "aes %s = \"%s\": %s", cc_aes_name((cc_aes_id)a), expr, e);
            cc_ldata_free(out);
            return -1;
        }
        if (st.kind != CC_STAGE_START) continue; /* set after the stat / the scales */
        if (cc_eval_aes(df, expr, &out->aes[a], e, sizeof e)) {
            snprintf(err, errsz, "aes %s = \"%s\": %s", cc_aes_name((cc_aes_id)a), expr, e);
            cc_ldata_free(out);
            return -1;
        }
    }
    if (cc_ldata_add_group(out)) {
        snprintf(err, errsz, "out of memory computing groups");
        cc_ldata_free(out);
        return -1;
    }
    return 0;
}

void cc_ldata_flip(cc_ldata *d)
{
    static const cc_aes_id pairs[][2] = { { CC_A_X, CC_A_Y },       { CC_A_XMIN, CC_A_YMIN },
                                          { CC_A_XMAX, CC_A_YMAX }, { CC_A_XEND, CC_A_YEND },
                                          { CC_A_XINTERCEPT, CC_A_YINTERCEPT } };
    for (size_t k = 0; k < sizeof pairs / sizeof *pairs; k++) {
        cc_vec t = d->aes[pairs[k][0]];
        d->aes[pairs[k][0]] = d->aes[pairs[k][1]];
        d->aes[pairs[k][1]] = t;
    }
}
