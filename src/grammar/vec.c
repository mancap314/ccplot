/* SPDX-License-Identifier: MIT */
#include "grammar/vec.h"
#include "grammar/expr.h"
#include "data/datetime.h"
#include "data/frame.h"
#include "scale/format.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupstr(const char *s)
{
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

void cy_vec_free(cy_vec *v)
{
    free(v->num);
    free(v->code);
    if (v->levels)
        for (int k = 0; k < v->nlevels; k++) free(v->levels[k]);
    free(v->levels);
    memset(v, 0, sizeof *v);
}

int cy_vec_new_num(cy_vec *v, int n)
{
    memset(v, 0, sizeof *v);
    v->kind = CY_VEC_NUM;
    v->n = n;
    v->num = malloc((size_t)(n > 0 ? n : 1) * sizeof(double));
    if (!v->num) return -1;
    for (int i = 0; i < n; i++) v->num[i] = NAN;
    return 0;
}

static int copy_levels(cy_vec *dst, const cy_vec *src)
{
    dst->nlevels = src->nlevels;
    dst->is_factor = src->is_factor;
    dst->levels = calloc((size_t)(src->nlevels > 0 ? src->nlevels : 1), sizeof(char *));
    if (!dst->levels) return -1;
    for (int k = 0; k < src->nlevels; k++)
        if (!(dst->levels[k] = dupstr(src->levels[k]))) return -1;
    return 0;
}

int cy_vec_subset(cy_vec *dst, const cy_vec *src, const int *idx, int m)
{
    memset(dst, 0, sizeof *dst);
    dst->kind = src->kind;
    dst->n = m;
    dst->mapped_discrete = src->mapped_discrete;
    dst->time_kind = src->time_kind;
    if (src->kind == CY_VEC_NUM) {
        dst->num = malloc((size_t)(m > 0 ? m : 1) * sizeof(double));
        if (!dst->num) goto oom;
        for (int i = 0; i < m; i++) dst->num[i] = src->num[idx ? idx[i] : i];
    } else if (src->kind == CY_VEC_DISC) {
        dst->code = malloc((size_t)(m > 0 ? m : 1) * sizeof(int));
        if (!dst->code || copy_levels(dst, src)) goto oom;
        for (int i = 0; i < m; i++) dst->code[i] = src->code[idx ? idx[i] : i];
    }
    return 0;
oom:
    cy_vec_free(dst);
    return -1;
}

int cy_vec_copy(cy_vec *dst, const cy_vec *src) { return cy_vec_subset(dst, src, NULL, src->n); }

const char *cy_vec_label(const cy_vec *v, int i)
{
    if (v->kind != CY_VEC_DISC || i < 0 || i >= v->n || v->code[i] < 0) return NULL;
    return v->levels[v->code[i]];
}

/* ------------------------------------------------------------------------ */
/* Evaluation                                                                */
/* ------------------------------------------------------------------------ */

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* Discrete vector from a numeric column: levels are the sorted unique
 * values, labelled like as.character(). */
int cy_vec_factor_num(const double *v, int n, int time_kind, cy_vec *out)
{
    double *u = malloc((size_t)(n > 0 ? n : 1) * sizeof *u);
    if (!u) return -1;
    int m = 0;
    for (int i = 0; i < n; i++)
        if (!cy_is_na(v[i])) u[m++] = v[i];
    qsort(u, (size_t)m, sizeof *u, cmp_double);
    int w = 0;
    for (int i = 0; i < m; i++)
        if (w == 0 || u[w - 1] != u[i]) u[w++] = u[i];
    out->kind = CY_VEC_DISC;
    out->n = n;
    out->is_factor = 1; /* numeric order, not string order */
    out->nlevels = w;
    out->levels = calloc((size_t)(w > 0 ? w : 1), sizeof(char *));
    out->code = malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    if (!out->levels || !out->code) goto oom;
    for (int k = 0; k < w; k++) {
        char buf[64];
        if (time_kind) cy_format_time(u[k], time_kind == 2, time_kind == 2 ? "%Y-%m-%d %H:%M:%S" : "%Y-%m-%d", buf, sizeof buf);
        else cy_format_number(u[k], buf);
        if (!(out->levels[k] = dupstr(buf))) goto oom;
    }
    for (int i = 0; i < n; i++) {
        out->code[i] = -1;
        if (cy_is_na(v[i])) continue;
        /* binary search in the sorted unique values */
        int lo = 0, hi = w - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (u[mid] < v[i]) lo = mid + 1;
            else if (u[mid] > v[i]) hi = mid - 1;
            else { out->code[i] = mid; break; }
        }
    }
    free(u);
    return 0;
oom:
    free(u);
    cy_vec_free(out);
    return -1;
}

