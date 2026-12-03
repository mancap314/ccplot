/* SPDX-License-Identifier: MIT */
#include "scale/scale.h"
#include "scale/labels.h"
#include "scale/date_breaks.h"
#include "data/datetime.h"
#include "data/frame.h"
#include "scale/breaks.h"
#include "scale/palettes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cy_scale_init(cy_scale *s, cy_aes_id aes)
{
    memset(s, 0, sizeof *s);
    s->aes = aes;
    s->all_char = 1;
}

void cy_scale_free(cy_scale *s)
{
    for (int k = 0; k < s->nlevels; k++) free(s->levels[k]);
    free(s->levels);
    free(s->title);
    cy_aes_id a = s->aes;
    memset(s, 0, sizeof *s);
    s->aes = a;
}

void cy_scale_train_num(cy_scale *s, const double *v, int n)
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

int cy_scale_level_index(const cy_scale *s, const char *label)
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
    return cy_collate(*(char *const *)a, *(char *const *)b);
}

int cy_scale_train_disc(cy_scale *s, const cy_vec *v)
{
    if (v->kind != CY_VEC_DISC) return 0;
    /* levels that occur, in the vector's level order (drop = TRUE) */
    char *used = calloc((size_t)(v->nlevels > 0 ? v->nlevels : 1), 1);
    if (!used) return -1;
    for (int i = 0; i < v->n; i++)
        if (v->code[i] >= 0) used[v->code[i]] = 1;
    for (int k = 0; k < v->nlevels; k++) {
        if (!used[k] || cy_scale_level_index(s, v->levels[k]) >= 0) continue;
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

void cy_scale_opts_free(cy_scale_opts *o)
{
    free(o->breaks);
    for (int i = 0; i < o->ndbreaks; i++) free(o->dbreaks[i]);
    free(o->dbreaks);
    for (int i = 0; i < o->nlabels; i++) free(o->labels[i]);
    free(o->labels);
    for (int i = 0; i < o->ndlimits; i++) free(o->dlimits[i]);
    free(o->dlimits);
    for (int i = 0; i < o->nvalues; i++) free(o->values[i]);
    free(o->values);
    free(o->na_value);
    free(o->name);
    free(o->gvalues);
    free(o->palette);
    free(o->date_breaks), free(o->date_minor_breaks), free(o->date_labels);
    free((char *)o->label_fn.prefix), free((char *)o->label_fn.suffix);
    free((char *)o->label_fn.big_mark), free((char *)o->label_fn.decimal_mark);
    cy_sec_axis_free(&o->sec);
    memset(o, 0, sizeof *o);
    o->limits[0] = o->limits[1] = NAN;
}

/* scales::expand_range4(): each side with its own mult and add. */
static void expand_range4(double lo, double hi, const double mult[2], const double add[2], double out[2])
{
    double a[2], z[2];
    expand_range(lo, hi, mult[0], add[0], a);
    expand_range(lo, hi, mult[1], add[1], z);
    out[0] = a[0];
    out[1] = z[1];
}

void cy_scale_view_range_polar(const cy_scale *s, double disc_add, double out[2])
{
    /* default_expansion(scale, c(0, disc_add), c(0, 0)): the scale's own
     * expansion wins; continuous values widen a discrete range unexpanded */
    const cy_scale_opts *o = s->opts && s->opts->has_expand ? s->opts : NULL;
    double lo = 0, hi = 1;
    if (s->kind == CY_SCALE_DISC && s->nlevels > 0) lo = 1, hi = s->nlevels;
    else if (s->has_range) lo = s->range[0], hi = s->range[1];
    if (o) expand_range4(lo, hi, o->mult, o->add, out);
    else expand_range(lo, hi, 0, s->kind == CY_SCALE_DISC ? disc_add : 0, out);
    if (s->kind == CY_SCALE_DISC && s->nlevels > 0 && s->has_range) {
        if (s->range[0] < out[0]) out[0] = s->range[0];
        if (s->range[1] > out[1]) out[1] = s->range[1];
    }
}

void cy_scale_view_range(const cy_scale *s, const double coord_lim[2], int expand, double out[2])
{
    int has_coord = coord_lim && coord_lim[0] == coord_lim[0] && coord_lim[1] == coord_lim[1];
    const cy_scale_opts *o = s->opts && s->opts->has_expand ? s->opts : NULL;
    if (s->kind == CY_SCALE_DISC && s->nlevels > 0) {
        double lim[2] = { 1, (double)s->nlevels };
        if (has_coord) lim[0] = coord_lim[0], lim[1] = coord_lim[1];
        double d[2];
        /* expansion(add = 0.6); a single level is a zero-width range, which
         * expand_range() widens by 1 instead */
        if (o && expand) expand_range4(lim[0], lim[1], o->mult, o->add, d);
        else expand_range(lim[0], lim[1], 0, expand ? 0.6 : 0, d);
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
    if (expand && o) {
        expand_range4(lo, hi, o->mult, o->add, out);
    } else if (expand) {
        expand_range(lo, hi, 0.05, 0, out);
    } else if (fabs(hi - lo) < 1e-10 * fmax(1.0, fabs(lo))) {
        expand_range(lo, hi, 0, 0, out); /* zero width still widened */
    } else {
        out[0] = lo;
        out[1] = hi;
    }
}

int cy_trans_parse(const char *name)
{
    if (!name || !strcmp(name, "identity")) return CY_TRANS_IDENTITY;
    if (!strcmp(name, "log10")) return CY_TRANS_LOG10;
    if (!strcmp(name, "sqrt")) return CY_TRANS_SQRT;
    if (!strcmp(name, "reverse")) return CY_TRANS_REVERSE;
    return -1;
}

double cy_trans_apply(cy_trans t, double v)
{
    switch (t) {
    case CY_TRANS_LOG10: return log10(v); /* -Inf at 0, NaN below */
    case CY_TRANS_SQRT: return sqrt(v);
    case CY_TRANS_REVERSE: return -v;
    default: return v;
    }
}

double cy_trans_inverse(cy_trans t, double v)
{
    switch (t) {
    case CY_TRANS_LOG10: return pow(10.0, v);
    case CY_TRANS_SQRT: return v * v;
    case CY_TRANS_REVERSE: return -v;
    default: return v;
    }
}

static int cmp_dbl_asc(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* scales::breaks_log(n = 5, base = 10) on the data-space range [lo, hi],
 * with log_sub_breaks() and its extended_breaks() fallback. */
static int log_breaks(double lo, double hi, double *out, int max)
{
    const int n = 5;
    const double base = 10;
    if (!isfinite(lo) || !isfinite(hi) || !(lo > 0)) return 0;
    double r0 = log10(lo), r1 = log10(hi);
    double mn = floor(r0), mx = ceil(r1);
    if (mx == mn) {
        out[0] = pow(base, mn);
        return 1;
    }
    double lo_v = pow(base, r0), hi_v = pow(base, r1);
    for (double by = floor((mx - mn) / n) + 1; by >= 1; by--) {
        int m = 0, rel = 0;
        for (double e = mn; e <= mx + 1e-9 && m < max; e += by) {
            double b = pow(base, e);
            out[m++] = b;
            rel += lo_v <= b && b <= hi_v;
        }
        if (rel >= n - 2) return m;
    }
    /* log_sub_breaks(): add the 1..9 multiples that best fill the decades */
    double steps[10] = { 1 };
    int nsteps = 1, cand[8], ncand = 0;
    for (int c = 2; c < 10; c++) cand[ncand++] = c;
    double br[512];
    int nb = 0, rel = 0;
    while (ncand > 0) {
        int best = 0;
        double best_delta = -1;
        for (int c = 0; c < ncand; c++) { /* delta(): smallest log gap with the candidate */
            double v[12];
            int k = 0;
            v[k++] = cand[c];
            for (int s = 0; s < nsteps; s++) v[k++] = steps[s];
            v[k++] = base;
            qsort(v, (size_t)k, sizeof *v, cmp_dbl_asc);
            double d = INFINITY;
            for (int i = 1; i < k; i++) d = fmin(d, log10(v[i]) - log10(v[i - 1]));
            if (d > best_delta) best_delta = d, best = c;
        }
        steps[nsteps++] = cand[best];
        for (int c = best; c < ncand - 1; c++) cand[c] = cand[c + 1];
        ncand--;
        nb = 0, rel = 0;
        for (int s = 0; s < nsteps; s++) /* outer(base^seq(min, max), steps) */
            for (double e = mn; e <= mx + 1e-9 && nb < 512; e++) {
                double b = pow(base, e) * steps[s];
                br[nb++] = b;
                rel += lo_v <= b && b <= hi_v;
            }
        if (rel >= n - 2) break;
    }
    if (rel >= n - 2) {
        qsort(br, (size_t)nb, sizeof *br, cmp_dbl_asc);
        int first = -1, last = -1;
        for (int i = 0; i < nb; i++) {
            if (first < 0 && lo_v <= br[i]) first = i;
            if (br[i] <= hi_v) last = i;
        }
        int a = first - 1 > 0 ? first - 1 : 0, z = last + 1 < nb - 1 ? last + 1 : nb - 1;
        int m = 0;
        for (int i = a; i <= z && m < max; i++) out[m++] = br[i];
        return m;
    }
    return cy_extended_breaks(lo_v, hi_v, n, out, max);
}

/* Breaks of a date / date-time position scale (ScaleContinuousDate):
 * given breaks, date_breaks widths or the default round calendar steps,
 * censored to the range; labels from date_labels, given labels or the
 * defaults; minor breaks from date_minor_breaks or between the majors. */
static int date_scale_breaks(const cy_scale *s, const double range[2], cy_breaks *b)
{
    const cy_scale_opts *o = s->opts;
    int dt = s->time_kind == 2;
    double raw[CY_MAX_BREAKS];
    char lab[CY_MAX_BREAKS][CY_LABEL_MAX];
    int n, have_labels = 0;
    if (o && o->nbreaks > 0) {
        n = o->nbreaks < CY_MAX_BREAKS ? o->nbreaks : CY_MAX_BREAKS;
        memcpy(raw, o->breaks, (size_t)n * sizeof *raw);
    } else if (o && o->date_breaks) {
        n = cy_date_width_breaks(range[0], range[1], dt, o->date_breaks, raw, CY_MAX_BREAKS);
    } else {
        n = cy_date_breaks(range[0], range[1], dt, raw, lab, CY_MAX_BREAKS);
        have_labels = 1;
    }
    if (o && o->nlabels > 0 && o->nlabels != n) return -1;
    if (!have_labels) cy_date_default_format(raw, n, dt, lab);
    double eps = 1e-10 * (range[1] - range[0]);
    for (int i = 0; i < n; i++) {
        if (!(raw[i] >= range[0] - eps && raw[i] <= range[1] + eps)) continue;
        b->pos[b->n] = raw[i];
        const char *t = lab[i];
        char buf[CY_LABEL_MAX];
        if (o && o->date_labels) cy_format_time(raw[i], dt, o->date_labels, buf, sizeof buf), t = buf;
        else if (o && o->nlabels > 0) t = o->labels[i];
        else if (o && o->nlabels < 0) t = "";
        snprintf(b->label[b->n], CY_LABEL_MAX, "%.*s", CY_LABEL_MAX - 1, t);
        b->n++;
    }
    double mn[2 * CY_MAX_BREAKS];
    int nm;
    if (o && o->date_minor_breaks)
        nm = cy_date_width_breaks(range[0], range[1], dt, o->date_minor_breaks, mn, 2 * CY_MAX_BREAKS);
    else
        nm = cy_minor_breaks(raw, n, range[0], range[1], mn, 2 * CY_MAX_BREAKS);
    for (int i = 0; i < nm; i++) {
        int is_major = !(mn[i] >= range[0] - eps && mn[i] <= range[1] + eps);
        for (int j = 0; j < b->n && !is_major; j++) is_major = fabs(mn[i] - b->pos[j]) < 1e-9 * (range[1] - range[0]);
        if (!is_major && b->nminor < 2 * CY_MAX_BREAKS) b->minor[b->nminor++] = mn[i];
    }
    return 0;
}

int cy_scale_breaks(const cy_scale *s, const double range[2], cy_breaks *b)
{
    memset(b, 0, sizeof *b);
    const cy_scale_opts *o = s->opts;
    if (s->kind == CY_SCALE_DISC) {
        if (o && o->ndbreaks < 0) return 0;
        int j = 0; /* index among the breaks, for labels */
        int nbr = 0;
        /* given breaks keep their order (intersect(breaks, limits)) */
        int nent = o && o->ndbreaks > 0 ? o->ndbreaks : s->nlevels;
        for (int e = 0; e < nent; e++) {
            int k = o && o->ndbreaks > 0 ? cy_scale_level_index(s, o->dbreaks[e]) : e;
            if (k < 0) continue;
            nbr++;
            double p = k + 1;
            int lab = j++;
            if (p < range[0] - 1e-9 || p > range[1] + 1e-9 || b->n >= CY_MAX_BREAKS) continue;
            b->pos[b->n] = p;
            const char *t = s->levels[k];
            if (o && o->nlabels < 0) t = "";
            else if (o && o->nlabels > 0) t = lab < o->nlabels ? o->labels[lab] : "";
            snprintf(b->label[b->n], CY_LABEL_MAX, "%s", t);
            b->n++;
        }
        if (o && o->nlabels > 0 && o->nlabels != nbr) return -1;
        return 0;
    }
    if (o && o->nbreaks < 0) return 0;
    if (s->time_kind && s->trans == CY_TRANS_IDENTITY) return date_scale_breaks(s, range, b);
    double raw[CY_MAX_BREAKS], data[CY_MAX_BREAKS];
    int n;
    if (o && o->nbreaks > 0) { /* user breaks, data units */
        n = o->nbreaks < CY_MAX_BREAKS ? o->nbreaks : CY_MAX_BREAKS;
        for (int i = 0; i < n; i++) data[i] = o->breaks[i], raw[i] = cy_trans_apply(s->trans, data[i]);
    } else if (s->trans == CY_TRANS_IDENTITY) {
        n = cy_extended_breaks(range[0], range[1], 5, raw, CY_MAX_BREAKS);
        memcpy(data, raw, (size_t)n * sizeof *raw);
    } else {
        /* get_breaks(): the transform's breaks on the inverse of the limits
         * (squished into its domain), transformed back */
        double l0 = range[0], l1 = range[1];
        if (s->trans == CY_TRANS_LOG10) l0 = fmax(l0, -100), l1 = fmax(l1, -100);
        if (s->trans == CY_TRANS_SQRT) l0 = fmax(l0, 0), l1 = fmax(l1, 0);
        double d0 = cy_trans_inverse(s->trans, l0), d1 = cy_trans_inverse(s->trans, l1);
        double lo = fmin(d0, d1), hi = fmax(d0, d1);
        n = s->trans == CY_TRANS_LOG10 ? log_breaks(lo, hi, data, CY_MAX_BREAKS)
                                       : cy_extended_breaks(lo, hi, 5, data, CY_MAX_BREAKS);
        for (int i = 0; i < n; i++) raw[i] = cy_trans_apply(s->trans, data[i]);
    }
    /* censor breaks outside the range (tolerating rounding) */
    double eps = 1e-10 * (range[1] - range[0]);
    if (o && o->nlabels > 0 && o->nlabels != n) return -1; /* labels match the breaks */
    double kept[CY_MAX_BREAKS];
    int idx[CY_MAX_BREAKS];
    for (int i = 0; i < n; i++)
        if (isfinite(raw[i]) && raw[i] >= range[0] - eps && raw[i] <= range[1] + eps)
            idx[b->n] = i, kept[b->n] = data[i], b->pos[b->n++] = raw[i];
    if (o && o->nlabels != 0) {
        for (int i = 0; i < b->n; i++)
            snprintf(b->label[i], CY_LABEL_MAX, "%s", o->nlabels > 0 ? o->labels[idx[i]] : "");
    } else if (o && o->label_fn.kind_) {
        cy_format_labels(&o->label_fn, kept, b->n, b->label);
    } else {
        char (*txt)[CY_NUMBUF] = malloc((size_t)(b->n > 0 ? b->n : 1) * sizeof *txt);
        if (txt) { /* labels of the untransformed values */
            cy_format_numbers(kept, b->n, 7, txt);
            for (int i = 0; i < b->n; i++) snprintf(b->label[i], CY_LABEL_MAX, "%s", txt[i]);
            free(txt);
        }
    }
    /* minor breaks from the uncensored majors, minus the majors (in
     * transformed space; regular_minor_breaks(reverse) mirrors the same) */
    qsort(raw, (size_t)n, sizeof *raw, cmp_dbl_asc);
    double mn[2 * CY_MAX_BREAKS];
    int nm = cy_minor_breaks(raw, n, range[0], range[1], mn, 2 * CY_MAX_BREAKS);
    for (int i = 0; i < nm; i++) {
        int is_major = 0;
        for (int j = 0; j < b->n; j++) is_major |= fabs(mn[i] - b->pos[j]) < 1e-9 * (range[1] - range[0]);
        if (!is_major) b->minor[b->nminor++] = mn[i];
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Non-position mapping                                                      */
/* ------------------------------------------------------------------------ */

static cy_rgba na_colour(void) { return cy_rgba8(0x7F, 0x7F, 0x7F, 255); } /* grey50 */

int cy_scale_set_levels(cy_scale *s, char *const *levels, int n)
{
    char **v = calloc((size_t)(n > 0 ? n : 1), sizeof *v);
    if (!v) return -1;
    for (int k = 0; k < n; k++) {
        size_t len = strlen(levels[k]) + 1;
        if (!(v[k] = malloc(len))) {
            for (int q = 0; q < k; q++) free(v[q]);
            free(v);
            return -1;
        }
        memcpy(v[k], levels[k], len);
    }
    for (int k = 0; k < s->nlevels; k++) free(s->levels[k]);
    free(s->levels);
    s->levels = v;
    s->nlevels = n;
    s->all_char = 0;
    return 0;
}

int cy_np_parse(cy_aes_id a, const char *str, cy_np_val *out)
{
    memset(out, 0, sizeof *out);
    out->num = NAN;
    if (!str) return 0;
    switch (a) {
    case CY_A_COLOUR:
    case CY_A_FILL:
        if (!strcmp(str, "NA")) return 0; /* transparent */
        return cy_color_parse(str, &out->col) ? -1 : 0;
    case CY_A_LINETYPE: out->lt = str; return 0;
    default: {
        char *end;
        double v = strtod(str, &end);
        out->num = end != str && *end == '\0' ? v : NAN;
        return 0;
    }
    }
}

static cy_np_val np_na(const cy_scale *s)
{
    cy_np_val v;
    memset(&v, 0, sizeof v);
    v.num = NAN;
    if (s->opts && s->opts->na_value) {
        cy_np_parse(s->aes, s->opts->na_value, &v);
        return v;
    }
    if (s->aes == CY_A_COLOUR || s->aes == CY_A_FILL) v.col = na_colour();
    return v;
}

/* n colours of a brewer / viridis scale (NA past the palette). */
static int np_palette(const cy_scale *s, int n, cy_rgba *out)
{
    const cy_scale_opts *o = s->opts;
    if (o->palette) return cy_brewer_colours(o->palette, n, o->direction, np_na(s).col, out);
    if (!cy_viridis_colours(o->viridis, n, o->vbegin, o->vend, o->direction, out)) return 0;
    for (int i = 0; i < n; i++) out[i].a = (float)o->valpha;
    return n;
}

cy_np_val cy_scale_value_disc(const cy_scale *s, int idx)
{
    if (idx < 0) return np_na(s);
    cy_np_val v;
    memset(&v, 0, sizeof v);
    v.num = NAN;
    const cy_scale_opts *o = s->opts;
    if (o && o->np_kind == CY_NP_BREWER) {
        cy_rgba cols[256];
        int n = s->nlevels < 256 ? s->nlevels : 256;
        if (idx >= n || !np_palette(s, n, cols)) return np_na(s);
        v.col = cols[idx];
        if (o->palette && v.col.a <= 0) return np_na(s); /* beyond the palette */
        return v;
    }
    if (o && o->np_kind == CY_NP_MANUAL) {
        int vi = idx;
        if (o->ndbreaks > 0) { /* manual_scale(): unnamed values are named by the breaks */
            vi = -1;
            for (int q = 0; q < o->ndbreaks && q < o->nvalues; q++)
                if (!strcmp(o->dbreaks[q], s->levels[idx])) vi = q;
        }
        if (vi >= 0 && vi < o->nvalues) cy_np_parse(s->aes, o->values[vi], &v);
        else v = np_na(s);
        return v;
    }
    int k = s->nlevels;
    switch (s->aes) {
    case CY_A_COLOUR:
    case CY_A_FILL: v.col = cy_pal_hue(idx, k); break;
    case CY_A_SIZE: v.num = cy_pal_size_ordinal(idx, k, 2, 6); break; /* ordinal 2..6 */
    case CY_A_ALPHA: v.num = k > 1 ? 0.1 + 0.9 * idx / (k - 1) : 1; break;
    case CY_A_LINEWIDTH: v.num = k > 1 ? 2 + 4.0 * idx / (k - 1) : 4; break;
    case CY_A_SHAPE: v.num = cy_pal_shape(idx); break;
    case CY_A_LINETYPE: v.lt = cy_pal_linetype(idx); break;
    default: break;
    }
    return v;
}

cy_np_val cy_scale_value_cont(const cy_scale *s, double t)
{
    if (!(t == t)) return np_na(s);
    cy_np_val v;
    memset(&v, 0, sizeof v);
    v.num = NAN;
    const cy_scale_opts *o = s->opts;
    switch (s->aes) {
    case CY_A_COLOUR:
    case CY_A_FILL:
        if (o && o->np_kind == CY_NP_GRADIENT && o->nvalues > 0) {
            /* gradient_n_pal(): positions first mapped to equal steps */
            if (o->ngvalues > 1) {
                double u = NAN;
                for (int k = 0; k + 1 < o->ngvalues; k++) {
                    double a = o->gvalues[k], b = o->gvalues[k + 1];
                    if (t >= a && t <= b) {
                        u = (k + (b > a ? (t - a) / (b - a) : 0)) / (o->ngvalues - 1);
                        break;
                    }
                }
                t = u;
            }
            cy_rgba cols[64];
            int n = o->nvalues < 64 ? o->nvalues : 64;
            for (int k = 0; k < n; k++) {
                cy_np_val c;
                cy_np_parse(s->aes, o->values[k], &c);
                cols[k] = c.col;
            }
            v.col = cy_pal_ramp(cols, n, t, np_na(s).col);
        } else {
            v.col = cy_pal_gradient_default(t);
        }
        break;
    case CY_A_SIZE: v.num = cy_pal_area(t, 1, 6); break;          /* scale_size: area 1..6 */
    case CY_A_ALPHA: v.num = 0.1 + 0.9 * t; break;                /* rescale_pal(0.1, 1) */
    case CY_A_LINEWIDTH: v.num = 1 + 5 * t; break;                /* rescale_pal(1, 6) */
    default: break;
    }
    return v;
}

void cy_scale_bin(cy_scale *s)
{
    const cy_scale_opts *o = s->opts;
    double lim[2] = { s->range[0], s->range[1] };
    double raw[CY_MAX_BREAKS];
    int n = 0;
    if (o->nbreaks > 0) {
        n = o->nbreaks < CY_MAX_BREAKS ? o->nbreaks : CY_MAX_BREAKS;
        memcpy(raw, o->breaks, (size_t)n * sizeof *raw);
    } else if (o->nbreaks == 0) {
        double b[CY_MAX_BREAKS];
        int m = cy_extended_breaks(lim[0], lim[1], 5, b, CY_MAX_BREAKS);
        for (int i = 0; i < m; i++) /* oob_discard() */
            if (b[i] >= lim[0] && b[i] <= lim[1]) raw[n++] = b[i];
        int user_limits = o->limits[0] == o->limits[0] || o->limits[1] == o->limits[1];
        if (!user_limits) {
            int k = 0;
            for (int i = 0; i < n; i++)
                if (raw[i] != lim[0] && raw[i] != lim[1]) raw[k++] = raw[i];
            n = k;
            double nl[2];
            if (n >= 2) { /* whole bins beyond the outer breaks */
                nl[0] = raw[0] + (raw[0] - raw[1]);
                nl[1] = raw[n - 1] + (raw[n - 1] - raw[n - 2]);
                if (raw[n - 1] > lim[1]) nl[1] = raw[n - 1], n--;
                if (raw[0] < lim[0]) {
                    nl[0] = raw[0];
                    memmove(raw, raw + 1, (size_t)(n - 1) * sizeof *raw);
                    n--;
                }
            } else if (n == 1) {
                double bin = fmax(raw[0] - lim[0], lim[1] - raw[0]);
                nl[0] = raw[0] - bin, nl[1] = raw[0] + bin;
            } else {
                nl[0] = lim[0], nl[1] = lim[1];
                if (fabs(nl[1] - nl[0]) < 1e-10) nl[0] -= 0.05, nl[1] += 0.05;
                raw[0] = nl[0], raw[1] = nl[1], n = 2;
            }
            s->range[0] = nl[0], s->range[1] = nl[1];
        }
    }
    s->nbins = n < 64 ? n : 64;
    memcpy(s->bins, raw, (size_t)s->nbins * sizeof *raw);
}

/* Bin index of v among the edges range[0], bins..., range[1] (right-closed,
 * the lowest included); the edge list in edges/nedges. -1 outside. */
static int bin_of(const cy_scale *s, double v, double *edges, int *nedges)
{
    double e[66];
    int ne = 0;
    e[ne++] = s->range[0];
    for (int i = 0; i < s->nbins; i++) /* sort(unique(c(limits, breaks))) */
        if (s->bins[i] > e[ne - 1] && s->bins[i] < s->range[1]) e[ne++] = s->bins[i];
    if (s->range[1] > e[ne - 1]) e[ne++] = s->range[1];
    if (edges) memcpy(edges, e, (size_t)ne * sizeof *e), *nedges = ne;
    if (!(v >= e[0] && v <= e[ne - 1])) return -1;
    for (int i = 1; i < ne; i++)
        if (v <= e[i]) return i - 1;
    return ne - 2;
}

int cy_scale_nbins(const cy_scale *s)
{
    double e[66];
    int ne;
    bin_of(s, s->range[0], e, &ne);
    return ne - 1;
}

cy_np_val cy_scale_value_num(const cy_scale *s, double v)
{
    const cy_scale_opts *o = s->opts;
    double lo = s->range[0], hi = s->range[1];
    if (o && o->np_kind == CY_NP_BINNED) { /* pal_binned(pal_brewer())(nbins)[bin] */
        double e[66];
        int ne, bin = bin_of(s, v, e, &ne);
        cy_rgba cols[66];
        if (bin < 0 || !np_palette(s, ne - 1, cols)) return np_na(s);
        cy_np_val r;
        memset(&r, 0, sizeof r);
        r.num = NAN;
        r.col = cols[bin];
        return !o->palette || r.col.a > 0 ? r : np_na(s);
    }
    if (o && (v < lo || v > hi) && (o->limits[0] == o->limits[0] || o->limits[1] == o->limits[1]))
        return np_na(s); /* oob = censor */
    double t;
    if (o && o->has_mid) { /* rescale_mid() */
        double ext = 2 * fmax(fabs(lo - o->midpoint), fabs(hi - o->midpoint));
        t = ext > 0 ? (v - o->midpoint) / ext + 0.5 : 0.5;
        if (!(v == v)) t = NAN;
    } else {
        t = cy_rescale(v, lo, hi);
    }
    return cy_scale_value_cont(s, t);
}

int cy_scale_map(const cy_scale *s, cy_ldata *d, char *err, size_t errsz)
{
    const cy_vec *v = &d->aes[s->aes];
    if (v->kind == CY_VEC_NONE) return 0;
    int n = d->n;
    size_t nn = (size_t)(n > 0 ? n : 1);
    int disc = v->kind == CY_VEC_DISC;
    int identity = s->opts && s->opts->np_kind == CY_NP_IDENTITY;
    if (!identity && disc && s->kind == CY_SCALE_CONT) {
        snprintf(err, errsz, "discrete value supplied to the continuous %s scale", cy_aes_name(s->aes));
        return -1;
    }
    if (!identity && !disc && s->kind == CY_SCALE_DISC) {
        snprintf(err, errsz, "continuous value supplied to the discrete %s scale", cy_aes_name(s->aes));
        return -1;
    }
    if (!identity && !disc && (s->aes == CY_A_SHAPE || s->aes == CY_A_LINETYPE)) {
        snprintf(err, errsz, "a continuous variable cannot be mapped to %s", cy_aes_name(s->aes));
        return -1;
    }
    cy_np_val *vals = malloc(nn * sizeof *vals);
    if (!vals) goto oom;
    for (int i = 0; i < n; i++) {
        if (identity) { /* the data are the values */
            char buf[CY_NUMBUF];
            const char *str = disc ? cy_vec_label(v, i) : NULL;
            if (!disc) {
                if (s->aes == CY_A_COLOUR || s->aes == CY_A_FILL || s->aes == CY_A_LINETYPE) {
                    snprintf(err, errsz, "scale_%s_identity(): %s values must be strings", cy_aes_name(s->aes),
                             cy_aes_name(s->aes));
                    goto fail;
                }
                snprintf(buf, sizeof buf, "%.17g", v->num[i]);
                str = v->num[i] == v->num[i] ? buf : NULL;
            }
            if (!str) {
                vals[i] = np_na(s);
            } else if (cy_np_parse(s->aes, str, &vals[i])) {
                snprintf(err, errsz, "scale_%s_identity(): unknown colour \"%s\"", cy_aes_name(s->aes), str);
                goto fail;
            }
        } else if (disc) {
            vals[i] = cy_scale_value_disc(s, cy_scale_level_index(s, cy_vec_label(v, i)));
        } else {
            vals[i] = cy_scale_value_num(s, v->num[i]);
        }
    }
    switch (s->aes) {
    case CY_A_COLOUR:
    case CY_A_FILL: {
        cy_rgba *c = malloc(nn * sizeof *c);
        if (!c) goto oom;
        for (int i = 0; i < n; i++) c[i] = vals[i].col;
        if (s->aes == CY_A_COLOUR) free(d->colour_v), d->colour_v = c;
        else free(d->fill_v), d->fill_v = c;
        break;
    }
    case CY_A_SIZE:
    case CY_A_ALPHA:
    case CY_A_LINEWIDTH:
    case CY_A_SHAPE: {
        double *o = malloc(nn * sizeof *o);
        if (!o) goto oom;
        for (int i = 0; i < n; i++) o[i] = vals[i].num;
        if (s->aes == CY_A_SIZE) free(d->size_v), d->size_v = o;
        else if (s->aes == CY_A_ALPHA) free(d->alpha_v), d->alpha_v = o;
        else if (s->aes == CY_A_LINEWIDTH) free(d->linewidth_v), d->linewidth_v = o;
        else free(d->shape_v), d->shape_v = o;
        break;
    }
    case CY_A_LINETYPE: {
        const char **o = malloc(nn * sizeof *o);
        if (!o) goto oom;
        for (int i = 0; i < n; i++) o[i] = vals[i].lt;
        free(d->linetype_v);
        d->linetype_v = o;
        break;
    }
    default:
        break;
    }
    free(vals);
    return 0;
oom:
    snprintf(err, errsz, "out of memory mapping %s", cy_aes_name(s->aes));
fail:
    free(vals);
    return -1;
}
