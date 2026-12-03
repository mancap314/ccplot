/*
 * Plot building: ggplot2's ggplot_build(), from layer specs to drawable data.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GRAMMAR_BUILD_H
#define CY_GRAMMAR_BUILD_H

#include "facet/facet.h"
#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "scale/scale.h"

/* Non-position aesthetics that get scales. */
#define CY_NP_COUNT 7
extern const cy_aes_id CY_NP_AES[CY_NP_COUNT]; /* colour, fill, size, alpha, shape, linetype, linewidth */

typedef struct {
    int nlayers, npanels;
    cy_ldata *ld;                 /* drawable data, [layer * npanels + panel] */
    cy_facet_layout facet;
    /* position scales live in slots: one shared slot (fixed scales), one per
     * panel (free, facet_wrap) or one per column / row (free, facet_grid) */
    int nxs, nys;
    int xslot[CY_FACET_MAX_PANELS], yslot[CY_FACET_MAX_PANELS];
    cy_scale xs[CY_FACET_MAX_PANELS], ys[CY_FACET_MAX_PANELS];
    double xr[CY_FACET_MAX_PANELS][2], yr[CY_FACET_MAX_PANELS][2]; /* view ranges per slot */
    cy_breaks *xb, *yb;           /* breaks per slot */
    cy_breaks *xb2, *yb2;         /* secondary axes' breaks per slot (NULL: none) */
    /* the z position scale (coord_3d()): trained on the layers' numeric z,
     * one for all panels; has_z when some layer maps z */
    int has_z;
    cy_scale zs;
    double zr[2];                 /* view range, transformed units */
    cy_breaks zb;
    cy_scale np[CY_NP_COUNT];     /* non-position scales (kind NONE if unused) */
    const char *title[CY_A_COUNT];/* default titles (borrowed strings) */
    int *flipped;                 /* per layer: data in the geom's frame (horizontal) */
    char stage_title[CY_A_COUNT][128]; /* default titles (make_labels()) */
} cy_built;

static inline cy_ldata *cy_built_ld(const cy_built *b, int layer, int panel)
{
    return &b->ld[layer * b->npanels + panel];
}

/* True if any panel of `layer` has aesthetic `a`. */
int cy_built_layer_has(const cy_built *b, int layer, cy_aes_id a);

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
int cy_build(const cy_plot_impl *p, cy_built *b, char *err, size_t errsz);
/* As cy_build(), running parallel work on `pool` (NULL: none). */
struct cy_pool;
int cy_build_pool(const cy_plot_impl *p, struct cy_pool *pool, cy_built *b, char *err, size_t errsz);
void cy_built_free(cy_built *b);

#endif /* CY_GRAMMAR_BUILD_H */
