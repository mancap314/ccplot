/*
 * Evaluated aesthetic vectors: numeric or discrete.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GRAMMAR_VEC_H
#define CY_GRAMMAR_VEC_H

#include <stddef.h>

#include "cyplot.h"

typedef enum { CY_VEC_NONE = 0, CY_VEC_NUM = 1, CY_VEC_DISC = 2 } cy_vec_kind;

typedef struct {
    cy_vec_kind kind;
    int n;
    double *num;          /* NUM: values, NaN = NA */
    int *code;            /* DISC: level index, -1 = NA */
    char **levels;        /* DISC: owned level strings */
    int nlevels;
    int is_factor;        /* DISC: level order is meaningful (factor) */
    int mapped_discrete;  /* NUM: discrete positions mapped to 1..k */
    int time_kind;        /* NUM: 0, 1 = dates (days), 2 = date-times (s) */
} cy_vec;

void cy_vec_free(cy_vec *v);

/* A new numeric vector of length n (values NaN). 0 on success. */
int cy_vec_new_num(cy_vec *v, int n);

/* Deep copy. 0 on success. */
int cy_vec_copy(cy_vec *dst, const cy_vec *src);

/* Copies of rows idx[0..m-1] (discrete levels are kept). 0 on success. */
int cy_vec_subset(cy_vec *dst, const cy_vec *src, const int *idx, int m);

/* Level label of row i (NULL for NA or non-discrete). */
const char *cy_vec_label(const cy_vec *v, int i);

/* Discrete vector of strings (NULL = NA): sorted unique levels with R-like
 * collation. 0, or -1 when out of memory. */
int cy_vec_from_strings(const char *const *v, int n, cy_vec *out);

/* factor() of numbers: levels are the sorted unique values, labelled like
 * as.character() (dates as YYYY-MM-DD). 0, or -1 when out of memory. */
int cy_vec_factor_num(const double *v, int n, int time_kind, cy_vec *out);

/*
 * Evaluates an aesthetic expression against a data frame: a column name or
 * factor(column). Character columns become discrete with sorted levels,
 * factors keep their levels, and factor() of a numeric column has levels in
 * numeric order labelled as R's as.character() writes them. Returns 0, or -1
 * with a message in `err`.
 */
int cy_eval_aes(const CyDataFrame *df, const char *expr, cy_vec *out, char *err, size_t errsz);

/*
 * Group ids for the interaction of `cols` (length n each), as ggplot2's
 * plyr::id(drop = TRUE): discrete vectors in level order, numeric vectors
 * ascending, NA last. Returns ngroups (1 if ncols == 0), or -1.
 */
int cy_vec_group_ids(const cy_vec *const *cols, int ncols, int n, int *group);

#endif /* CY_GRAMMAR_VEC_H */
