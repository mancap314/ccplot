/*
 * Geoms (ggplot2's Geom objects): defaults, data setup and drawing.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GEOM_GEOM_H
#define CY_GEOM_GEOM_H

#include <math.h>

#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "position/position.h"
#include "raster/canvas.h"
#include "raster/shapes.h"
#include "raster/text.h"
#include "scale/scale.h"
#include "stat/stat.h"
#include "layout/panel3d.h"
#include "layout/prims3d.h"

/* Everything a geom needs to draw into the panel. */
typedef struct {
    CyCanvas *cv;
    cy_fontset *fs;
    double px0, py0, px1, py1; /* panel rectangle, device pixels */
    double xr[2], yr[2];       /* data ranges shown on the axes */
    double dpi;
    /* Horizontal layer: the geom draws in its own frame (x along the plot's
     * y axis); the canvas transform turns it. See cy_geom_point_px(). */
    int flip;
    /* coord_trans(): cy_trans of the frame's x and y, applied to data
     * before mapping (xr, yr are then in transformed units) */
    int tx, ty;
    /* coord_polar(): 1 theta = x, 2 theta = y, with the start angle and
     * direction. xr and yr are then the plot's x and y ranges, and `swap`
     * marks a horizontal layer (its frame is the plot's (y, x)). */
    int polar, swap;
    double dir;
    double arc[2];     /* theta range, radians (coord_polar: start + 0..2 pi) */
    double rr[2];      /* radius range in panel units (coord_polar: 0..0.4) */
    double bx[2], by[2]; /* the panel's part of the unit square (coord_radial) */
    /* coord_3d(): the fitted view, and the primitives geoms emit (draw3d) */
    const cy_frame3d *f3;
    cy_prims *prims;
} cy_draw_ctx;

/* coord_trans() value: t(v) in the transformed units of `range`;
 * infinite data, and values the transform sends to infinity, are
 * squished onto the range ends (ggplot2's squish_infinite). */
double cy_coord_value(int trans, double v, const double range[2]);

static inline double cy_map_x(const cy_draw_ctx *c, double v)
{
    if (c->tx) v = cy_coord_value(c->tx, v, c->xr);
    else if (isinf(v)) v = v < 0 ? c->xr[0] : c->xr[1]; /* squish_infinite() */
    return c->px0 + (v - c->xr[0]) / (c->xr[1] - c->xr[0]) * (c->px1 - c->px0);
}

static inline double cy_map_y(const cy_draw_ctx *c, double v)
{
    if (c->ty) v = cy_coord_value(c->ty, v, c->yr);
    else if (isinf(v)) v = v < 0 ? c->yr[0] : c->yr[1];
    return c->py1 - (v - c->yr[0]) / (c->yr[1] - c->yr[0]) * (c->py1 - c->py0);
}

/* Straight data lines stay straight on screen? */
static inline int cy_coord_linear(const cy_draw_ctx *c) { return !c->tx && !c->ty && !c->polar; }

/* coord_polar(): theta of a theta value (radians from 12 o'clock,
 * clockwise; ggplot2's theta_rescale) and radius of an r value (0 to 0.4
 * of the panel; r_rescale). Infinite values are squished onto the range. */
double cy_polar_theta(const cy_draw_ctx *c, double v);
double cy_polar_r(const cy_draw_ctx *c, double v);

/* Device position of data point (u, v) in the geom's frame: polar, or
 * cy_map_x / cy_map_y. */
void cy_polar_map(const cy_draw_ctx *c, double u, double v, double *px, double *py);
/* Device position of (theta, r) in panel units (radius 0.5 = half the
 * unit square) */
void cy_polar_px(const cy_draw_ctx *c, double theta, double r, double *px, double *py);
/* ggplot2's in_arc(): theta (radians) within the arc? */
int cy_in_arc(double theta, const double arc[2]);
static inline void cy_map_xy(const cy_draw_ctx *c, double u, double v, double *px, double *py)
{
    if (c->polar) {
        cy_polar_map(c, u, v, px, py);
        return;
    }
    *px = cy_map_x(c, u);
    *py = cy_map_y(c, v);
}

