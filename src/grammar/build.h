/*
 * Plot building: ggplot2's ggplot_build(), from layer specs to drawable data.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_BUILD_H
#define CC_GRAMMAR_BUILD_H

#include "facet/facet.h"
#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "scale/scale.h"

/* Non-position aesthetics that get scales. */
#define CC_NP_COUNT 7
extern const cc_aes_id CC_NP_AES[CC_NP_COUNT]; /* colour, fill, size, alpha, shape, linetype, linewidth */

typedef struct {
    int nlayers, npanels;
    cc_ldata *ld;                 /* drawable data, [layer * npanels + panel] */
    cc_facet_layout facet;
    /* position scales live in slots: one shared slot (fixed scales), one per
     * panel (free, facet_wrap) or one per column / row (free, facet_grid) */
    int nxs, nys;
    int xslot[CC_FACET_MAX_PANELS], yslot[CC_FACET_MAX_PANELS];
    cc_scale xs[CC_FACET_MAX_PANELS], ys[CC_FACET_MAX_PANELS];
    double xr[CC_FACET_MAX_PANELS][2], yr[CC_FACET_MAX_PANELS][2]; /* view ranges per slot */
    cc_breaks *xb, *yb;           /* breaks per slot */
    cc_scale np[CC_NP_COUNT];     /* non-position scales (kind NONE if unused) */
    const char *title[CC_A_COUNT];/* default titles (borrowed strings) */
    int *flipped;                 /* per layer: data in the geom's frame (horizontal) */
    char stage_title[CC_A_COUNT][128]; /* default titles (make_labels()) */
} cc_built;

static inline cc_ldata *cc_built_ld(const cc_built *b, int layer, int panel)
{
    return &b->ld[layer * b->npanels + panel];
}

/* True if any panel of `layer` has aesthetic `a`. */
int cc_built_layer_has(const cc_built *b, int layer, cc_aes_id a);

/*
 * Builds `p`:
 *   1. evaluate aesthetics, add groups, split into facet panels
 *   2. train discrete position scales (per slot), map positions to 1..n
 *   3. compute stats per panel (with the slot's x range), map stat variables
 *   4. geom setup, position adjustment
 *   5. train position scales per slot; train and map non-position scales
 *   6. view ranges (with coord limits and expansion) and breaks per slot
 * Returns 0, or -1 with `err` set.
 */
int cc_build(const cc_plot_impl *p, cc_built *b, char *err, size_t errsz);
/* As cc_build(), running parallel work on `pool` (NULL: none). */
struct cc_pool;
int cc_build_pool(const cc_plot_impl *p, struct cc_pool *pool, cc_built *b, char *err, size_t errsz);
void cc_built_free(cc_built *b);

#endif /* CC_GRAMMAR_BUILD_H */
