/* SPDX-License-Identifier: MIT */
#include "scale/scale.h"
#include "data/frame.h"
#include "scale/breaks.h"
#include "scale/palettes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cc_scale_init(cc_scale *s, cc_aes_id aes)
{
    memset(s, 0, sizeof *s);
    s->aes = aes;
    s->all_char = 1;
}

void cc_scale_free(cc_scale *s)
{
    for (int k = 0; k < s->nlevels; k++) free(s->levels[k]);
    free(s->levels);
    free(s->title);
    cc_aes_id a = s->aes;
    memset(s, 0, sizeof *s);
    s->aes = a;
}

void cc_scale_train_num(cc_scale *s, const double *v, int n)
{
    for (int i = 0; i < n; i++) {
        double x = v[i];
        if (!isfinite(x)) continue;
        if (!s->has_range) {
            s->range[0] = s->range[1] = x;
            s->has_range = 1;
        } else {
            if (x < s->range[0]) s->range[0] = x;
            if (x > s->range[1]) s->range[1] = x;
        }
    }
}

int cc_scale_level_index(const cc_scale *s, const char *label)
{
    if (!label) return -1;
    for (int k = 0; k < s->nlevels; k++)
        if (strcmp(s->levels[k], label) == 0) return k;
    return -1;
}

