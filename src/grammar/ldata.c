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
    return 0;
oom:
    cc_ldata_free(dst);
    return -1;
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
    for (int a = 0; a < CC_A_COUNT; a++) {
        if (dst->aes[a].kind != src->aes[a].kind) return -1;
        if (dst->aes[a].kind != CC_VEC_NONE && append_vec(&dst->aes[a], &src->aes[a])) return -1;
    }
    int n = dst->n + src->n;
    if (dst->group || src->group) {
        int *ng = realloc(dst->group, (size_t)(n > 0 ? n : 1) * sizeof(int));
        if (!ng) return -1;
        dst->group = ng;
        for (int i = 0; i < src->n; i++) ng[dst->n + i] = src->group ? src->group[i] : 0;
    }
    for (int k = 0; k < src->nextra; k++) {
        double *v = cc_ldata_extra(dst, src->extra[k].name);
        if (!v) return -1;
        int j = 0;
        while (strcmp(dst->extra[j].name, src->extra[k].name) != 0) j++;
        double *nv = realloc(dst->extra[j].v, (size_t)(n > 0 ? n : 1) * sizeof(double));
        if (!nv) return -1;
        dst->extra[j].v = nv;
        memcpy(nv + dst->n, src->extra[k].v, (size_t)src->n * sizeof(double));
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
