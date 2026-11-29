/*
 * Data frame internals.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_DATA_FRAME_H
#define CC_DATA_FRAME_H

#include "ccplot.h"
#include "runtime/chain.h"

typedef struct cc_column {
    char *name;
    CcColType type;
    double *num;    /* CC_COL_NUM, CC_COL_DATE (days), CC_COL_DATETIME (s) */
    char **str;     /* CC_COL_STR */
    int *codes;     /* CC_COL_FACTOR */
    char **levels;  /* CC_COL_FACTOR */
    int nlevels;
} cc_column;

typedef struct cc_df_impl {
    int nrow, ncol, cap;
    cc_column *cols;
    char **rownames; /* NULL or nrow strings */
} cc_df_impl;

extern cc_type CC_DATAFRAME_TYPE;

/* Creates an empty data frame and makes it the current one. */
CcDataFrame *cc_df_alloc(void);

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
int cc_df_add_num(CcDataFrame *df, const char *name, const double *v, int n);
int cc_df_add_str(CcDataFrame *df, const char *name, const char *const *v, int n);
/* Date (days) or date-time (seconds, UTC) columns from numbers. */
int cc_df_add_time(CcDataFrame *df, const char *name, const double *v, int n, CcColType type);
int cc_df_add_factor(CcDataFrame *df, const char *name, const char *const *v, int n,
                     const char *const *levels, int nlevels);
int cc_df_add_codes(CcDataFrame *df, const char *name, const int *codes, int n,
                    const char *const *levels, int nlevels);
int cc_df_set_rownames(CcDataFrame *df, const char *const *names, int n);

/*
 * Groups rows by the interaction of columns cols[0..ncols-1], as ggplot2
 * does to build its `group` variable (plyr::id(drop = TRUE)). Group ids are
 * 0..ngroups-1. Only combinations that occur get an id, numbered
 * lexicographically by each column's value order: factor level order,
 * strings by R-like collation, numbers ascending, NA last. Writes nrow ids to
 * `group` and returns ngroups (1 when ncols == 0), or -1 on error.
 */
int cc_df_group_ids(const CcDataFrame *df, const int *cols, int ncols, int *group);

/* String ordering approximating R's default (ICU-like) collation: compares
 * case-insensitively, then lowercase before uppercase, then bytewise. */
int cc_collate(const char *a, const char *b);


#endif /* CC_DATA_FRAME_H */
