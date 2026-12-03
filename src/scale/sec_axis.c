/*
 * Secondary axes (ggplot2's sec_axis() / dup_axis(), AxisSecondary).
 * SPDX-License-Identifier: MIT
 */
#include "scale/scale.h"
#include "grammar/expr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The points the transformation is sampled at (ggplot2's detail). */
#define SEC_DETAIL 1000

static char *dup_str(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

void cy_sec_axis_free(cy_sec_axis *a)
{
    if (a->expr) cy_expr_free(a->expr);
    free(a->name);
    free(a->breaks);
    for (int i = 0; i < a->nlabels; i++) free(a->labels[i]);
    free(a->labels);
    free((char *)a->label_fn.prefix), free((char *)a->label_fn.suffix);
    free((char *)a->label_fn.big_mark), free((char *)a->label_fn.decimal_mark);
    memset(a, 0, sizeof *a);
}

int cy_sec_axis_set(cy_sec_axis *out, const CySecAxis *in, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    if (!in->set_) return 0;
    if (in->breaks.n > 0 && in->labels.n > 0 && in->breaks.n != in->labels.n) {
        snprintf(err, errsz, "breaks and labels have different lengths (%d and %d)", in->breaks.n, in->labels.n);
        return -1;
    }
    out->kind = in->derive_ ? 2 : 1;
    if (in->transform) {
        /* R's one-sided formula: "~ . * 2" (the "~" may be left out) */
        const char *t = in->transform;
        while (*t == ' ' || *t == '\t') t++;
        if (*t == '~') t++;
        char e[200];
        if (cy_expr_parse(t, &out->expr, e, sizeof e)) {
            snprintf(err, errsz, "transform \"%s\": %s", in->transform, e);
            cy_sec_axis_free(out);
            return -1;
        }
    }
    out->nbreaks = in->breaks.n < 0 ? -1 : 0;
    out->nlabels = in->labels.n < 0 ? -1 : 0;
    if ((in->name && !(out->name = dup_str(in->name)))) goto oom;
    if (in->breaks.n > 0 && in->breaks.v) {
        if (!(out->breaks = malloc((size_t)in->breaks.n * sizeof *out->breaks))) goto oom;
        memcpy(out->breaks, in->breaks.v, (size_t)in->breaks.n * sizeof *out->breaks);
        out->nbreaks = in->breaks.n;
    }
    if (in->labels.n > 0 && in->labels.v) {
        if (!(out->labels = calloc((size_t)in->labels.n, sizeof *out->labels))) goto oom;
        out->nlabels = in->labels.n;
        for (int i = 0; i < in->labels.n; i++)
            if (!(out->labels[i] = dup_str(in->labels.v[i] ? in->labels.v[i] : "NA"))) goto oom;
    }
    out->label_fn = in->label_fn;
    out->label_fn.prefix = out->label_fn.suffix = out->label_fn.big_mark = out->label_fn.decimal_mark = NULL;
    if (in->label_fn.kind_) {
        const CyLabelFn *f = &in->label_fn;
        if ((f->prefix && !(out->label_fn.prefix = dup_str(f->prefix))) ||
            (f->suffix && !(out->label_fn.suffix = dup_str(f->suffix))) ||
            (f->big_mark && !(out->label_fn.big_mark = dup_str(f->big_mark))) ||
            (f->decimal_mark && !(out->label_fn.decimal_mark = dup_str(f->decimal_mark))))
            goto oom;
    }
    return 0;
oom:
    cy_sec_axis_free(out);
    snprintf(err, errsz, "out of memory");
    return -1;
}

/* Expression lookup: `.` (and `.x`) are the primary values. */
typedef struct {
    const double *v;
    int n;
} sec_ctx;

static int sec_lookup(void *ctx, const char *name, cy_vec *out)
{
    const sec_ctx *c = ctx;
    if (strcmp(name, ".") != 0 && strcmp(name, ".x") != 0) return 1;
    if (cy_vec_new_num(out, c->n)) return -1;
    memcpy(out->num, c->v, (size_t)c->n * sizeof *c->v);
    return 0;
}

typedef struct {
    double f, o;
} sec_pair;

static int cmp_pair(const void *a, const void *b)
{
    const sec_pair *p = a, *q = b;
    return (p->f > q->f) - (p->f < q->f);
}

/* stats::approx(x = f, y = o, xout = v): linear, NA outside (rule = 1);
 * tied x values take the mean of their y. `p` is sorted by f. */
static double approx_at(const sec_pair *p, int n, double v)
{
    if (n < 1 || v < p[0].f || v > p[n - 1].f) return NAN;
    int lo = 0, hi = n - 1;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (p[mid].f <= v) lo = mid;
        else hi = mid;
    }
    if (p[lo].f == v || p[hi].f == p[lo].f) {
        /* ties: the mean of the y values at this x */
        double s = 0;
        int k = 0;
        for (int i = lo; i >= 0 && p[i].f == p[lo].f; i--) s += p[i].o, k++;
        for (int i = lo + 1; i < n && p[i].f == p[lo].f; i++) s += p[i].o, k++;
        return s / k;
    }
    if (p[hi].f == v) return p[hi].o;
    return p[lo].o + (p[hi].o - p[lo].o) * (v - p[lo].f) / (p[hi].f - p[lo].f);
}

