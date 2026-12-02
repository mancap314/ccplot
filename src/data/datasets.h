/*
 * Built-in dataset definitions (static data in datasets_data.c).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DATA_DATASETS_H
#define CY_DATA_DATASETS_H

#include <math.h>
#include <stddef.h>

enum { CY_DS_NUM, CY_DS_STR, CY_DS_FACTOR, CY_DS_DATE };

typedef struct {
    const char *name;
    int kind;                   /* CY_DS_* */
    const double *num;          /* CY_DS_NUM, CY_DS_DATE (days) */
    const char *const *str;     /* CY_DS_STR, CY_DS_FACTOR (values) */
    const char *const *levels;  /* CY_DS_FACTOR */
    int nlevels;
} cy_ds_col;

typedef struct {
    const char *name;
    int nrow, ncol;
    const cy_ds_col *cols;
    const char *const *rownames; /* NULL if none */
} cy_ds_def;

extern const cy_ds_def cy_ds_defs[];
extern const int cy_ds_count;

#endif /* CY_DATA_DATASETS_H */