/*
 * A device polyline built from data points. In a non-linear coordinate
 * system every segment is first cut into pieces in data space, as
 * ggplot2's coord_munch() does (segment_length 0.01 of the panel
 * diagonal), so straight data lines bend as they should; otherwise the
 * points are only mapped. NaN coordinates break the line.
 */
typedef struct {
    double *x, *y;
    int n, cap;
    double lx, ly, fx, fy; /* last and first data points */
    int has_last, oom;
} cy_dline;

void cy_dline_reset(cy_dline *l);
void cy_dline_add(const cy_draw_ctx *c, cy_dline *l, double x, double y);
/* Back to the first point (a polygon's closing edge, munched). */
void cy_dline_close(const cy_draw_ctx *c, cy_dline *l);
/* Appends the points to `p`: move_to the first, line_to the rest. */
void cy_dline_to_path(const cy_dline *l, CyPath *p);
void cy_dline_free(cy_dline *l);

/* A data rectangle as a path: a device rectangle, or in coord_polar() a
 * munched polygon (ggplot2's rect_to_poly()), a wedge or ring sector. */
void cy_geom_rect_path(const cy_draw_ctx *c, CyPath *p, double xmin, double xmax, double ymin, double ymax);

/* A point glyph at device (x, y) in the geom's frame, kept upright in a
 * flipped layer (the frame's reflection is undone around the point). */
static inline void cy_geom_point_px(const cy_draw_ctx *c, int shape, double x, double y, double size,
                                    double lwd, cy_rgba col, cy_rgba fill)
{
    if (!c->flip) {
        cy_canvas_point(c->cv, shape, x, y, size, lwd, col, fill);
        return;
    }
    cy_canvas_save(c->cv);
    cy_canvas_transform(c->cv, (cy_affine){ 0, -1, -1, 0, x + y, x + y });
    cy_canvas_point(c->cv, shape, x, y, size, lwd, col, fill);
    cy_canvas_restore(c->cv);
}

/* Text and labels anchored at device (x, y) in the geom's frame: in a
 * flipped frame the reflection is undone around the anchor, so glyphs stay
 * upright. Pair every begin with an end. */
static inline void cy_geom_upright_begin(const cy_draw_ctx *c, double x, double y)
{
    if (!c->flip) return;
    cy_canvas_save(c->cv);
    cy_canvas_transform(c->cv, (cy_affine){ 0, -1, -1, 0, x + y, x + y });
}

static inline void cy_geom_upright_end(const cy_draw_ctx *c)
{
    if (c->flip) cy_canvas_restore(c->cv);
}

/* ggplot2 unit constants: .pt (points per mm) and .stroke (lwd per mm). */
#define CY_PT (72.27 / 25.4)
#define CY_STROKE (96 / 25.4)

/* Pixels for `pt` points and for R line width `lwd` (1/96 inch) at `dpi`. */
static inline double cy_pt_px(const cy_draw_ctx *c, double pt) { return pt * c->dpi / 72.0; }
static inline double cy_lwd_px(const cy_draw_ctx *c, double lwd) { return lwd * c->dpi / 96.0; }

/* ggplot2's default_aes. Colours are R colour strings ("NA" = none);
 * numbers NaN = NA. */
typedef struct {
    const char *colour, *fill, *linetype;
    double size, linewidth, alpha, shape, stroke;
} cy_geom_defaults;

/* Aesthetics of one legend key (ggplot2's draw_key_*() data). */
typedef struct {
    cy_rgba colour, fill;
    double size, alpha, shape, stroke, linewidth;
    const char *linetype;
    const char *label;          /* draw_key_text */
    cy_font_face face;
    int se;                     /* draw_key_smooth: the band is shown */
    double label_padding, label_r, label_size; /* draw_key_label (NaN: default) */
    const CyArrow *arrow;       /* draw_key_path: the layer's arrow, or NULL */
    cy_rgba arrow_fill;
    int arrow_fill_set;         /* arrow_fill given (else the key's colour) */
} cy_key_data;