int cy_sec_axis_breaks(const cy_scale *s, const double range[2], cy_breaks *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    const cy_scale_opts *po = s->opts;
    const cy_sec_axis *a = po ? &po->sec : NULL;
    if (!a || !a->kind || a->nbreaks < 0) return 0;
    int derive = a->kind == 2;
    double *old = malloc(SEC_DETAIL * sizeof *old);
    sec_pair *pr = malloc(SEC_DETAIL * sizeof *pr);
    cy_vec full;
    memset(&full, 0, sizeof full);
    int rc = -1;
    if (!old || !pr) {
        snprintf(err, errsz, "out of memory");
        goto done;
    }
    /* the primary range, sampled, in data units, and its image */
    for (int i = 0; i < SEC_DETAIL; i++)
        old[i] = cy_trans_inverse(s->trans, range[0] + (range[1] - range[0]) * i / (SEC_DETAIL - 1));
    if (a->expr) {
        sec_ctx ctx = { old, SEC_DETAIL };
        char e[200];
        if (cy_expr_eval(a->expr, SEC_DETAIL, sec_lookup, &ctx, &full, e, sizeof e)) {
            snprintf(err, errsz, "transform: %s", e);
            goto done;
        }
        if (full.kind != CY_VEC_NUM || full.n != SEC_DETAIL) {
            snprintf(err, errsz, "transform: the result is not one number per value");
            goto done;
        }
    } else if (cy_vec_new_num(&full, SEC_DETAIL)) {
        snprintf(err, errsz, "out of memory");
        goto done;
    } else {
        memcpy(full.num, old, SEC_DETAIL * sizeof *old);
    }
    int n = 0;
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < SEC_DETAIL; i++) {
        double f = full.num[i];
        if (!isfinite(f) || !isfinite(old[i])) continue;
        pr[n].f = f, pr[n].o = old[i], n++;
        lo = fmin(lo, f), hi = fmax(hi, f);
    }
    if (n < 2) {
        rc = 0;
        goto done;
    }
    /* monotonic over the range? (ggplot2 refuses otherwise) */
    int up = 0, down = 0;
    double prev = NAN;
    for (int i = 0; i < SEC_DETAIL; i++) {
        double f = full.num[i];
        if (!isfinite(f)) continue;
        if (prev == prev) up |= f > prev, down |= f < prev;
        prev = f;
    }
    if (up && down) {
        snprintf(err, errsz, "transformation for secondary axes must be monotonic");
        goto done;
    }
    qsort(pr, (size_t)n, sizeof *pr, cmp_pair);
    /* the breaks of a scale with the primary's transform over the
     * secondary range */
    cy_scale_opts to;
    memset(&to, 0, sizeof to);
    to.limits[0] = to.limits[1] = NAN;
    to.nbreaks = a->nbreaks, to.breaks = a->breaks;
    to.nlabels = a->nlabels, to.labels = a->labels;
    to.label_fn = a->label_fn;
    if (derive) { /* dup_axis(): the primary's breaks and labels unless given */
        if (a->nbreaks == 0) to.nbreaks = po->nbreaks, to.breaks = po->breaks;
        if (a->nlabels == 0 && !a->label_fn.kind_)
            to.nlabels = po->nlabels, to.labels = po->labels, to.label_fn = po->label_fn;
    }
    cy_scale t;
    memset(&t, 0, sizeof t);
    t.kind = CY_SCALE_CONT;
    t.aes = s->aes;
    t.trans = s->trans;
    t.opts = &to;
    double r2[2] = { cy_trans_apply(s->trans, lo), cy_trans_apply(s->trans, hi) };
    if (r2[0] > r2[1]) {
        double x = r2[0];
        r2[0] = r2[1], r2[1] = x;
    }
    cy_breaks b2;
    if (cy_scale_breaks(&t, r2, &b2)) {
        snprintf(err, errsz, "breaks and labels have different lengths");
        goto done;
    }
    for (int j = 0; j < b2.n; j++) {
        double v = cy_trans_inverse(s->trans, b2.pos[j]);
        double ov = approx_at(pr, n, v);
        if (!isfinite(ov)) continue;
        double pt = cy_trans_apply(s->trans, ov);
        double npc = round((pt - range[0]) / (range[1] - range[0]) * 1000) / 1000;
        if (!isfinite(npc)) continue;
        out->pos[out->n] = range[0] + npc * (range[1] - range[0]);
        memcpy(out->label[out->n], b2.label[j], CY_LABEL_MAX);
        out->n++;
    }
    rc = 0;
done:
    cy_vec_free(&full);
    free(old);
    free(pr);
    return rc;
}
