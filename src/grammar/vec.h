/*
 * Evaluated aesthetic vectors: numeric or discrete.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_VEC_H
#define CC_GRAMMAR_VEC_H

#include <stddef.h>

#include "ccplot.h"

typedef enum { CC_VEC_NONE = 0, CC_VEC_NUM = 1, CC_VEC_DISC = 2 } cc_vec_kind;

typedef struct {
    cc_vec_kind kind;
    int n;
    double *num;          /* NUM: values, NaN = NA */
    int *code;            /* DISC: level index, -1 = NA */
    char **levels;        /* DISC: owned level strings */
    int nlevels;
    int is_factor;        /* DISC: level order is meaningful (factor) */
    int mapped_discrete;  /* NUM: discrete positions mapped to 1..k */
    int time_kind;        /* NUM: 0, 1 = dates (days), 2 = date-times (s) */
} cc_vec;

void cc_vec_free(cc_vec *v);

/* A new numeric vector of length n (values NaN). 0 on success. */
int cc_vec_new_num(cc_vec *v, int n);

/* Deep copy. 0 on success. */
int cc_vec_copy(cc_vec *dst, const cc_vec *src);

/* Copies of rows idx[0..m-1] (discrete levels are kept). 0 on success. */
int cc_vec_subset(cc_vec *dst, const cc_vec *src, const int *idx, int m);

/* Level label of row i (NULL for NA or non-discrete). */
const char *cc_vec_label(const cc_vec *v, int i);

/* Discrete vector of strings (NULL = NA): sorted unique levels with R-like
 * collation. 0, or -1 when out of memory. */
int cc_vec_from_strings(const char *const *v, int n, cc_vec *out);

/* factor() of numbers: levels are the sorted unique values, labelled like
 * as.character() (dates as YYYY-MM-DD). 0, or -1 when out of memory. */
int cc_vec_factor_num(const double *v, int n, int time_kind, cc_vec *out);

/*
 * Evaluates an aesthetic expression against a data frame: a column name or
 * factor(column). Character columns become discrete with sorted levels,
 * factors keep their levels, and factor() of a numeric column has levels in
 * numeric order labelled as R's as.character() writes them. Returns 0, or -1
 * with a message in `err`.
 */
int cc_eval_aes(const CcDataFrame *df, const char *expr, cc_vec *out, char *err, size_t errsz);

/*
 * Group ids for the interaction of `cols` (length n each), as ggplot2's
 * plyr::id(drop = TRUE): discrete vectors in level order, numeric vectors
 * ascending, NA last. Returns ngroups (1 if ncols == 0), or -1.
 */
int cc_vec_group_ids(const cc_vec *const *cols, int ncols, int n, int *group);

#endif /* CC_GRAMMAR_VEC_H */
