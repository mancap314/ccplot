/* SPDX-License-Identifier: MIT */
#include "data/frame.h"

#include <stdlib.h>
#include <string.h>

/* --- per-column value ranks --------------------------------------------- */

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

typedef struct {
    const char *const *v;
    int i;
} str_ref;

static int cmp_str_ref(const void *a, const void *b)
{
    const str_ref *x = a, *y = b;
    return cc_collate(x->v[x->i], y->v[y->i]);
}

/* Fills rank[i] with the position of row i's value in the column's value
 * order (equal values get equal ranks; NA ranks last). */
static int column_ranks(const CcDataFrame *df, int col, int n, int *rank)
{
    switch (cc_df_type(df, col)) {
    case CC_COL_FACTOR: {
        const int *codes = cc_df_codes(df, col);
        int nl = cc_df_nlevels(df, col);
        for (int i = 0; i < n; i++) rank[i] = codes[i] >= 0 ? codes[i] : nl;
        return 0;
    }
    case CC_COL_NUM:
    case CC_COL_DATE:
    case CC_COL_DATETIME: {
        const double *v = cc_df_num(df, col);
        num_ref *r = malloc((size_t)(n ? n : 1) * sizeof *r);
        if (!r) return -1;
        int m = 0;
        for (int i = 0; i < n; i++)
            if (!cc_is_na(v[i])) r[m].v = v, r[m].i = i, m++;
        qsort(r, (size_t)m, sizeof *r, cmp_num_ref);
        int k = -1;
        for (int j = 0; j < m; j++) {
            if (j == 0 || v[r[j].i] != v[r[j - 1].i]) k++;
            rank[r[j].i] = k;
        }
        for (int i = 0; i < n; i++)
            if (cc_is_na(v[i])) rank[i] = k + 1;
        free(r);
        return 0;
    }
    case CC_COL_STR: {
        const char *const *v = cc_df_str(df, col);
        str_ref *r = malloc((size_t)(n ? n : 1) * sizeof *r);
        if (!r) return -1;
        int m = 0;
        for (int i = 0; i < n; i++)
            if (v[i]) r[m].v = v, r[m].i = i, m++;
        qsort(r, (size_t)m, sizeof *r, cmp_str_ref);
        int k = -1;
        for (int j = 0; j < m; j++) {
            if (j == 0 || strcmp(v[r[j].i], v[r[j - 1].i]) != 0) k++;
            rank[r[j].i] = k;
        }
        for (int i = 0; i < n; i++)
            if (!v[i]) rank[i] = k + 1;
        free(r);
        return 0;
    }
    }
    return -1;
}

/* --- stable merge sort of row indices by rank tuples -------------------- */

typedef struct {
    int **ranks;
    int ncols;
} tuple_ctx;

static int cmp_rows(const tuple_ctx *c, int a, int b)
{
    for (int k = 0; k < c->ncols; k++) {
        int x = c->ranks[k][a], y = c->ranks[k][b];
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

static void merge_sort(int *idx, int *tmp, int n, const tuple_ctx *c)
{
    if (n < 2) return;
    int h = n / 2;
    merge_sort(idx, tmp, h, c);
    merge_sort(idx + h, tmp, n - h, c);
    int i = 0, j = h, k = 0;
    while (i < h && j < n) tmp[k++] = cmp_rows(c, idx[j], idx[i]) < 0 ? idx[j++] : idx[i++];
    while (i < h) tmp[k++] = idx[i++];
    while (j < n) tmp[k++] = idx[j++];
    memcpy(idx, tmp, (size_t)n * sizeof *idx);
}

int cc_df_group_ids(const CcDataFrame *df, const int *cols, int ncols, int *group)
{
    int n = cc_df_nrow(df);
    if (ncols <= 0) {
        for (int i = 0; i < n; i++) group[i] = 0;
        return 1;
    }
    for (int k = 0; k < ncols; k++)
        if (cc_df_type(df, cols[k]) == 0) return -1;
    if (n == 0) return 0;

    int ngroups = -1;
    int **ranks = calloc((size_t)ncols, sizeof *ranks);
    int *idx = malloc((size_t)n * sizeof *idx);
    int *tmp = malloc((size_t)n * sizeof *tmp);
    if (!ranks || !idx || !tmp) goto done;
    for (int k = 0; k < ncols; k++) {
        ranks[k] = malloc((size_t)n * sizeof(int));
        if (!ranks[k] || column_ranks(df, cols[k], n, ranks[k])) goto done;
    }
    tuple_ctx ctx = { ranks, ncols };
    for (int i = 0; i < n; i++) idx[i] = i;
    merge_sort(idx, tmp, n, &ctx);
    int g = 0;
    for (int j = 0; j < n; j++) {
        if (j > 0 && cmp_rows(&ctx, idx[j - 1], idx[j]) != 0) g++;
        group[idx[j]] = g;
    }
    ngroups = g + 1;
done:
    if (ranks)
        for (int k = 0; k < ncols; k++) free(ranks[k]);
    free(ranks);
    free(idx);
    free(tmp);
    return ngroups;
}
