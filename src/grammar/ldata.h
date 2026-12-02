/*
 * Layer data: the per-layer table that flows through the build pipeline
 * (ggplot2's layer data frame), with one evaluated vector per aesthetic.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GRAMMAR_LDATA_H
#define CY_GRAMMAR_LDATA_H

#include "grammar/aes.h"
#include "grammar/vec.h"
#include "raster/color.h"

struct cy_plot_impl;
struct cy_layer;

#define CY_LDATA_MAX_EXTRA 12

typedef struct {
    int n;
    cy_vec aes[CY_A_COUNT]; /* kind CY_VEC_NONE when absent */
    int *group;             /* n group ids (0-based) */
    int ngroups;
    int no_group;           /* no discrete variable: one implicit group */
    /* computed variables from stats (count, density, ...) */
    struct {
        char name[24];
        double *v;
    } extra[CY_LDATA_MAX_EXTRA];
    int nextra;
    /* stat_boxplot's outliers: a list of values per row (NULL if absent) */
    double **outl;
    int *noutl;
    /* resolved visual values after non-position scales (NULL = not mapped) */
    cy_rgba *colour_v, *fill_v;
    double *size_v, *alpha_v, *linewidth_v, *shape_v;
    const char **linetype_v; /* static strings */
    /* the geom's default colour and fill, resolved with the theme's ink,
     * paper and accent (has_def = 0: parse the geom's spec as a colour) */
    int has_def;
    cy_rgba def_colour, def_fill;
} cy_ldata;

void cy_ldata_free(cy_ldata *d);

static inline int cy_ldata_has(const cy_ldata *d, cy_aes_id id) { return d->aes[id].kind != CY_VEC_NONE; }

/* Numeric column of an aesthetic (NULL unless numeric). */
static inline double *cy_ldata_num(const cy_ldata *d, cy_aes_id id)
{
    return d->aes[id].kind == CY_VEC_NUM ? d->aes[id].num : NULL;
}

/* Sets aesthetic `id` to a new numeric vector of length d->n (values NaN)
 * and returns it, replacing any previous value. NULL on failure. */
double *cy_ldata_set_num(cy_ldata *d, cy_aes_id id);

/* Computed variable by name (NULL if absent); add returns a new zeroed
 * column (or the existing one). */
double *cy_ldata_extra(const cy_ldata *d, const char *name);
double *cy_ldata_add_extra(cy_ldata *d, const char *name);

/* Adds an empty outlier list to every row (no-op if present). 0 on success. */
int cy_ldata_add_outliers(cy_ldata *d);

/* Rows idx[0..m-1] of `src` into a new table (all columns). 0 on success. */
int cy_ldata_subset(cy_ldata *dst, const cy_ldata *src, const int *idx, int m);

/* Appends the rows of `src` to `dst` (same columns). 0 on success. */
int cy_ldata_append(cy_ldata *dst, const cy_ldata *src);

/* Swaps the x-like and y-like position columns (ggplot2's flip_data()). */
void cy_ldata_flip(cy_ldata *d);

/*
 * ggplot2's compute_aesthetics + add_group for one layer. Evaluates the
 * layer's mapping (merged with the plot's) against its data, then assigns
 * groups: an explicit `group` mapping, or else the interaction of all
 * discrete aesthetics except label. With none of those there is a single
 * implicit group (no_group = 1). Returns 0, or -1 with `err` set.
 */
int cy_layer_compute_aesthetics(const struct cy_plot_impl *plot, const struct cy_layer *layer,
                                cy_ldata *out, char *err, size_t errsz);

/* (Re)computes groups for `d` as described above. */
int cy_ldata_add_group(cy_ldata *d);

#endif /* CY_GRAMMAR_LDATA_H */
