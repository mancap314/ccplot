/*
 * Data frame internals.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DATA_FRAME_H
#define CY_DATA_FRAME_H

#include "cyplot.h"
#include "runtime/chain.h"

typedef struct cy_column {
    char *name;
    CyColType type;
    double *num;    /* CY_COL_NUM, CY_COL_DATE (days), CY_COL_DATETIME (s) */
    char **str;     /* CY_COL_STR */
    int *codes;     /* CY_COL_FACTOR */
    char **levels;  /* CY_COL_FACTOR */
    int nlevels;
} cy_column;

typedef struct cy_df_impl {
    int nrow, ncol, cap;
    cy_column *cols;
    char **rownames; /* NULL or nrow strings */
} cy_df_impl;

extern cy_type CY_DATAFRAME_TYPE;

/* Creates an empty data frame and makes it the current one. */
CyDataFrame *cy_df_alloc(void);

/*
 * Adds a column, or replaces an existing one of the same name. All columns
 * must have the same length: the first column sets nrow. On error the data
 * frame is marked failed and -1 is returned.
 *   num:    NaN marks NA
 *   str:    NULL marks NA; strings are copied
 *   factor: values are strings. Levels are given, or else the sorted unique
 *           values (R-like collation). Values not in the levels become NA.
 *   codes:  a factor from 0-based codes (-1 = NA) and levels
 */
int cy_df_add_num(CyDataFrame *df, const char *name, const double *v, int n);
int cy_df_add_str(CyDataFrame *df, const char *name, const char *const *v, int n);
/* Date (days) or date-time (seconds, UTC) columns from numbers. */
int cy_df_add_time(CyDataFrame *df, const char *name, const double *v, int n, CyColType type);
int cy_df_add_factor(CyDataFrame *df, const char *name, const char *const *v, int n,
                     const char *const *levels, int nlevels);
int cy_df_add_codes(CyDataFrame *df, const char *name, const int *codes, int n,
                    const char *const *levels, int nlevels);
int cy_df_set_rownames(CyDataFrame *df, const char *const *names, int n);

/*
 * Groups rows by the interaction of columns cols[0..ncols-1], as ggplot2
 * does to build its `group` variable (plyr::id(drop = TRUE)). Group ids are
 * 0..ngroups-1. Only combinations that occur get an id, numbered
 * lexicographically by each column's value order: factor level order,
 * strings by R-like collation, numbers ascending, NA last. Writes nrow ids to
 * `group` and returns ngroups (1 when ncols == 0), or -1 on error.
 */
int cy_df_group_ids(const CyDataFrame *df, const int *cols, int ncols, int *group);

/* String ordering approximating R's default (ICU-like) collation: compares
 * case-insensitively, then lowercase before uppercase, then bytewise. */
int cy_collate(const char *a, const char *b);


#endif /* CY_DATA_FRAME_H */
