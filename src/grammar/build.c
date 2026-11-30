/* SPDX-License-Identifier: MIT */
#include "grammar/build.h"
#include "runtime/thread.h"
#include "grammar/expr.h"
#include "geom/geom.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const cc_aes_id CC_NP_AES[CC_NP_COUNT] = { CC_A_COLOUR, CC_A_FILL, CC_A_SIZE, CC_A_ALPHA,
                                           CC_A_SHAPE, CC_A_LINETYPE, CC_A_LINEWIDTH };

void cc_built_free(cc_built *b)
{
    if (b->ld)
        for (int i = 0; i < b->nlayers * b->npanels; i++) cc_ldata_free(&b->ld[i]);
    free(b->ld);
    free(b->flipped);
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) {
        cc_scale_free(&b->xs[s]);
        cc_scale_free(&b->ys[s]);
    }
    free(b->xb);
    free(b->yb);
    for (int k = 0; k < CC_NP_COUNT; k++) cc_scale_free(&b->np[k]);
    cc_facet_layout_free(&b->facet);
    memset(b, 0, sizeof *b);
}

int cc_built_layer_has(const cc_built *b, int layer, cc_aes_id a)
{
    for (int p = 0; p < b->npanels; p++)
        if (cc_ldata_has(cc_built_ld(b, layer, p), a)) return 1;
    return 0;
}

typedef int (*aes_pred)(cc_aes_id);

static void scale_limits(const cc_scale_opts *o, double lim[2]);