static int cmp_collate_p(const void *a, const void *b)
{
    return cy_collate(*(const char *const *)a, *(const char *const *)b);
}

/* Discrete vector from strings: sorted unique levels (R-like collation). */
int cy_vec_from_strings(const char *const *v, int n, cy_vec *out)
{
    const char **u = malloc((size_t)(n > 0 ? n : 1) * sizeof *u);
    if (!u) return -1;
    int m = 0;
    for (int i = 0; i < n; i++)
        if (v[i]) u[m++] = v[i];
    qsort(u, (size_t)m, sizeof *u, cmp_collate_p);
    int w = 0;
    for (int i = 0; i < m; i++)
        if (w == 0 || strcmp(u[w - 1], u[i]) != 0) u[w++] = u[i];
    out->kind = CY_VEC_DISC;
    out->n = n;
    out->nlevels = w;
    out->levels = calloc((size_t)(w > 0 ? w : 1), sizeof(char *));
    out->code = malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    if (!out->levels || !out->code) goto oom;
    for (int k = 0; k < w; k++)
        if (!(out->levels[k] = dupstr(u[k]))) goto oom;
    for (int i = 0; i < n; i++) {
        out->code[i] = -1;
        if (!v[i]) continue;
        int lo = 0, hi = w - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2, c = cy_collate(u[mid], v[i]);
            if (c == 0) c = strcmp(u[mid], v[i]);
            if (c < 0) lo = mid + 1;
            else if (c > 0) hi = mid - 1;
            else { out->code[i] = mid; break; }
        }
    }
    free(u);
    return 0;
oom:
    free(u);
    cy_vec_free(out);
    return -1;
}

/* Trims spaces: copies s[0..len) without surrounding blanks. */
static void trimmed(const char *s, size_t len, char *dst, size_t dstsz)
{
    while (len > 0 && (*s == ' ' || *s == '\t')) s++, len--;
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len >= dstsz) len = dstsz - 1;
    memcpy(dst, s, len);
    dst[len] = '\0';
}

/* Column j as a vector (factor(): as_factor). 0, or -1 when out of memory. */
static int column_vec(const CyDataFrame *df, int j, int as_factor, cy_vec *out)
{
    int n = cy_df_nrow(df), rc = 0;
    switch (cy_df_type(df, j)) {
    case CY_COL_NUM:
    case CY_COL_DATE:
    case CY_COL_DATETIME: {
        int tk = cy_df_type(df, j) == CY_COL_DATE ? 1 : cy_df_type(df, j) == CY_COL_DATETIME ? 2 : 0;
        if (as_factor) {
            rc = cy_vec_factor_num(cy_df_num(df, j), n, tk, out);
        } else {
            rc = cy_vec_new_num(out, n);
            if (!rc) memcpy(out->num, cy_df_num(df, j), (size_t)n * sizeof(double));
            out->time_kind = tk;
        }
        break;
    }
    case CY_COL_STR:
        rc = cy_vec_from_strings(cy_df_str(df, j), n, out);
        break;
    case CY_COL_FACTOR: {
        int nl = cy_df_nlevels(df, j);
        out->kind = CY_VEC_DISC;
        out->n = n;
        out->is_factor = 1;
        out->nlevels = nl;
        out->levels = calloc((size_t)(nl > 0 ? nl : 1), sizeof(char *));
        out->code = malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
        if (!out->levels || !out->code) {
            rc = -1;
            break;
        }
        for (int k = 0; k < nl && !rc; k++)
            if (!(out->levels[k] = dupstr(cy_df_level(df, j, k)))) rc = -1;
        if (!rc) memcpy(out->code, cy_df_codes(df, j), (size_t)n * sizeof(int));
        break;
    }
    }
    if (rc) cy_vec_free(out);
    return rc;
}

/* Expression variables are the data frame's columns. */
static int df_lookup(void *ctx, const char *name, cy_vec *out)
{
    const CyDataFrame *df = ctx;
    int j = cy_df_find(df, name);
    if (j < 0) return 1;
    return column_vec(df, j, 0, out);
}

