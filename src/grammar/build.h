/*
 * Plot building: ggplot2's ggplot_build(), from layer specs to drawable data.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_BUILD_H
#define CC_GRAMMAR_BUILD_H

#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "scale/scale.h"

/* Non-position aesthetics that get scales. */
#define CC_NP_COUNT 7
extern const cc_aes_id CC_NP_AES[CC_NP_COUNT]; /* colour, fill, size, alpha, shape, linetype, linewidth */

typedef struct {
    int nlayers;
    cc_ldata *ld;                 /* drawable data per layer */
    cc_scale x, y;                /* position scales */
    cc_scale np[CC_NP_COUNT];     /* non-position scales (kind NONE if unused) */
    double xr[2], yr[2];          /* view ranges (expanded) */
    cc_breaks xb, yb;             /* axis breaks */
    const char *title[CC_A_COUNT];/* default titles (borrowed strings) */
} cc_built;

/*
 * Builds `p`:
 *   1. evaluate aesthetics and add groups (per layer)
 *   2. train discrete position scales, map discrete positions to 1..n
 *   3. compute stats (with the x range for binning), map stat variables
 *   4. geom setup, position adjustment
 *   5. train position scales; train and map non-position scales
 *   6. view ranges (with coord limits and expansion) and breaks
 * Returns 0, or -1 with `err` set.
 */
int cc_build(const cc_plot_impl *p, cc_built *b, char *err, size_t errsz);
void cc_built_free(cc_built *b);

#endif /* CC_GRAMMAR_BUILD_H */
