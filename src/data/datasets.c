/* SPDX-License-Identifier: MIT */
#include "data/datasets.h"
#include "data/frame.h"

#include <string.h>

CyDataFrame *cy_dataset(const char *name)
{
    for (int k = 0; k < cy_ds_count; k++) {
        const cy_ds_def *d = &cy_ds_defs[k];
        if (!name || strcmp(d->name, name) != 0) continue;
        CyDataFrame *df = cy_df_alloc();
        for (int j = 0; j < d->ncol && !cy_obj_failed(&df->obj); j++) {
            const cy_ds_col *c = &d->cols[j];
            switch (c->kind) {
            case CY_DS_NUM:
                cy_df_add_num(df, c->name, c->num, d->nrow);
                break;
            case CY_DS_STR:
                cy_df_add_str(df, c->name, c->str, d->nrow);
                break;
            case CY_DS_DATE:
                cy_df_add_time(df, c->name, c->num, d->nrow, CY_COL_DATE);
                break;
            case CY_DS_FACTOR:
                cy_df_add_factor(df, c->name, c->str, d->nrow, c->levels, c->nlevels);
                break;
            }
        }
        if (d->rownames) cy_df_set_rownames(df, d->rownames, d->nrow);
        return df;
    }
    CyDataFrame *df = cy_df_alloc();
    cy_obj_fail(&df->obj, "cy_dataset(): unknown dataset \"%s\" (available: mtcars, iris, mpg, economics)",
                name ? name : "(null)");
    return df;
}
