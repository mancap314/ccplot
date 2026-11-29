/*
 * Statistical transformations (ggplot2's Stat objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_STAT_STAT_H
#define CC_STAT_STAT_H

#include "grammar/ldata.h"
#include "grammar/plot.h"

/* Information from the scales at compute time. */
typedef struct {
    double x_range[2];  /* x scale dimension (all layers), for stat_bin */
    /* panel-level helpers set by a stat's compute (stat_align) */
    const double *loc;
    int nloc;
    double adjust;
    double width; /* stat_boxplot: box width from setup_params */
} cc_stat_ctx;

typedef struct cc_stat {
    const char *name;
    /* Computes `out` from `in` (all groups). 0, or -1 with `err` set. */
    int (*compute)(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                   char *err, size_t errsz);
    /* Computed variable mapped to y by default (ggplot's after_stat()). */
    const char *default_y;
} cc_stat;

extern const cc_stat CC_STAT_IDENTITY;
extern const cc_stat CC_STAT_COUNT;
extern const cc_stat CC_STAT_BIN;
extern const cc_stat CC_STAT_ALIGN;
extern const cc_stat CC_STAT_BOXPLOT;

/* R's quantile(x, p, type = 7) of sorted x[0..n-1] (n >= 1). */
double cc_quantile7(const double *x, int n, double p);

/* Looks a stat up by name ("identity", "count", "bin", "align", "boxplot"). */
const cc_stat *cc_stat_find(const char *name);

/*
 * Runs `fn` on each group of `in` and concatenates the results into `out`,
 * as ggplot2's Stat$compute_panel does. Aesthetics that `fn` did not
 * produce are kept when they are constant within the group, else dropped.
 */
typedef int (*cc_stat_group_fn)(const cc_layer *l, const cc_ldata *g, cc_ldata *res,
                                const cc_stat_ctx *ctx, char *err, size_t errsz);
int cc_stat_by_group(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                     cc_stat_group_fn fn, char *err, size_t errsz);

/* ggplot2's bin breaks: from a number of bins, or from a bin width. They
 * return the number of breaks written to `breaks` (at most maxb). */
int cc_bin_breaks_bins(const double range[2], int bins, double center, double boundary,
                       double *breaks, int maxb);
int cc_bin_breaks_width(const double range[2], double width, double center, double boundary,
                        double *breaks, int maxb);

#endif /* CC_STAT_STAT_H */
