/* SPDX-License-Identifier: MIT */
#include "grammar/build.h"
#include "geom/geom.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const cc_aes_id CC_NP_AES[CC_NP_COUNT] = { CC_A_COLOUR, CC_A_FILL, CC_A_SIZE, CC_A_ALPHA,
                                           CC_A_SHAPE, CC_A_LINETYPE, CC_A_LINEWIDTH };

void cc_built_free(cc_built *b)
{
    for (int i = 0; i < b->nlayers; i++) cc_ldata_free(&b->ld[i]);
    free(b->ld);
    cc_scale_free(&b->x);
    cc_scale_free(&b->y);
    for (int k = 0; k < CC_NP_COUNT; k++) cc_scale_free(&b->np[k]);
    memset(b, 0, sizeof *b);
}

typedef int (*aes_pred)(cc_aes_id);

/* Kind of the first vector among the aesthetics matching `pred`, preferring
 * the primary aesthetic (x or y) of each layer. */
static cc_scale_kind position_kind(const cc_built *b, cc_aes_id primary, aes_pred pred)
{
    for (int i = 0; i < b->nlayers; i++) {
        const cc_ldata *d = &b->ld[i];
        if (d->aes[primary].kind == CC_VEC_DISC) return CC_SCALE_DISC;
        if (d->aes[primary].kind == CC_VEC_NUM) return CC_SCALE_CONT;
        for (int a = 0; a < CC_A_COUNT; a++) {
            if (!pred((cc_aes_id)a)) continue;
            if (d->aes[a].kind == CC_VEC_DISC) return CC_SCALE_DISC;
            if (d->aes[a].kind == CC_VEC_NUM) return CC_SCALE_CONT;
        }
    }
    return CC_SCALE_NONE;
}

/* Trains a discrete position scale and maps the discrete vectors of the
 * matching aesthetics to positions 1..n (ggplot's mapped_discrete). */
static int map_discrete_positions(cc_built *b, cc_scale *s, aes_pred pred, char *err, size_t errsz)
{
    for (int i = 0; i < b->nlayers; i++)
        for (int a = 0; a < CC_A_COUNT; a++)
            if (pred((cc_aes_id)a) && cc_scale_train_disc(s, &b->ld[i].aes[a])) goto oom;
    for (int i = 0; i < b->nlayers; i++) {
        cc_ldata *d = &b->ld[i];
        for (int a = 0; a < CC_A_COUNT; a++) {
            cc_vec *v = &d->aes[a];
            if (!pred((cc_aes_id)a) || v->kind != CC_VEC_DISC) continue;
            if (s->kind != CC_SCALE_DISC) {
                snprintf(err, errsz, "discrete value supplied to the continuous %s scale",
                         cc_aes_name(s->aes));
                return -1;
            }
            cc_vec m;
            if (cc_vec_new_num(&m, v->n)) goto oom;
            for (int r = 0; r < v->n; r++) {
                int k = cc_scale_level_index(s, cc_vec_label(v, r));
                m.num[r] = k >= 0 ? k + 1 : NAN;
            }
            m.mapped_discrete = 1;
            cc_vec_free(v);
            *v = m;
        }
    }
    return 0;
oom:
    snprintf(err, errsz, "out of memory mapping positions");
    return -1;
}

static void train_position(cc_built *b, cc_scale *s, aes_pred pred)
{
    s->has_range = 0;
    for (int i = 0; i < b->nlayers; i++)
        for (int a = 0; a < CC_A_COUNT; a++) {
            const cc_vec *v = &b->ld[i].aes[a];
            if (pred((cc_aes_id)a) && v->kind == CC_VEC_NUM) cc_scale_train_num(s, v->num, v->n);
        }
}