typedef struct cy_geom {
    const char *name;
    const cy_stat *stat;          /* default stat */
    const cy_position *position;  /* default position */
    cy_aes_id required[6];        /* required after the stat */
    int nrequired;
    int no_inherit;               /* never inherits the plot mapping */
    /* Builds layer data from parameters (reference lines). Optional. */
    int (*params_data)(cy_ldata *d, const cy_layer *l, char *err, size_t errsz);
    /* Prepares data before the position adjustment. Optional. */
    int (*setup_data)(cy_ldata *d, const cy_layer *l, char *err, size_t errsz);
    void (*draw)(const cy_draw_ctx *ctx, const cy_ldata *d, const cy_layer *l);
    /* coord_3d(): emits depth-sorted primitives into ctx->prims (NULL: the
     * geom has no 3D form) */
    void (*draw3d)(const cy_draw_ctx *ctx, const cy_ldata *d, const cy_layer *l);
    /* Draws one legend key glyph in box (x0, y0)-(x1, y1), device px. */
    void (*draw_key)(const cy_draw_ctx *ctx, const cy_key_data *k, double x0, double y0, double x1,
                     double y1);
    cy_geom_defaults def;
    /* Non-position aesthetics the geom understands (ggplot2's names of
     * default_aes), as CY_AES_BIT() flags: a layer only joins a legend for
     * an aesthetic its geom uses. */
    unsigned aes_used;
    /* Orientation detection when the stat has none (identity). */
    cy_orient_rule orient;
    /* The legend key turns with the layer (draw_key_boxplot & co). */
    int key_flips;
} cy_geom;

#define CY_AES_BIT(a) (1u << (a))

/* aes_used sets shared by several geoms */
#define CY_AES_USED_POINT                                                       \
    (CY_AES_BIT(CY_A_COLOUR) | CY_AES_BIT(CY_A_FILL) | CY_AES_BIT(CY_A_SIZE) | \
     CY_AES_BIT(CY_A_SHAPE) | CY_AES_BIT(CY_A_ALPHA))
#define CY_AES_USED_PATH                                                        \
    (CY_AES_BIT(CY_A_COLOUR) | CY_AES_BIT(CY_A_LINEWIDTH) |                     \
     CY_AES_BIT(CY_A_LINETYPE) | CY_AES_BIT(CY_A_ALPHA))
#define CY_AES_USED_RECT                                                        \
    (CY_AES_BIT(CY_A_COLOUR) | CY_AES_BIT(CY_A_FILL) |                          \
     CY_AES_BIT(CY_A_LINEWIDTH) | CY_AES_BIT(CY_A_LINETYPE) | CY_AES_BIT(CY_A_ALPHA))
#define CY_AES_USED_TEXT (CY_AES_BIT(CY_A_COLOUR) | CY_AES_BIT(CY_A_SIZE) | CY_AES_BIT(CY_A_ALPHA))

/* Per-row aesthetic values in ggplot2's order: the scale-mapped value, else
 * the layer constant (geom_*(.colour = ...)), else the geom default. */
cy_rgba cy_geom_colour(const cy_ldata *d, const cy_layer *l, int i);
cy_rgba cy_geom_fill(const cy_ldata *d, const cy_layer *l, int i);
double cy_geom_size(const cy_ldata *d, const cy_layer *l, int i);
double cy_geom_alpha(const cy_ldata *d, const cy_layer *l, int i);   /* NaN = keep */
double cy_geom_linewidth(const cy_ldata *d, const cy_layer *l, int i);
double cy_geom_shape(const cy_ldata *d, const cy_layer *l, int i);
double cy_geom_stroke(const cy_layer *l);
const char *cy_geom_linetype(const cy_ldata *d, const cy_layer *l, int i);

/* ggplot2's resolution(x, zero = FALSE): 1 for mapped discrete positions
 * or a single value, else the smallest gap between distinct values. */
double cy_geom_resolution(const cy_vec *v);

/* scales::alpha(): replaces the alpha channel unless `alpha` is NA. */
cy_rgba cy_with_alpha(cy_rgba c, double alpha);

