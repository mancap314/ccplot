/*
 * Layer data: the per-layer table that flows through the build pipeline
 * (ggplot2's layer data frame), with one evaluated vector per aesthetic.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_LDATA_H
#define CC_GRAMMAR_LDATA_H

#include "grammar/aes.h"
#include "grammar/vec.h"
#include "raster/color.h"

struct cc_plot_impl;
struct cc_layer;

#define CC_LDATA_MAX_EXTRA 12

typedef struct {
    int n;
    cc_vec aes[CC_A_COUNT]; /* kind CC_VEC_NONE when absent */
    int *group;             /* n group ids (0-based) */
    int ngroups;
    int no_group;           /* no discrete variable: one implicit group */
    /* computed variables from stats (count, density, ...) */
    struct {
        char name[24];
        double *v;
    } extra[CC_LDATA_MAX_EXTRA];
    int nextra;
    /* stat_boxplot's outliers: a list of values per row (NULL if absent) */
    double **outl;
    int *noutl;
    /* resolved visual values after non-position scales (NULL = not mapped) */
    cc_rgba *colour_v, *fill_v;
    double *size_v, *alpha_v, *linewidth_v, *shape_v;
    const char **linetype_v; /* static strings */
    /* the geom's default colour and fill, resolved with the theme's ink,
     * paper and accent (has_def = 0: parse the geom's spec as a colour) */
    int has_def;
    cc_rgba def_colour, def_fill;
} cc_ldata;

void cc_ldata_free(cc_ldata *d);

static inline int cc_ldata_has(const cc_ldata *d, cc_aes_id id) { return d->aes[id].kind != CC_VEC_NONE; }

/* Numeric column of an aesthetic (NULL unless numeric). */
static inline double *cc_ldata_num(const cc_ldata *d, cc_aes_id id)
{
    return d->aes[id].kind == CC_VEC_NUM ? d->aes[id].num : NULL;
}

/* Sets aesthetic `id` to a new numeric vector of length d->n (values NaN)
 * and returns it, replacing any previous value. NULL on failure. */
double *cc_ldata_set_num(cc_ldata *d, cc_aes_id id);

/* Computed variable by name (NULL if absent); add returns a new zeroed
 * column (or the existing one). */
double *cc_ldata_extra(const cc_ldata *d, const char *name);
double *cc_ldata_add_extra(cc_ldata *d, const char *name);

/* Adds an empty outlier list to every row (no-op if present). 0 on success. */
int cc_ldata_add_outliers(cc_ldata *d);

/* Rows idx[0..m-1] of `src` into a new table (all columns). 0 on success. */
int cc_ldata_subset(cc_ldata *dst, const cc_ldata *src, const int *idx, int m);

/* Appends the rows of `src` to `dst` (same columns). 0 on success. */
int cc_ldata_append(cc_ldata *dst, const cc_ldata *src);

/* Swaps the x-like and y-like position columns (ggplot2's flip_data()). */
void cc_ldata_flip(cc_ldata *d);

/*
 * ggplot2's compute_aesthetics + add_group for one layer. Evaluates the
 * layer's mapping (merged with the plot's) against its data, then assigns
 * groups: an explicit `group` mapping, or else the interaction of all
 * discrete aesthetics except label. With none of those there is a single
 * implicit group (no_group = 1). Returns 0, or -1 with `err` set.
 */
int cc_layer_compute_aesthetics(const struct cc_plot_impl *plot, const struct cc_layer *layer,
                                cc_ldata *out, char *err, size_t errsz);

/* (Re)computes groups for `d` as described above. */
int cc_ldata_add_group(cc_ldata *d);

#endif /* CC_GRAMMAR_LDATA_H */
