/*
 * Geoms (ggplot2's Geom objects): defaults, data setup and drawing.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GEOM_GEOM_H
#define CC_GEOM_GEOM_H

#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "position/position.h"
#include "raster/canvas.h"
#include "raster/text.h"
#include "stat/stat.h"

/* Everything a geom needs to draw into the panel. */
typedef struct {
    CcCanvas *cv;
    cc_fontset *fs;
    double px0, py0, px1, py1; /* panel rectangle, device pixels */
    double xr[2], yr[2];       /* data ranges shown on the axes */
    double dpi;
} cc_draw_ctx;

static inline double cc_map_x(const cc_draw_ctx *c, double v)
{
    return c->px0 + (v - c->xr[0]) / (c->xr[1] - c->xr[0]) * (c->px1 - c->px0);
}

static inline double cc_map_y(const cc_draw_ctx *c, double v)
{
    return c->py1 - (v - c->yr[0]) / (c->yr[1] - c->yr[0]) * (c->py1 - c->py0);
}

/* ggplot2 unit constants: .pt (points per mm) and .stroke (lwd per mm). */
#define CC_PT (72.27 / 25.4)
#define CC_STROKE (96 / 25.4)

/* Pixels for `pt` points and for R line width `lwd` (1/96 inch) at `dpi`. */
static inline double cc_pt_px(const cc_draw_ctx *c, double pt) { return pt * c->dpi / 72.0; }
static inline double cc_lwd_px(const cc_draw_ctx *c, double lwd) { return lwd * c->dpi / 96.0; }

/* ggplot2's default_aes. Colours are R colour strings ("NA" = none);
 * numbers NaN = NA. */
typedef struct {
    const char *colour, *fill, *linetype;
    double size, linewidth, alpha, shape, stroke;
} cc_geom_defaults;

typedef struct cc_geom {
    const char *name;
    const cc_stat *stat;          /* default stat */
    const cc_position *position;  /* default position */
    cc_aes_id required[4];        /* required after the stat */
    int nrequired;
    int no_inherit;               /* never inherits the plot mapping */
    /* Builds layer data from parameters (reference lines). Optional. */
    int (*params_data)(cc_ldata *d, const cc_layer *l, char *err, size_t errsz);
    /* Prepares data before the position adjustment. Optional. */
    int (*setup_data)(cc_ldata *d, const cc_layer *l, char *err, size_t errsz);
    void (*draw)(const cc_draw_ctx *ctx, const cc_ldata *d, const cc_layer *l);
    cc_geom_defaults def;
} cc_geom;

/* Per-row aesthetic values in ggplot2's order: the scale-mapped value, else
 * the layer constant (geom_*(.colour = ...)), else the geom default. */
cc_rgba cc_geom_colour(const cc_ldata *d, const cc_layer *l, int i);
cc_rgba cc_geom_fill(const cc_ldata *d, const cc_layer *l, int i);
double cc_geom_size(const cc_ldata *d, const cc_layer *l, int i);
double cc_geom_alpha(const cc_ldata *d, const cc_layer *l, int i);   /* NaN = keep */
double cc_geom_linewidth(const cc_ldata *d, const cc_layer *l, int i);
double cc_geom_shape(const cc_ldata *d, const cc_layer *l, int i);
double cc_geom_stroke(const cc_layer *l);
const char *cc_geom_linetype(const cc_ldata *d, const cc_layer *l, int i);

/* scales::alpha(): replaces the alpha channel unless `alpha` is NA. */
cc_rgba cc_with_alpha(cc_rgba c, double alpha);

/* Strokes a polyline in device pixels with ggplot line aesthetics.
 * `lwd_px` is the width in pixels; NULL/"solid" linetype is solid. */
void cc_draw_polyline(CcCanvas *cv, const double *x, const double *y, int n, cc_rgba col,
                      double lwd_px, const char *linetype, int round_ends);

/* Looks a geom up by name ("point", "line", ...); NULL if unknown. */
const cc_geom *cc_geom_find(const char *name);

extern const cc_geom CC_GEOM_POINT;
extern const cc_geom CC_GEOM_PATH;
extern const cc_geom CC_GEOM_LINE;
extern const cc_geom CC_GEOM_COL;
extern const cc_geom CC_GEOM_BAR;
extern const cc_geom CC_GEOM_HISTOGRAM;
extern const cc_geom CC_GEOM_AREA;
extern const cc_geom CC_GEOM_TEXT;
extern const cc_geom CC_GEOM_HLINE;
extern const cc_geom CC_GEOM_VLINE;
extern const cc_geom CC_GEOM_ABLINE;

#endif /* CC_GEOM_GEOM_H */