int cy_eval_aes(const CyDataFrame *df, const char *expr, cy_vec *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    char e[256];
    trimmed(expr, strlen(expr), e, sizeof e);
    if (!df) {
        snprintf(err, errsz, "\"%s\": the layer has no data", e);
        return -1;
    }
    int j = cy_df_find(df, e);
    if (j < 0) {
        /* anything but a column name (as written, even if not syntactic in
         * R): an expression */
        cy_expr *x;
        if (cy_expr_parse(expr, &x, err, errsz)) return -1;
        int rc = cy_expr_eval(x, cy_df_nrow(df), df_lookup, (void *)df, out, err, errsz);
        cy_expr_free(x);
        return rc;
    }
    if (column_vec(df, j, 0, out)) {
        snprintf(err, errsz, "out of memory evaluating \"%s\"", e);
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Group ids                                                                 */
/* ------------------------------------------------------------------------ */

typedef struct {
    const double *v;
    int i;
} num_ref;

static int cmp_num_ref(const void *a, const void *b)
{
    double x = ((const num_ref *)a)->v[((const num_ref *)a)->i];
    double y = ((const num_ref *)b)->v[((const num_ref *)b)->i];
    return x < y ? -1 : x > y ? 1 : 0;
}

static int ranks_of(const cy_vec *c, int n, int *rank)
{
    if (c->kind == CY_VEC_DISC) {
        for (int i = 0; i < n; i++) rank[i] = c->code[i] >= 0 ? c->code[i] : c->nlevels;
        return 0;
    }
    num_ref *r = malloc((size_t)(n > 0 ? n : 1) * sizeof *r);
    if (!r) return -1;
    int m = 0;
    for (int i = 0; i < n; i++)
        if (!cy_is_na(c->num[i])) r[m].v = c->num, r[m].i = i, m++;
    qsort(r, (size_t)m, sizeof *r, cmp_num_ref);
    int k = -1;
    for (int j = 0; j < m; j++) {
        if (j == 0 || c->num[r[j].i] != c->num[r[j - 1].i]) k++;
        rank[r[j].i] = k;
    }
    for (int i = 0; i < n; i++)
        if (cy_is_na(c->num[i])) rank[i] = k + 1;
    free(r);
    return 0;
}

static int cmp_rows(int *const *ranks, int nc, int a, int b)
{
    for (int k = 0; k < nc; k++)
        if (ranks[k][a] != ranks[k][b]) return ranks[k][a] < ranks[k][b] ? -1 : 1;
    return 0;
}

static void msort(int *idx, int *tmp, int n, int *const *ranks, int nc)
{
    if (n < 2) return;
    int h = n / 2;
    msort(idx, tmp, h, ranks, nc);
    msort(idx + h, tmp, n - h, ranks, nc);
    int i = 0, j = h, k = 0;
    while (i < h && j < n) tmp[k++] = cmp_rows(ranks, nc, idx[j], idx[i]) < 0 ? idx[j++] : idx[i++];
    while (i < h) tmp[k++] = idx[i++];
    while (j < n) tmp[k++] = idx[j++];
    memcpy(idx, tmp, (size_t)n * sizeof *idx);
}

int cy_vec_group_ids(const cy_vec *const *cols, int ncols, int n, int *group)
{
    if (ncols <= 0) {
        for (int i = 0; i < n; i++) group[i] = 0;
        return 1;
    }
    if (n == 0) return 0;
    int ng = -1;
    int **ranks = calloc((size_t)ncols, sizeof *ranks);
    int *idx = malloc((size_t)n * sizeof *idx), *tmp = malloc((size_t)n * sizeof *tmp);
    if (!ranks || !idx || !tmp) goto done;
    for (int k = 0; k < ncols; k++) {
        ranks[k] = malloc((size_t)n * sizeof(int));
        if (!ranks[k] || ranks_of(cols[k], n, ranks[k])) goto done;
    }
    for (int i = 0; i < n; i++) idx[i] = i;
    msort(idx, tmp, n, ranks, ncols);
    int g = 0;
    for (int j = 0; j < n; j++) {
        if (j > 0 && cmp_rows(ranks, ncols, idx[j - 1], idx[j]) != 0) g++;
        group[idx[j]] = g;
    }
    ng = g + 1;
done:
    if (ranks)
        for (int k = 0; k < ncols; k++) free(ranks[k]);
    free(ranks);
    free(idx);
    free(tmp);
    return ng;
}
