/*
 * Built-in dataset definitions (static data in datasets_data.c).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_DATA_DATASETS_H
#define CC_DATA_DATASETS_H

#include <math.h>
#include <stddef.h>

enum { CC_DS_NUM, CC_DS_STR, CC_DS_FACTOR, CC_DS_DATE };

typedef struct {
    const char *name;
    int kind;                   /* CC_DS_* */
    const double *num;          /* CC_DS_NUM, CC_DS_DATE (days) */
    const char *const *str;     /* CC_DS_STR, CC_DS_FACTOR (values) */
    const char *const *levels;  /* CC_DS_FACTOR */
    int nlevels;
} cc_ds_col;

typedef struct {
    const char *name;
    int nrow, ncol;
    const cc_ds_col *cols;
    const char *const *rownames; /* NULL if none */
} cc_ds_def;

extern const cc_ds_def cc_ds_defs[];
extern const int cc_ds_count;

#endif /* CC_DATA_DATASETS_H */
