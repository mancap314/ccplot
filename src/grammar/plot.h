/*
 * Plot internals: layers, labels, coordinates.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GRAMMAR_PLOT_H
#define CY_GRAMMAR_PLOT_H

#include "coord/view3d.h"
#include "cyplot.h"
#include "grammar/aes.h"
#include "runtime/chain.h"
#include "facet/facet.h"
#include "theme/theme.h"
#include "scale/scale.h"

struct cy_geom;
struct cy_stat;
struct cy_position;

/* Position parameters (position_dodge(width, preserve, ...) & co).
 * Numbers are NaN when not given. */
typedef struct {
    double width, height, padding, vjust, x, y, seed;
    int preserve_single; /* preserve = "single" */
    int reverse;
    int fill; /* position_fill: stacks normalised to 1 */
    int n; /* set by the position's setup: elements per position (single) */
} cy_pos_params;

/* One layer: geom + stat + position, its mapping, data and parameters. */
typedef struct cy_layer {
    const struct cy_geom *geom;
    const struct cy_stat *stat;
    const struct cy_position *position;
    cy_pos_params pos;      /* parameters parsed from params.position */
    CyAes mapping;          /* owned copy */
    CyDataFrame *data;      /* retained, or NULL to use the plot's data */
    CyLayerArgs params;     /* copy; string fields are owned duplicates */
} cy_layer;

typedef struct cy_plot_impl {
    CyDataFrame *data;      /* retained, or NULL */
    int threads;            /* threads(): 0 one per processor (runtime/thread.h) */
    CyAes mapping;          /* owned copy */
    cy_layer *layers;
    int nlayers, cap;
    /* labels: NULL = default (from the mapping) */
    char *title, *subtitle, *caption, *tag;
    char *aes_label[CY_A_COUNT];
    /* coord_cartesian */
    double xlim[2], ylim[2]; /* CY_NA = data range */
    int expand;
    int flip;                /* coord_flip(): x on the vertical axis */
    double ratio;            /* coord_fixed(): aspect ratio; 0 = free */
    int ctrans[2];           /* coord_trans(): cy_trans of x and y */
    int polar;               /* coord_polar/radial(): 0 no, 1 theta = x, 2 theta = y */
    double polar_start, polar_dir;
    int radial;              /* coord_radial() */
    int c3d;                 /* coord_3d() */
    cy_view3d_params view3d;
    double rarc[2];          /* theta range in radians (reversed for reverse theta) */
    double rinner[2];        /* radius range, fraction of the panel (0.4 outer) */
    int r_inside;            /* the r axis is drawn inside the panel */
    int rev_theta;
    /* facets */
    cy_facet_spec facet;
    /* position scales: scale_x_continuous() & co */
    cy_scale_opts pos[3];   /* x, y, z (z: a position under coord_3d) */
    cy_scale_opts np[7];    /* non-position scales, in CY_NP_AES order */
    char *scale_name[3];    /* x, y, z; NULL = default title */
    /* axis guides (set_ = 0: default) */
    CyGuideAxis guide_x, guide_y;
    /* legend guides per non-position aesthetic (type_ NULL: default);
     * title owned */
    CyGuide guide_np[7];
    /* theme (complete theme plus theme() overrides) */
    cy_theme theme;
} cy_plot_impl;

extern cy_type CY_PLOT_TYPE;

#endif /* CY_GRAMMAR_PLOT_H */
