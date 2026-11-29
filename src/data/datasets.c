/* SPDX-License-Identifier: MIT */
#include "data/datasets.h"
#include "data/frame.h"

#include <string.h>

CcDataFrame *cc_dataset(const char *name)
{
    for (int k = 0; k < cc_ds_count; k++) {
        const cc_ds_def *d = &cc_ds_defs[k];
        if (!name || strcmp(d->name, name) != 0) continue;
        CcDataFrame *df = cc_df_alloc();
        for (int j = 0; j < d->ncol && !cc_obj_failed(&df->obj); j++) {
            const cc_ds_col *c = &d->cols[j];
            switch (c->kind) {
            case CC_DS_NUM:
                cc_df_add_num(df, c->name, c->num, d->nrow);
                break;
            case CC_DS_STR:
                cc_df_add_str(df, c->name, c->str, d->nrow);
                break;
            case CC_DS_DATE:
                cc_df_add_time(df, c->name, c->num, d->nrow, CC_COL_DATE);
                break;
            case CC_DS_FACTOR:
                cc_df_add_factor(df, c->name, c->str, d->nrow, c->levels, c->nlevels);
                break;
            }
        }
        if (d->rownames) cc_df_set_rownames(df, d->rownames, d->nrow);
        return df;
    }
    CcDataFrame *df = cc_df_alloc();
    cc_obj_fail(&df->obj, "unknown dataset \"%s\" (available: mtcars, iris, mpg, economics)",
                name ? name : "(null)");
    return df;
}