int cc_build(const cc_plot_impl *p, cc_built *b, char *err, size_t errsz)
{
    memset(b, 0, sizeof *b);
    cc_scale_init(&b->x, CC_A_X);
    cc_scale_init(&b->y, CC_A_Y);
    for (int k = 0; k < CC_NP_COUNT; k++) cc_scale_init(&b->np[k], CC_NP_AES[k]);
    b->nlayers = p->nlayers;
    b->ld = calloc((size_t)(p->nlayers > 0 ? p->nlayers : 1), sizeof *b->ld);
    if (!b->ld) goto oom;
    char e[300];

    /* 1. aesthetics, groups, parameter data; default titles from mappings */
    for (int i = 0; i < p->nlayers; i++) {
        const cc_layer *l = &p->layers[i];
        if (l->geom->params_data && l->geom->params_data(&b->ld[i], l, e, sizeof e) == 0 &&
            b->ld[i].n > 0) {
            /* reference line from parameters: data already built */
        } else if (cc_layer_compute_aesthetics(p, l, &b->ld[i], e, sizeof e)) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
            goto fail;
        }
        CcAes m = cc_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
        for (int a = 0; a < CC_A_COUNT; a++)
            if (!b->title[a] && cc_aes_get(&m, (cc_aes_id)a)) b->title[a] = cc_aes_get(&m, (cc_aes_id)a);
    }

    /* 2. discrete positions */
    b->x.kind = position_kind(b, CC_A_X, cc_aes_is_x);
    b->y.kind = position_kind(b, CC_A_Y, cc_aes_is_y);
    if (map_discrete_positions(b, &b->x, cc_aes_is_x, err, errsz)) goto fail;
    if (map_discrete_positions(b, &b->y, cc_aes_is_y, err, errsz)) goto fail;

    /* 3. stats, with the x dimension for binning */
    train_position(b, &b->x, cc_aes_is_x);
    cc_stat_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.x_range[0] = b->x.has_range ? b->x.range[0] : 0;
    ctx.x_range[1] = b->x.has_range ? b->x.range[1] : 1;
    for (int i = 0; i < p->nlayers; i++) {
        const cc_layer *l = &p->layers[i];
        cc_ldata out;
        if (l->stat->compute(l, &b->ld[i], &out, &ctx, e, sizeof e)) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
            goto fail;
        }
        cc_ldata_free(&b->ld[i]);
        b->ld[i] = out;
        /* map_statistic: computed variable -> y (after_stat) */
        const char *dy = l->stat->default_y;
        if (dy && !cc_ldata_has(&out, CC_A_Y) && cc_ldata_extra(&out, dy)) {
            double *y = cc_ldata_set_num(&b->ld[i], CC_A_Y);
            if (!y) goto oom;
            memcpy(y, cc_ldata_extra(&b->ld[i], dy), (size_t)b->ld[i].n * sizeof(double));
            if (!b->title[CC_A_Y]) b->title[CC_A_Y] = dy;
        }
        for (int r = 0; r < l->geom->nrequired; r++) {
            cc_aes_id a = l->geom->required[r];
            if (b->ld[i].n > 0 && !cc_ldata_has(&b->ld[i], a)) {
                snprintf(err, errsz, "layer %d: geom_%s() requires the %s aesthetic", i + 1,
                         l->geom->name, cc_aes_name(a));
                goto fail;
            }
        }
    }

    /* 4. geom setup and position adjustment */
    for (int i = 0; i < p->nlayers; i++) {
        const cc_layer *l = &p->layers[i];
        if (l->geom->setup_data && l->geom->setup_data(&b->ld[i], l, e, sizeof e)) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
            goto fail;
        }
        if (l->position->compute(&b->ld[i], l, e, sizeof e)) {
            snprintf(err, errsz, "layer %d (position_%s): %s", i + 1, l->position->name, e);
            goto fail;
        }
    }

    /* 5. position scales; non-position scales */
    if (b->x.kind == CC_SCALE_NONE) b->x.kind = CC_SCALE_CONT;
    if (b->y.kind == CC_SCALE_NONE) b->y.kind = CC_SCALE_CONT;
    train_position(b, &b->x, cc_aes_is_x);
    train_position(b, &b->y, cc_aes_is_y);
    for (int k = 0; k < CC_NP_COUNT; k++) {
        cc_scale *s = &b->np[k];
        cc_aes_id a = CC_NP_AES[k];
        for (int i = 0; i < b->nlayers && s->kind == CC_SCALE_NONE; i++) {
            if (b->ld[i].aes[a].kind == CC_VEC_DISC) s->kind = CC_SCALE_DISC;
            else if (b->ld[i].aes[a].kind == CC_VEC_NUM) s->kind = CC_SCALE_CONT;
        }
        if (s->kind == CC_SCALE_NONE) continue;
        for (int i = 0; i < b->nlayers; i++) {
            const cc_vec *v = &b->ld[i].aes[a];
            if (v->kind == CC_VEC_DISC && cc_scale_train_disc(s, v)) goto oom;
            if (v->kind == CC_VEC_NUM && s->kind == CC_SCALE_CONT) cc_scale_train_num(s, v->num, v->n);
        }
        for (int i = 0; i < b->nlayers; i++)
            if (cc_scale_map(s, &b->ld[i], e, sizeof e)) {
                snprintf(err, errsz, "layer %d: %s", i + 1, e);
                goto fail;
            }
    }

    /* 6. view ranges and breaks */
    cc_scale_view_range(&b->x, p->xlim, p->expand, b->xr);
    cc_scale_view_range(&b->y, p->ylim, p->expand, b->yr);
    cc_scale_breaks(&b->x, b->xr, &b->xb);
    cc_scale_breaks(&b->y, b->yr, &b->yb);
    return 0;
oom:
    snprintf(err, errsz, "out of memory building the plot");
fail:
    cc_built_free(b);
    return -1;
}
