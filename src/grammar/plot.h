/*
 * Plot internals: layers, labels, coordinates.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_PLOT_H
#define CC_GRAMMAR_PLOT_H

#include "ccplot.h"
#include "grammar/aes.h"
#include "runtime/chain.h"
#include "facet/facet.h"
#include "theme/theme.h"
#include "scale/scale.h"

struct cc_geom;
struct cc_stat;
struct cc_position;

/* Position parameters (position_dodge(width, preserve, ...) & co).
 * Numbers are NaN when not given. */
typedef struct {
    double width, height, padding, vjust, x, y, seed;
    int preserve_single; /* preserve = "single" */
    int reverse;
    int fill; /* position_fill: stacks normalised to 1 */
    int n; /* set by the position's setup: elements per position (single) */
} cc_pos_params;

/* One layer: geom + stat + position, its mapping, data and parameters. */
typedef struct cc_layer {
    const struct cc_geom *geom;
    const struct cc_stat *stat;
    const struct cc_position *position;
    cc_pos_params pos;      /* parameters parsed from params.position */
    CcAes mapping;          /* owned copy */
    CcDataFrame *data;      /* retained, or NULL to use the plot's data */
    CcLayerArgs params;     /* copy; string fields are owned duplicates */
} cc_layer;

typedef struct cc_plot_impl {
    CcDataFrame *data;      /* retained, or NULL */
    int threads;            /* threads(): 0 one per processor (runtime/thread.h) */
    CcAes mapping;          /* owned copy */
    cc_layer *layers;
    int nlayers, cap;
    /* labels: NULL = default (from the mapping) */
    char *title, *subtitle, *caption;
    char *aes_label[CC_A_COUNT];
    /* coord_cartesian */
    double xlim[2], ylim[2]; /* CC_NA = data range */
    int expand;
    int flip;                /* coord_flip(): x on the vertical axis */
    double ratio;            /* coord_fixed(): aspect ratio; 0 = free */
    int ctrans[2];           /* coord_trans(): cc_trans of x and y */
    int polar;               /* coord_polar/radial(): 0 no, 1 theta = x, 2 theta = y */
    double polar_start, polar_dir;
    int radial;              /* coord_radial() */
    double rarc[2];          /* theta range in radians (reversed for reverse theta) */
    double rinner[2];        /* radius range, fraction of the panel (0.4 outer) */
    int r_inside;            /* the r axis is drawn inside the panel */
    int rev_theta;
    /* facets */
    cc_facet_spec facet;
    /* position scales: scale_x_continuous() & co */
    cc_scale_opts pos[2];   /* x, y */
    cc_scale_opts np[7];    /* non-position scales, in CC_NP_AES order */
    char *scale_name[2];    /* x, y; NULL = default title */
    /* axis guides (set_ = 0: default) */
    CcGuideAxis guide_x, guide_y;
    /* legend guides per non-position aesthetic (type_ NULL: default);
     * title owned */
    CcGuide guide_np[7];
    /* theme (complete theme plus theme() overrides) */
    cc_theme theme;
} cc_plot_impl;

extern cc_type CC_PLOT_TYPE;

#endif /* CC_GRAMMAR_PLOT_H */