/* Strokes a polyline in device pixels with ggplot line aesthetics.
 * `lwd_px` is the width in pixels; NULL/"solid" linetype is solid. */
void cy_draw_polyline(CyCanvas *cv, const double *x, const double *y, int n, cy_rgba col,
                      double lwd_px, const char *linetype, int round_ends);

/* Arrow heads (grid's arrows) on a device polyline: `ends` 1 = first, 2 =
 * last, 3 = both. Heads are stroked like the line (butt ends, round
 * joins); closed heads are filled with `fill`. The direction is the last
 * (first) piece of the line; NA points are skipped. */
void cy_draw_arrows(const cy_draw_ctx *c, const CyArrow *a, int ends, const double *x, const double *y, int n,
                    cy_rgba col, cy_rgba fill, double lwd_px, const char *linetype);
/* The layer's arrow ends (1 first, 2 last, 3 both), 0 without arrow(). */
int cy_arrow_ends(const cy_layer *l);
/* Closed heads' fill: arrow_fill, else the colour; alpha applied. */
cy_rgba cy_arrow_fill(const cy_ldata *d, const cy_layer *l, int i);

/* coord_3d(): the device position and depth of row i's (x, y, z); a layer
 * without z sits on the floor of the box. 0 if a coordinate is NA. */
int cy_map3d(const cy_draw_ctx *c, const cy_ldata *d, int i, double *px, double *py, double *depth);

/* Key data from the layer's constants and the geom's defaults (colours
 * resolved with theme t). */
cy_key_data cy_geom_key_defaults(const cy_layer *l, const cy_theme *t);

/* ggplot2's draw_key_point / path / polygon / rect / text / vline / abline. */
void cy_draw_key_point(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_path(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_polygon(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_rect(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_text(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_vline(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_abline(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);
void cy_draw_key_boxplot(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1);

/* Looks a geom up by name ("point", "line", ...); NULL if unknown. */
const cy_geom *cy_geom_find(const char *name);

extern const cy_geom CY_GEOM_POINT;
extern const cy_geom CY_GEOM_PATH;
extern const cy_geom CY_GEOM_LINE;
extern const cy_geom CY_GEOM_COL;
extern const cy_geom CY_GEOM_BAR;
extern const cy_geom CY_GEOM_HISTOGRAM;
extern const cy_geom CY_GEOM_AREA;
extern const cy_geom CY_GEOM_TEXT;
extern const cy_geom CY_GEOM_HLINE;
extern const cy_geom CY_GEOM_VLINE;
extern const cy_geom CY_GEOM_ABLINE;
extern const cy_geom CY_GEOM_POLYGON;
extern const cy_geom CY_GEOM_SURFACE;
extern const cy_geom CY_GEOM_BOXPLOT;
extern const cy_geom CY_GEOM_DENSITY;
extern const cy_geom CY_GEOM_VIOLIN;
extern const cy_geom CY_GEOM_RIBBON;
extern const cy_geom CY_GEOM_SMOOTH;
extern const cy_geom CY_GEOM_ERRORBAR;
extern const cy_geom CY_GEOM_LINERANGE;
extern const cy_geom CY_GEOM_POINTRANGE;
extern const cy_geom CY_GEOM_CROSSBAR;
extern const cy_geom CY_GEOM_SEGMENT;
extern const cy_geom CY_GEOM_RECT;
extern const cy_geom CY_GEOM_STEP;
extern const cy_geom CY_GEOM_FREQPOLY;
extern const cy_geom CY_GEOM_LABEL;
extern const cy_geom CY_GEOM_CONTOUR;
extern const cy_geom CY_GEOM_DENSITY_2D;
extern const cy_geom CY_GEOM_BIN_2D;
extern const cy_geom CY_GEOM_HEX;
extern const cy_geom CY_GEOM_TILE;
extern const cy_geom CY_GEOM_RASTER;
extern const cy_geom CY_GEOM_RUG;

#endif /* CY_GEOM_GEOM_H */