static char *dupstr(const char *s)
{
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

static int cmp_collate_p(const void *a, const void *b)
{
    return cc_collate(*(char *const *)a, *(char *const *)b);
}

int cc_scale_train_disc(cc_scale *s, const cc_vec *v)
{
    if (v->kind != CC_VEC_DISC) return 0;
    /* levels that occur, in the vector's level order (drop = TRUE) */
    char *used = calloc((size_t)(v->nlevels > 0 ? v->nlevels : 1), 1);
    if (!used) return -1;
    for (int i = 0; i < v->n; i++)
        if (v->code[i] >= 0) used[v->code[i]] = 1;
    for (int k = 0; k < v->nlevels; k++) {
        if (!used[k] || cc_scale_level_index(s, v->levels[k]) >= 0) continue;
        char **nl = realloc(s->levels, (size_t)(s->nlevels + 1) * sizeof *nl);
        if (!nl) {
            free(used);
            return -1;
        }
        s->levels = nl;
        if (!(s->levels[s->nlevels] = dupstr(v->levels[k]))) {
            free(used);
            return -1;
        }
        s->nlevels++;
    }
    free(used);
    /* discrete_range(): character data stays sorted; a factor fixes order */
    if (v->is_factor) s->all_char = 0;
    if (s->all_char) qsort(s->levels, (size_t)s->nlevels, sizeof *s->levels, cmp_collate_p);
    return 0;
}

/* scales::expand_range(): mult and add on both sides, zero width -> +-0.5 */
static void expand_range(double lo, double hi, double mult, double add, double out[2])
{
    if (fabs(hi - lo) < 1e-10 * fmax(1.0, fabs(lo))) {
        out[0] = lo - 0.5;
        out[1] = hi + 0.5;
        return;
    }
    double d = (hi - lo) * mult + add;
    out[0] = lo - d;
    out[1] = hi + d;
}

void cc_scale_view_range(const cc_scale *s, const double coord_lim[2], int expand, double out[2])
{
    int has_coord = coord_lim && coord_lim[0] == coord_lim[0] && coord_lim[1] == coord_lim[1];
    if (s->kind == CC_SCALE_DISC && s->nlevels > 0) {
        double lim[2] = { 1, (double)s->nlevels };
        if (has_coord) lim[0] = coord_lim[0], lim[1] = coord_lim[1];
        double d[2];
        /* expansion(add = 0.6); a single level is a zero-width range, which
         * expand_range() widens by 1 instead */
        expand_range(lim[0], lim[1], 0, expand ? 0.6 : 0, d);
        if (s->has_range && !has_coord) { /* continuous values widen it */
            if (s->range[0] < d[0]) d[0] = s->range[0];
            if (s->range[1] > d[1]) d[1] = s->range[1];
        }
        out[0] = d[0];
        out[1] = d[1];
        return;
    }
    double lo, hi;
    if (has_coord) {
        lo = coord_lim[0];
        hi = coord_lim[1];
    } else if (s->has_range) {
        lo = s->range[0];
        hi = s->range[1];
    } else {
        lo = 0; /* no data */
        hi = 1;
    }
    if (expand) {
        expand_range(lo, hi, 0.05, 0, out);
    } else if (fabs(hi - lo) < 1e-10 * fmax(1.0, fabs(lo))) {
        expand_range(lo, hi, 0, 0, out); /* zero width still widened */
    } else {
        out[0] = lo;
        out[1] = hi;
    }
}

void cc_scale_breaks(const cc_scale *s, const double range[2], cc_breaks *b)
{
    memset(b, 0, sizeof *b);
    if (s->kind == CC_SCALE_DISC) {
        for (int k = 0; k < s->nlevels && b->n < CC_MAX_BREAKS; k++) {
            double p = k + 1;
            if (p < range[0] - 1e-9 || p > range[1] + 1e-9) continue;
            b->pos[b->n] = p;
            snprintf(b->label[b->n], CC_LABEL_MAX, "%s", s->levels[k]);
            b->n++;
        }
        return;
    }
    double raw[CC_MAX_BREAKS];
    int n = cc_extended_breaks(range[0], range[1], 5, raw, CC_MAX_BREAKS);
    /* censor breaks outside the range (tolerating rounding) */
    double eps = 1e-10 * (range[1] - range[0]);
    for (int i = 0; i < n; i++)
        if (raw[i] >= range[0] - eps && raw[i] <= range[1] + eps) b->pos[b->n++] = raw[i];
    char (*txt)[CC_NUMBUF] = malloc((size_t)(b->n > 0 ? b->n : 1) * sizeof *txt);
    if (txt) {
        cc_format_numbers(b->pos, b->n, 7, txt);
        for (int i = 0; i < b->n; i++) snprintf(b->label[i], CC_LABEL_MAX, "%s", txt[i]);
        free(txt);
    }
    /* minor breaks from the uncensored majors, minus the majors */
    double mn[2 * CC_MAX_BREAKS];
    int nm = cc_minor_breaks(raw, n, range[0], range[1], mn, 2 * CC_MAX_BREAKS);
    for (int i = 0; i < nm; i++) {
        int is_major = 0;
        for (int j = 0; j < b->n; j++) is_major |= fabs(mn[i] - b->pos[j]) < 1e-9 * (range[1] - range[0]);
        if (!is_major) b->minor[b->nminor++] = mn[i];
    }
}

/* ------------------------------------------------------------------------ */
/* Non-position mapping                                                      */
/* ------------------------------------------------------------------------ */

static cc_rgba na_colour(void) { return cc_rgba8(0x7F, 0x7F, 0x7F, 255); } /* grey50 */

int cc_scale_map(const cc_scale *s, cc_ldata *d, char *err, size_t errsz)
{
    const cc_vec *v = &d->aes[s->aes];
    if (v->kind == CC_VEC_NONE) return 0;
    int n = d->n;
    size_t nn = (size_t)(n > 0 ? n : 1);
    int disc = v->kind == CC_VEC_DISC;
    if (disc && s->kind == CC_SCALE_CONT) {
        snprintf(err, errsz, "discrete value supplied to the continuous %s scale", cc_aes_name(s->aes));
        return -1;
    }
    if (!disc && s->kind == CC_SCALE_DISC) {
        snprintf(err, errsz, "continuous value supplied to the discrete %s scale", cc_aes_name(s->aes));
        return -1;
    }
    /* per-row level index (discrete) or rescaled value (continuous) */
    int *idx = NULL;
    double *t = NULL;
    if (disc) {
        idx = malloc(nn * sizeof *idx);
        if (!idx) goto oom;
        for (int i = 0; i < n; i++) idx[i] = cc_scale_level_index(s, cc_vec_label(v, i));
    } else {
        t = malloc(nn * sizeof *t);
        if (!t) goto oom;
        for (int i = 0; i < n; i++) t[i] = cc_rescale(v->num[i], s->range[0], s->range[1]);
    }
    int k = s->nlevels;
    switch (s->aes) {
    case CC_A_COLOUR:
    case CC_A_FILL: {
        cc_rgba *c = malloc(nn * sizeof *c);
        if (!c) goto oom;
        for (int i = 0; i < n; i++) {
            if (disc) c[i] = idx[i] >= 0 ? cc_pal_hue(idx[i], k) : na_colour();
            else c[i] = t[i] == t[i] ? cc_pal_gradient_default(t[i]) : na_colour();
        }
        if (s->aes == CC_A_COLOUR) free(d->colour_v), d->colour_v = c;
        else free(d->fill_v), d->fill_v = c;
        break;
    }
    case CC_A_SIZE:
    case CC_A_ALPHA:
    case CC_A_LINEWIDTH: {
        double *o = malloc(nn * sizeof *o);
        if (!o) goto oom;
        for (int i = 0; i < n; i++) {
            if (s->aes == CC_A_SIZE) /* scale_size: area 1..6; ordinal 2..6 */
                o[i] = disc ? (idx[i] >= 0 ? cc_pal_size_ordinal(idx[i], k, 2, 6) : NAN)
                            : (t[i] == t[i] ? cc_pal_area(t[i], 1, 6) : NAN);
            else if (s->aes == CC_A_ALPHA) /* rescale_pal(0.1, 1); ordinal */
                o[i] = disc ? (idx[i] >= 0 ? (k > 1 ? 0.1 + 0.9 * idx[i] / (k - 1) : 1) : NAN)
                            : (t[i] == t[i] ? 0.1 + 0.9 * t[i] : NAN);
            else /* linewidth: rescale_pal(1, 6) */
                o[i] = disc ? (idx[i] >= 0 ? (k > 1 ? 2 + 4.0 * idx[i] / (k - 1) : 4) : NAN)
                            : (t[i] == t[i] ? 1 + 5 * t[i] : NAN);
        }
        if (s->aes == CC_A_SIZE) free(d->size_v), d->size_v = o;
        else if (s->aes == CC_A_ALPHA) free(d->alpha_v), d->alpha_v = o;
        else free(d->linewidth_v), d->linewidth_v = o;
        break;
    }
    case CC_A_SHAPE: {
        if (!disc) {
            snprintf(err, errsz, "a continuous variable cannot be mapped to shape");
            goto fail;
        }
        double *o = malloc(nn * sizeof *o);
        if (!o) goto oom;
        for (int i = 0; i < n; i++) o[i] = idx[i] >= 0 ? cc_pal_shape(idx[i]) : NAN;
        free(d->shape_v);
        d->shape_v = o;
        break;
    }
    case CC_A_LINETYPE: {
        if (!disc) {
            snprintf(err, errsz, "a continuous variable cannot be mapped to linetype");
            goto fail;
        }
        const char **o = malloc(nn * sizeof *o);
        if (!o) goto oom;
        for (int i = 0; i < n; i++) o[i] = idx[i] >= 0 ? cc_pal_linetype(idx[i]) : NULL;
        free(d->linetype_v);
        d->linetype_v = o;
        break;
    }
    default:
        break;
    }
    free(idx);
    free(t);
    return 0;
oom:
    snprintf(err, errsz, "out of memory mapping %s", cc_aes_name(s->aes));
fail:
    free(idx);
    free(t);
    return -1;
}