/* Kind of the first vector among the aesthetics matching `pred`. */
static cc_scale_kind position_kind(const cc_built *b, cc_aes_id primary, aes_pred pred)
{
    for (int i = 0; i < b->nlayers * b->npanels; i++) {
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

/* Trains the discrete scale of each slot on its panels and maps discrete
 * positions to 1..n (ggplot's mapped_discrete). */
static int map_discrete_positions(cc_built *b, cc_scale *scales, const int *slot, aes_pred pred,
                                  char *err, size_t errsz)
{
    for (int l = 0; l < b->nlayers; l++)
        for (int p = 0; p < b->npanels; p++)
            for (int a = 0; a < CC_A_COUNT; a++)
                if (pred((cc_aes_id)a) && cc_scale_train_disc(&scales[slot[p]], &cc_built_ld(b, l, p)->aes[a]))
                    goto oom;
    /* scale_x_discrete(limits): exactly these levels, in this order */
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) {
        const cc_scale_opts *o = scales[s].opts;
        if (!o || o->ndlimits <= 0 || scales[s].kind != CC_SCALE_DISC) continue;
        for (int k = 0; k < scales[s].nlevels; k++) free(scales[s].levels[k]);
        free(scales[s].levels);
        scales[s].levels = calloc((size_t)o->ndlimits, sizeof *scales[s].levels);
        scales[s].nlevels = 0;
        if (!scales[s].levels) goto oom;
        for (int k = 0; k < o->ndlimits; k++) {
            size_t len = strlen(o->dlimits[k]) + 1;
            if (!(scales[s].levels[k] = malloc(len))) goto oom;
            memcpy(scales[s].levels[k], o->dlimits[k], len);
            scales[s].nlevels++;
        }
        scales[s].all_char = 0;
    }
    for (int l = 0; l < b->nlayers; l++)
        for (int p = 0; p < b->npanels; p++) {
            cc_ldata *d = cc_built_ld(b, l, p);
            cc_scale *s = &scales[slot[p]];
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

static void train_positions(cc_built *b, cc_scale *scales, int nslots, const int *slot, aes_pred pred,
                            aes_pred flipped_pred)
{
    for (int s = 0; s < nslots; s++) scales[s].has_range = 0;
    for (int l = 0; l < b->nlayers; l++) {
        aes_pred pr = b->flipped && b->flipped[l] ? flipped_pred : pred;
        for (int p = 0; p < b->npanels; p++)
            for (int a = 0; a < CC_A_COUNT; a++) {
                const cc_vec *v = &cc_built_ld(b, l, p)->aes[a];
                if (pr((cc_aes_id)a) && v->kind == CC_VEC_NUM) {
                    cc_scale_train_num(&scales[slot[p]], v->num, v->n);
                    if (v->time_kind && !scales[slot[p]].time_kind) scales[slot[p]].time_kind = v->time_kind;
                }
            }
    }
    /* continuous limits replace the trained range (NA sides keep it) */
    for (int s = 0; s < nslots; s++) {
        const cc_scale_opts *o = scales[s].opts;
        if (!o || scales[s].kind == CC_SCALE_DISC) continue;
        double lim[2];
        scale_limits(o, lim);
        for (int k = 0; k < 2; k++) {
            if (lim[k] != lim[k]) continue;
            if (!scales[s].has_range) scales[s].range[0] = scales[s].range[1] = lim[k], scales[s].has_range = 1;
            scales[s].range[k] = lim[k];
        }
    }
}

/* The aesthetic in the geom's frame of a horizontal layer. */
static cc_aes_id frame_aes(cc_aes_id a, int flipped)
{
    static const cc_aes_id pairs[][2] = { { CC_A_X, CC_A_Y },       { CC_A_XMIN, CC_A_YMIN },
                                          { CC_A_XMAX, CC_A_YMAX }, { CC_A_XEND, CC_A_YEND },
                                          { CC_A_XINTERCEPT, CC_A_YINTERCEPT } };
    if (!flipped) return a;
    for (size_t k = 0; k < sizeof pairs / sizeof *pairs; k++) {
        if (a == pairs[k][0]) return pairs[k][1];
        if (a == pairs[k][1]) return pairs[k][0];
    }
    return a;
}

/* The scale transform for a stat-mapped aesthetic `a` of layer i, given in
 * the geom's frame (map_statistic() transforms these values). */
static cc_trans stat_trans(const cc_plot_impl *p, const cc_built *b, int i, cc_aes_id a)
{
    cc_aes_id pa = frame_aes(a, b->flipped[i]);
    if (cc_aes_is_x(pa)) return (cc_trans)p->pos[0].trans;
    if (cc_aes_is_y(pa)) return (cc_trans)p->pos[1].trans;
    return CC_TRANS_IDENTITY;
}

/* A scale's limits in transformed space, sorted; NaN sides are open. */
static void scale_limits(const cc_scale_opts *o, double lim[2])
{
    lim[0] = cc_trans_apply(o->trans, o->limits[0]);
    lim[1] = cc_trans_apply(o->trans, o->limits[1]);
    if (lim[0] > lim[1]) {
        double t = lim[0];
        lim[0] = lim[1], lim[1] = t;
    }
}

/* oob = censor: continuous position values outside the scale limits become
 * NA (ggplot2's map_position(), before and after the stat and after the
 * position adjustment). `in_frame`: the data are in the geom's frame. */
static void censor_positions(const cc_plot_impl *p, const cc_built *b, int in_frame)
{
    if (p->pos[0].limits[0] != p->pos[0].limits[0] && p->pos[0].limits[1] != p->pos[0].limits[1] &&
        p->pos[1].limits[0] != p->pos[1].limits[0] && p->pos[1].limits[1] != p->pos[1].limits[1])
        return;
    double lim[2][2];
    scale_limits(&p->pos[0], lim[0]);
    scale_limits(&p->pos[1], lim[1]);
    for (int i = 0; i < b->nlayers; i++)
        for (int q = 0; q < b->npanels; q++) {
            cc_ldata *d = cc_built_ld(b, i, q);
            for (int a = 0; a < CC_A_COUNT; a++) {
                cc_aes_id pa = in_frame ? frame_aes((cc_aes_id)a, b->flipped[i]) : (cc_aes_id)a;
                int axis = cc_aes_is_x(pa) ? 0 : cc_aes_is_y(pa) ? 1 : -1;
                cc_vec *v = &d->aes[a];
                if (axis < 0 || v->kind != CC_VEC_NUM || v->mapped_discrete) continue;
                double lo = lim[axis][0], hi = lim[axis][1];
                for (int r = 0; r < d->n; r++)
                    if (isfinite(v->num[r]) && (v->num[r] < lo || v->num[r] > hi)) v->num[r] = NAN;
            }
        }
}

/* after_stat() mappings of layer i, panel d: computed variables (or
 * computed aesthetics) copied into the mapped aesthetics. */
/* after_stat() variables: the stat's computed columns, then the
 * aesthetics by name (in the layer's own orientation). */
typedef struct {
    const cc_ldata *d;
    int flipped;
    char missing[64]; /* the first unknown name ("" when none) */
} stat_vars;

static int stat_lookup(void *ctx, const char *name, cc_vec *out)
{
    stat_vars *sv = ctx;
    const double *src = cc_ldata_extra(sv->d, name);
    if (!src)
        for (int s = 0; s < CC_A_MAPPABLE && !src; s++)
            if (strcmp(cc_aes_name((cc_aes_id)s), name) == 0) {
                cc_aes_id t = frame_aes((cc_aes_id)s, sv->flipped);
                if (sv->d->aes[t].kind == CC_VEC_DISC) return cc_vec_copy(out, &sv->d->aes[t]) ? -1 : 0;
                src = cc_ldata_num(sv->d, t);
            }
    if (!src) {
        if (!sv->missing[0]) snprintf(sv->missing, sizeof sv->missing, "%s", name);
        return 1;
    }
    if (cc_vec_new_num(out, sv->d->n)) return -1;
    memcpy(out->num, src, (size_t)sv->d->n * sizeof *src);
    return 0;
}

static int map_after_stat(const cc_plot_impl *p, const cc_built *b, int i, cc_ldata *d, char *err,
                          size_t errsz)
{
    const cc_layer *l = &p->layers[i];
    CcAes m = cc_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
    for (int a = 0; a < CC_A_MAPPABLE; a++) {
        const char *expr = cc_aes_get(&m, (cc_aes_id)a);
        cc_stage st;
        if (!expr || cc_stage_parse(expr, &st, err, errsz) || st.kind != CC_STAGE_AFTER_STAT) continue;
        if (d->n == 0) continue;
        cc_expr *x;
        char e[200];
        if (cc_expr_parse(st.expr, &x, e, sizeof e)) {
            snprintf(err, errsz, "aes %s = \"%s\": %s", cc_aes_name((cc_aes_id)a), expr, e);
            return -1;
        }
        stat_vars sv = { d, b->flipped[i], "" };
        cc_vec res;
        int rc = cc_expr_eval(x, d->n, stat_lookup, &sv, &res, e, sizeof e);
        cc_expr_free(x);
        if (rc && sv.missing[0]) {
            snprintf(err, errsz, "aes %s = \"%s\": stat_%s computes no variable \"%s\"",
                     cc_aes_name((cc_aes_id)a), expr, l->stat->name, sv.missing);
            return -1;
        }
        if (rc) {
            snprintf(err, errsz, "aes %s = \"%s\": %s", cc_aes_name((cc_aes_id)a), expr, e);
            return -1;
        }
        cc_aes_id t = frame_aes((cc_aes_id)a, b->flipped[i]);
        if (res.kind != CC_VEC_NUM) { /* a discrete result replaces the aesthetic as is */
            cc_vec_free(&d->aes[t]);
            d->aes[t] = res;
            continue;
        }
        double *v = cc_ldata_set_num(d, t);
        if (!v) {
            cc_vec_free(&res);
            snprintf(err, errsz, "out of memory building the plot");
            return -1;
        }
        d->aes[t].time_kind = res.time_kind;
        cc_trans tr = stat_trans(p, b, i, t);
        for (int r = 0; r < d->n; r++) v[r] = cc_trans_apply(tr, res.num[r]);
        cc_vec_free(&res);
    }
    return 0;
}

/* after_scale() colour / fill of layer i, panel d, from the scaled (or
 * constant / default) colours of the layer. */
static int map_after_scale(const cc_plot_impl *p, int i, cc_ldata *d)
{
    const cc_layer *l = &p->layers[i];
    CcAes m = cc_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
    char e[160];
    for (int t = 0; t < 2; t++) {
        cc_aes_id a = t == 0 ? CC_A_COLOUR : CC_A_FILL;
        cc_stage st;
        if (cc_stage_parse(cc_aes_get(&m, a), &st, e, sizeof e) || st.kind != CC_STAGE_AFTER_SCALE) continue;
        cc_rgba *v = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *v);
        if (!v) return -1;
        for (int r = 0; r < d->n; r++) {
            cc_rgba c = st.src == CC_A_COLOUR ? cc_geom_colour(d, l, r) : cc_geom_fill(d, l, r);
            v[r] = st.alpha == st.alpha ? cc_with_alpha(c, st.alpha) : c;
        }
        if (a == CC_A_COLOUR) free(d->colour_v), d->colour_v = v;
        else free(d->fill_v), d->fill_v = v;
    }
    return 0;
}

/*
 * ggplot2's has_flipped_aes(): whether layer i is horizontal. An explicit
 * orientation wins; otherwise the stat's rule (or the geom's, for identity
 * stats) looks at which positions are present, ranges, discreteness and
 * per-group constancy. -1 with `err` set for an invalid orientation.
 */
static int detect_flipped(const cc_built *b, int i, const cc_layer *l, char *err, size_t errsz)
{
    const cc_orient_rule *r = l->stat->orient.ok ? &l->stat->orient : &l->geom->orient;
    const char *o = l->params.orientation;
    if (o && strcmp(o, "x") != 0 && strcmp(o, "y") != 0) {
        snprintf(err, errsz, "orientation must be \"x\" or \"y\", not \"%s\"", o);
        return -1;
    }
    if (!r->ok) return 0;
    if (o) return o[0] == 'y';
    int has_x = cc_built_layer_has(b, i, CC_A_X), has_y = cc_built_layer_has(b, i, CC_A_Y);
    if (r->main_orth != CC_OR_NA && has_x != has_y) return !has_y == (r->main_orth == CC_OR_YES);
    if (r->range_orth != CC_OR_NA) {
        if (cc_built_layer_has(b, i, CC_A_YMIN) || cc_built_layer_has(b, i, CC_A_YMAX))
            return r->range_orth != CC_OR_YES;
        if (cc_built_layer_has(b, i, CC_A_XMIN) || cc_built_layer_has(b, i, CC_A_XMAX))
            return r->range_orth == CC_OR_YES;
    }
    if (r->ambiguous) return 0;
    int xd = 0, yd = 0;
    for (int q = 0; q < b->npanels; q++) {
        const cc_ldata *d = cc_built_ld(b, i, q);
        xd |= d->aes[CC_A_X].kind == CC_VEC_NUM && d->aes[CC_A_X].mapped_discrete;
        yd |= d->aes[CC_A_Y].kind == CC_VEC_NUM && d->aes[CC_A_Y].mapped_discrete;
    }
    if (xd != yd) return yd != r->main_cont;
    if (r->group_equal) {
        /* each group with a single x (vertical) or a single y (horizontal) */
        for (int axis = 0; axis < 2; axis++) {
            cc_aes_id a = axis == 0 ? CC_A_X : CC_A_Y;
            if (!(axis == 0 ? has_x : has_y)) continue;
            int total = 0, all_single = 1;
            for (int q = 0; q < b->npanels && all_single; q++) {
                const cc_ldata *d = cc_built_ld(b, i, q);
                const double *v = cc_ldata_num(d, a);
                total += d->n;
                if (!v) continue;
                for (int g = 0; g < d->ngroups && all_single; g++) {
                    int seen = 0;
                    double first = 0;
                    for (int k = 0; k < d->n; k++) {
                        if (d->group[k] != g) continue;
                        if (!seen) first = v[k], seen = 1;
                        else if (v[k] != first) {
                            all_single = 0;
                            break;
                        }
                    }
                }
            }
            if (total == 1 || all_single) return axis == 1;
        }
    }
    return 0;
}

/* Splits a layer's full data into per-panel tables. */
static int split_panels(cc_built *b, int l, cc_ldata *full, const int *panel, int has_vars,
                        char *err, size_t errsz)
{
    int *idx = malloc((size_t)(full->n > 0 ? full->n : 1) * sizeof *idx);
    if (!idx) goto oom;
    for (int p = 0; p < b->npanels; p++) {
        int m = 0;
        for (int i = 0; i < full->n; i++)
            if (!has_vars || panel[i] == p) idx[m++] = i;
        cc_ldata *d = cc_built_ld(b, l, p);
        if (cc_ldata_subset(d, full, idx, m)) goto oom;
    }
    free(idx);
    return 0;
oom:
    free(idx);
    snprintf(err, errsz, "out of memory splitting facets");
    return -1;
}

/* coord_trans() view of a continuous scale (CoordTrans$setup_panel_params):
 * the limits (coord limits first) are transformed, expanded in transformed
 * units (out), and mapped back to give the range on which the scale's own
 * breaks are computed. The breaks stay in scale units (the draw context
 * transforms them); those the transform cannot show are dropped. */
static int coord_trans_view(const cc_scale *s, const double lim[2], int expand, cc_trans t, double out[2],
                            cc_breaks *br)
{
    double lo, hi;
    if (lim[0] == lim[0] && lim[1] == lim[1]) lo = lim[0], hi = lim[1];
    else if (s->has_range) lo = s->range[0], hi = s->range[1];
    else lo = 0, hi = 1;
    double c0 = cc_trans_apply(t, lo), c1 = cc_trans_apply(t, hi);
    cc_scale tmp = *s; /* expand_range4() on the increasing pair */
    tmp.has_range = 1;
    tmp.range[0] = fmin(c0, c1), tmp.range[1] = fmax(c0, c1);
    cc_scale_view_range(&tmp, NULL, expand, out);
    double d0 = cc_trans_inverse(t, out[0]), d1 = cc_trans_inverse(t, out[1]);
    if (t == CC_TRANS_SQRT) { /* scales' inverse: NA below 0 */
        if (out[0] < 0) d0 = NAN;
        if (out[1] < 0) d1 = NAN;
    }
    /* non-finite results fall back to the limits */
    if (!isfinite(d0)) d0 = c0 <= c1 ? lo : hi;
    if (!isfinite(d1)) d1 = c0 <= c1 ? hi : lo;
    double range[2] = { fmin(d0, d1), fmax(d0, d1) };
    if (cc_scale_breaks(s, range, br)) return -1;
    int n = 0;
    for (int i = 0; i < br->n; i++) {
        if (!isfinite(cc_trans_apply(t, br->pos[i]))) continue;
        br->pos[n] = br->pos[i];
        memmove(br->label[n], br->label[i], sizeof br->label[i]);
        n++;
    }
    br->n = n;
    n = 0;
    for (int i = 0; i < br->nminor; i++)
        if (isfinite(cc_trans_apply(t, br->minor[i]))) br->minor[n++] = br->minor[i];
    br->nminor = n;
    return 0;
}

/* One layer's stat over the panels, panel q computed by job q. */
typedef struct {
    const cc_layer *l;
    cc_stat_ctx ctx[CC_FACET_MAX_PANELS];
    cc_ldata *in[CC_FACET_MAX_PANELS];
    cc_ldata out[CC_FACET_MAX_PANELS];
    int rc[CC_FACET_MAX_PANELS];
    char err[CC_FACET_MAX_PANELS][300];
} panel_job;

static void panel_stat(void *c, int q)
{
    panel_job *j = c;
    j->rc[q] = j->l->stat->compute(j->l, j->in[q], &j->out[q], &j->ctx[q], j->err[q], sizeof j->err[q]);
}

int cc_build(const cc_plot_impl *p, cc_built *b, char *err, size_t errsz)
{
    return cc_build_pool(p, NULL, b, err, errsz);
}

int cc_build_pool(const cc_plot_impl *p, struct cc_pool *pool, cc_built *b, char *err, size_t errsz)
{
    memset(b, 0, sizeof *b);
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) {
        cc_scale_init(&b->xs[s], CC_A_X);
        cc_scale_init(&b->ys[s], CC_A_Y);
    }
    for (int k = 0; k < CC_NP_COUNT; k++) cc_scale_init(&b->np[k], CC_NP_AES[k]);
    char e[300];

    /* facet layout from the plot and layer data */
    const CcDataFrame *dfs[64];
    int ndf = 0;
    if (p->data) dfs[ndf++] = p->data;
    for (int i = 0; i < p->nlayers && ndf < 64; i++)
        if (p->layers[i].data) dfs[ndf++] = p->layers[i].data;
    if (cc_facet_layout_build(&p->facet, dfs, ndf, &b->facet, e, sizeof e)) {
        snprintf(err, errsz, "%s", e);
        goto fail;
    }
    b->nlayers = p->nlayers;
    b->npanels = b->facet.npanels > 0 ? b->facet.npanels : 1;
    b->ld = calloc((size_t)(b->nlayers > 0 ? b->nlayers : 1) * (size_t)b->npanels, sizeof *b->ld);
    b->flipped = calloc((size_t)(b->nlayers > 0 ? b->nlayers : 1), sizeof *b->flipped);
    if (!b->ld || !b->flipped) goto oom;

    /* scale slots */
    b->nxs = b->nys = 1;
    for (int q = 0; q < b->npanels; q++) {
        int grid = p->facet.type == CC_FACET_GRID;
        b->xslot[q] = p->facet.free_x ? (grid ? b->facet.col[q] : q) : 0;
        b->yslot[q] = p->facet.free_y ? (grid ? b->facet.row[q] : q) : 0;
        if (b->xslot[q] + 1 > b->nxs) b->nxs = b->xslot[q] + 1;
        if (b->yslot[q] + 1 > b->nys) b->nys = b->yslot[q] + 1;
    }

    /* 1. aesthetics, groups, panels; default titles from mappings */
    for (int i = 0; i < p->nlayers; i++) {
        const cc_layer *l = &p->layers[i];
        cc_ldata full;
        memset(&full, 0, sizeof full);
        int from_params = 0;
        if (l->geom->params_data && l->geom->params_data(&full, l, e, sizeof e) == 0 && full.n > 0)
            from_params = 1;
        else if (cc_layer_compute_aesthetics(p, l, &full, e, sizeof e)) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
            goto fail;
        }
        const CcDataFrame *df = l->data ? l->data : p->data;
        int *panel = calloc((size_t)(full.n > 0 ? full.n : 1), sizeof *panel);
        int has = 0;
        if (!panel) {
            cc_ldata_free(&full);
            goto oom;
        }
        if (!from_params && p->facet.type != CC_FACET_NULL) {
            has = cc_facet_assign(&p->facet, &b->facet, df, panel, e, sizeof e);
            if (has < 0) {
                free(panel);
                cc_ldata_free(&full);
                snprintf(err, errsz, "layer %d: %s", i + 1, e);
                goto fail;
            }
        }
        int rc = split_panels(b, i, &full, panel, has, err, errsz);
        free(panel);
        cc_ldata_free(&full);
        if (rc) goto fail;
        CcAes m = cc_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
        for (int a = 0; a < CC_A_COUNT; a++) {
            if (b->title[a] || !cc_aes_get(&m, (cc_aes_id)a)) continue;
            cc_stage st;
            if (cc_stage_parse(cc_aes_get(&m, (cc_aes_id)a), &st, e, sizeof e) == 0 &&
                st.kind != CC_STAGE_AFTER_SCALE) { /* make_labels() */
                cc_aes_label(cc_aes_get(&m, (cc_aes_id)a), (cc_aes_id)a, l->data ? l->data : p->data,
                             b->stage_title[a], sizeof b->stage_title[a]);
                b->title[a] = b->stage_title[a];
            }
        }
    }

    /* scale transforms: continuous position columns in transformed space
     * from here on (ggplot2's transform_df) */
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) {
        b->xs[s].trans = p->pos[0].trans, b->ys[s].trans = p->pos[1].trans;
        b->xs[s].opts = &p->pos[0], b->ys[s].opts = &p->pos[1];
    }
    if (p->pos[0].trans || p->pos[1].trans)
        for (int i = 0; i < p->nlayers * b->npanels; i++) {
            cc_ldata *d = &b->ld[i];
            for (int a = 0; a < CC_A_COUNT; a++) {
                cc_trans t = cc_aes_is_x((cc_aes_id)a) ? (cc_trans)p->pos[0].trans
                             : cc_aes_is_y((cc_aes_id)a) ? (cc_trans)p->pos[1].trans : CC_TRANS_IDENTITY;
                cc_vec *v = &d->aes[a];
                if (t == CC_TRANS_IDENTITY || v->kind != CC_VEC_NUM || v->mapped_discrete) continue;
                for (int r = 0; r < d->n; r++) v->num[r] = cc_trans_apply(t, v->num[r]);
            }
        }

    censor_positions(p, b, 0);

    /* 2. discrete positions (per slot) */
    cc_scale_kind xk = position_kind(b, CC_A_X, cc_aes_is_x), yk = position_kind(b, CC_A_Y, cc_aes_is_y);
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) b->xs[s].kind = xk, b->ys[s].kind = yk;
    if (map_discrete_positions(b, b->xs, b->xslot, cc_aes_is_x, err, errsz)) goto fail;
    if (map_discrete_positions(b, b->ys, b->yslot, cc_aes_is_y, err, errsz)) goto fail;

    /* 3. stats per panel, with the slot's x / y dimensions (binning, kde2d) */
    train_positions(b, b->xs, b->nxs, b->xslot, cc_aes_is_x, cc_aes_is_y);
    train_positions(b, b->ys, b->nys, b->yslot, cc_aes_is_y, cc_aes_is_x);
    /* orientation: horizontal layers continue in the geom's frame */
    for (int i = 0; i < p->nlayers; i++) {
        int f = detect_flipped(b, i, &p->layers[i], e, sizeof e);
        if (f < 0) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, p->layers[i].geom->name, e);
            goto fail;
        }
        b->flipped[i] = f;
        if (f)
            for (int q = 0; q < b->npanels; q++) cc_ldata_flip(cc_built_ld(b, i, q));
    }
    for (int i = 0; i < p->nlayers; i++) {
        const cc_layer *l = &p->layers[i];
        /* finite z range of the whole layer (StatContour$setup_params) */
        double zr[2] = { INFINITY, -INFINITY };
        for (int q = 0; q < b->npanels; q++) {
            const cc_ldata *d = cc_built_ld(b, i, q);
            const double *z = cc_ldata_num(d, CC_A_Z);
            for (int r = 0; z && r < d->n; r++)
                if (isfinite(z[r])) zr[0] = fmin(zr[0], z[r]), zr[1] = fmax(zr[1], z[r]);
        }
        /* the panels' stats: on the render's threads when there is enough
         * data, each into its own result, taken in panel order */
        panel_job *pjp = calloc(1, sizeof *pjp); /* (146 KB: not on the stack) */
        if (!pjp) goto oom;
        panel_job *const pj = pjp;
        pj->l = l;
        size_t rows = 0;
        for (int q = 0; q < b->npanels; q++) {
            cc_ldata *d = cc_built_ld(b, i, q);
            rows += (size_t)d->n;
            const cc_scale *xs = &b->xs[b->xslot[q]], *ys = &b->ys[b->yslot[q]];
            cc_stat_ctx *ctx = &pj->ctx[q];
            ctx->x_range[0] = xs->has_range ? xs->range[0] : 0;
            ctx->x_range[1] = xs->has_range ? xs->range[1] : 1;
            ctx->y_range[0] = ys->has_range ? ys->range[0] : 0;
            ctx->y_range[1] = ys->has_range ? ys->range[1] : 1;
            if (b->flipped[i]) { /* the geom's x is the plot's y */
                double t0 = ctx->x_range[0], t1 = ctx->x_range[1];
                ctx->x_range[0] = ctx->y_range[0], ctx->x_range[1] = ctx->y_range[1];
                ctx->y_range[0] = t0, ctx->y_range[1] = t1;
            }
            ctx->z_range[0] = zr[0];
            ctx->z_range[1] = zr[1];
            ctx->pool = pool;
            pj->in[q] = d;
        }
        cc_pool_run(b->npanels > 1 && rows >= 2000 ? pool : NULL, b->npanels, panel_stat, pj);
        int failed = -1;
        for (int q = 0; q < b->npanels && failed < 0; q++)
            if (pj->rc[q]) failed = q;
        if (failed >= 0) {
            snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, pj->err[failed]);
            for (int q = 0; q < b->npanels; q++)
                if (!pj->rc[q]) cc_ldata_free(&pj->out[q]);
            free(pjp);
            goto fail;
        }
        for (int q = 0; q < b->npanels; q++) {
            cc_ldata *d = cc_built_ld(b, i, q);
            cc_ldata_free(d);
            *d = pj->out[q];
        }
        free(pjp);
        /* layer-wide second step (stat_density_2d's contours) */
        if (l->stat->finish) {
            cc_ldata *panels[CC_FACET_MAX_PANELS];
            for (int q = 0; q < b->npanels; q++) panels[q] = cc_built_ld(b, i, q);
            if (l->stat->finish(l, panels, b->npanels, e, sizeof e)) {
                snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
                goto fail;
            }
        }
        for (int q = 0; q < b->npanels; q++) {
            cc_ldata *d = cc_built_ld(b, i, q);
            if (map_after_stat(p, b, i, d, e, sizeof e)) {
                snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
                goto fail;
            }
            const char *dy = l->stat->default_y;
            if (dy && !cc_ldata_has(d, CC_A_Y) && cc_ldata_extra(d, dy)) {
                double *y = cc_ldata_set_num(d, CC_A_Y);
                if (!y) goto oom;
                const double *src = cc_ldata_extra(d, dy);
                cc_trans tr = stat_trans(p, b, i, CC_A_Y);
                for (int r = 0; r < d->n; r++) y[r] = cc_trans_apply(tr, src[r]);
                cc_aes_id ta = b->flipped[i] ? CC_A_X : CC_A_Y;
                if (!b->title[ta]) b->title[ta] = dy;
            }
            const char *df = l->stat->default_fill;
            if (df && !cc_ldata_has(d, CC_A_FILL) && !l->params.fill && cc_ldata_extra(d, df)) {
                double *f = cc_ldata_set_num(d, CC_A_FILL);
                if (!f) goto oom;
                memcpy(f, cc_ldata_extra(d, df), (size_t)d->n * sizeof(double));
                if (!b->title[CC_A_FILL]) b->title[CC_A_FILL] = df;
            }
            for (int r = 0; r < l->geom->nrequired; r++) {
                cc_aes_id a = l->geom->required[r];
                if (d->n > 0 && !cc_ldata_has(d, a)) {
                    snprintf(err, errsz, "layer %d: geom_%s() requires the %s aesthetic", i + 1,
                             l->geom->name, cc_aes_name(a));
                    goto fail;
                }
            }
            /* 4. geom setup (position adjustment below, once per layer) */
            if (l->geom->setup_data && l->geom->setup_data(d, l, e, sizeof e)) {
                snprintf(err, errsz, "layer %d (geom_%s): %s", i + 1, l->geom->name, e);
                goto fail;
            }
        }
        /* position: parameters from all panels, then each panel */
        cc_pos_params pp = l->pos;
        if (l->position->setup) {
            cc_ldata *panels[CC_FACET_MAX_PANELS];
            for (int q = 0; q < b->npanels; q++) panels[q] = cc_built_ld(b, i, q);
            l->position->setup(panels, b->npanels, &pp);
        }
        for (int q = 0; q < b->npanels; q++)
            if (l->position->compute(cc_built_ld(b, i, q), &pp, e, sizeof e)) {
                snprintf(err, errsz, "layer %d (position_%s): %s", i + 1, l->position->name, e);
                goto fail;
            }
    }

    censor_positions(p, b, 1); /* after positions, as ggplot2 maps again */

    /* 5. position scales per slot; non-position scales across all panels */
    for (int s = 0; s < CC_FACET_MAX_PANELS; s++) {
        if (b->xs[s].kind == CC_SCALE_NONE) b->xs[s].kind = CC_SCALE_CONT;
        if (b->ys[s].kind == CC_SCALE_NONE) b->ys[s].kind = CC_SCALE_CONT;
    }
    train_positions(b, b->xs, b->nxs, b->xslot, cc_aes_is_x, cc_aes_is_y);
    train_positions(b, b->ys, b->nys, b->yslot, cc_aes_is_y, cc_aes_is_x);
    int nld = b->nlayers * b->npanels;
    for (int k = 0; k < CC_NP_COUNT; k++) {
        cc_scale *s = &b->np[k];
        cc_aes_id a = CC_NP_AES[k];
        const cc_scale_opts *o = &p->np[k];
        s->opts = o;
        for (int i = 0; i < nld && s->kind == CC_SCALE_NONE; i++) {
            if (b->ld[i].aes[a].kind == CC_VEC_DISC) s->kind = CC_SCALE_DISC;
            else if (b->ld[i].aes[a].kind == CC_VEC_NUM) s->kind = CC_SCALE_CONT;
        }
        if (s->kind == CC_SCALE_NONE) continue;
        for (int i = 0; i < nld; i++) {
            const cc_vec *v = &b->ld[i].aes[a];
            if (v->kind == CC_VEC_DISC && cc_scale_train_disc(s, v)) goto oom;
            if (v->kind == CC_VEC_NUM && s->kind == CC_SCALE_CONT) cc_scale_train_num(s, v->num, v->n);
        }
        /* continuous limits replace the range (NA sides keep it) */
        if (s->kind == CC_SCALE_CONT)
            for (int q = 0; q < 2; q++)
                if (o->limits[q] == o->limits[q]) {
                    if (!s->has_range) s->range[0] = s->range[1] = o->limits[q], s->has_range = 1;
                    s->range[q] = o->limits[q];
                }
        if (o->np_kind == CC_NP_BINNED) {
            if (s->kind != CC_SCALE_CONT) {
                snprintf(err, errsz, "scale_%s_fermenter(): binned scales only support continuous data",
                         cc_aes_name(a));
                goto fail;
            }
            cc_scale_bin(s);
        }
        if (o->np_kind == CC_NP_BREWER && s->kind == CC_SCALE_CONT) {
            snprintf(err, errsz, "scale_%s_brewer(): continuous values supplied to a discrete scale "
                                 "(use scale_%s_distiller())", cc_aes_name(a), cc_aes_name(a));
            goto fail;
        }
        /* limits: exactly these levels, in this order */
        if (s->kind == CC_SCALE_DISC && o->ndlimits > 0 && cc_scale_set_levels(s, o->dlimits, o->ndlimits))
            goto oom;
        if (o->np_kind == CC_NP_MANUAL) {
            if (s->kind == CC_SCALE_CONT) {
                snprintf(err, errsz, "scale_%s_manual(): continuous values supplied to a discrete scale",
                         cc_aes_name(a));
                goto fail;
            }
            if (o->ndbreaks <= 0 && o->nvalues < s->nlevels) {
                snprintf(err, errsz, "scale_%s_manual(): insufficient values: %d needed but only %d provided",
                         cc_aes_name(a), s->nlevels, o->nvalues);
                goto fail;
            }
        }
        for (int i = 0; i < nld; i++)
            if (cc_scale_map(s, &b->ld[i], e, sizeof e)) {
                snprintf(err, errsz, "layer %d: %s", i / b->npanels + 1, e);
                goto fail;
            }
    }

    /* geom default colours from the theme (ggplot2 4.0's from_theme()) */
    for (int i = 0; i < p->nlayers; i++)
        for (int q = 0; q < b->npanels; q++) {
            cc_ldata *d = cc_built_ld(b, i, q);
            d->has_def = 1;
            d->def_colour = cc_theme_spec(&p->theme, p->layers[i].geom->def.colour);
            d->def_fill = cc_theme_spec(&p->theme, p->layers[i].geom->def.fill);
        }

    /* after_scale(): colours from the scaled values */
    for (int i = 0; i < p->nlayers; i++)
        for (int q = 0; q < b->npanels; q++)
            if (map_after_scale(p, i, cc_built_ld(b, i, q))) goto oom;

    /* 6. view ranges and breaks per slot */
    b->xb = calloc((size_t)b->nxs, sizeof *b->xb);
    b->yb = calloc((size_t)b->nys, sizeof *b->yb);
    if (!b->xb || !b->yb) goto oom;
    /* coord_cartesian() limits are in data units: transform them too */
    double xlim[2], ylim[2];
    for (int k = 0; k < 2; k++) {
        xlim[k] = cc_trans_apply((cc_trans)p->pos[0].trans, p->xlim[k]);
        ylim[k] = cc_trans_apply((cc_trans)p->pos[1].trans, p->ylim[k]);
    }
    if (xlim[0] > xlim[1]) { double t = xlim[0]; xlim[0] = xlim[1]; xlim[1] = t; }
    if (ylim[0] > ylim[1]) { double t = ylim[0]; ylim[0] = ylim[1]; ylim[1] = t; }
    for (int s = 0; s < b->nxs; s++) {
        if (p->polar && !p->radial) {
            cc_scale_view_range_polar(&b->xs[s], p->polar == 1 ? 0.5 : 0, b->xr[s]);
            if (cc_scale_breaks(&b->xs[s], b->xr[s], &b->xb[s])) {
                snprintf(err, errsz, "scale_x: breaks and labels have different lengths");
                goto fail;
            }
            continue;
        }
        if (p->ctrans[0] && b->xs[s].kind != CC_SCALE_DISC) {
            if (coord_trans_view(&b->xs[s], xlim, p->expand, (cc_trans)p->ctrans[0], b->xr[s], &b->xb[s])) {
                snprintf(err, errsz, "scale_x: breaks and labels have different lengths");
                goto fail;
            }
            continue;
        }
        cc_scale_view_range(&b->xs[s], xlim, p->expand, b->xr[s]);
        if (cc_scale_breaks(&b->xs[s], b->xr[s], &b->xb[s])) {
            snprintf(err, errsz, "scale_x: breaks and labels have different lengths");
            goto fail;
        }
    }
    for (int s = 0; s < b->nys; s++) {
        if (p->polar && !p->radial) {
            cc_scale_view_range_polar(&b->ys[s], p->polar == 2 ? 0.5 : 0, b->yr[s]);
            if (cc_scale_breaks(&b->ys[s], b->yr[s], &b->yb[s])) {
                snprintf(err, errsz, "scale_y: breaks and labels have different lengths");
                goto fail;
            }
            continue;
        }
        if (p->ctrans[1] && b->ys[s].kind != CC_SCALE_DISC) {
            if (coord_trans_view(&b->ys[s], ylim, p->expand, (cc_trans)p->ctrans[1], b->yr[s], &b->yb[s])) {
                snprintf(err, errsz, "scale_y: breaks and labels have different lengths");
                goto fail;
            }
            continue;
        }
        cc_scale_view_range(&b->ys[s], ylim, p->expand, b->yr[s]);
        if (cc_scale_breaks(&b->ys[s], b->yr[s], &b->yb[s])) {
            snprintf(err, errsz, "scale_y: breaks and labels have different lengths");
            goto fail;
        }
    }
    return 0;
oom:
    snprintf(err, errsz, "out of memory building the plot");
fail:
    cc_built_free(b);
    return -1;
}
