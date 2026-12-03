/*
 * Vertical intervals (ggplot2's GeomErrorbar, GeomLinerange,
 * GeomPointrange and GeomCrossbar) with their legend keys, and
 * GeomSegment.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/shapes.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int set(double v) { return v == v; }

/* GeomErrorbar / GeomCrossbar $setup_data: width from the data, the
 * parameter or 0.9 * resolution; xmin / xmax around x. */
static int setup_width(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    if (!x) return 0;
    double w = set(l->params.width) ? l->params.width : cy_geom_resolution(&d->aes[CY_A_X]) * 0.9;
    double *xmin = cy_ldata_set_num(d, CY_A_XMIN), *xmax = cy_ldata_set_num(d, CY_A_XMAX);
    if (!xmin || !xmax) {
        snprintf(err, errsz, "out of memory in geom_%s", l->geom->name);
        return -1;
    }
    x = cy_ldata_num(d, CY_A_X);
    for (int i = 0; i < d->n; i++) xmin[i] = x[i] - w / 2, xmax[i] = x[i] + w / 2;
    return 0;
}

static void seg(const cy_draw_ctx *c, double x0, double y0, double x1, double y1, cy_rgba col, double lw,
                const char *lt)
{
    if (x0 != x0 || y0 != y0 || x1 != x1 || y1 != y1) return; /* NA */
    if (c->polar || (!cy_coord_linear(c) && x0 != x1 && y0 != y1)) { /* bends: munched */
        cy_dline dl = { 0 };
        cy_dline_add(c, &dl, x0, y0);
        cy_dline_add(c, &dl, x1, y1);
        if (col.a > 0 && lw > 0) cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw, lt, 0);
        cy_dline_free(&dl);
        return;
    }
    double xs[2] = { cy_map_x(c, x0), cy_map_x(c, x1) }, ys[2] = { cy_map_y(c, y0), cy_map_y(c, y1) };
    if (col.a > 0 && lw > 0) cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
}

/* errorbar: top whisker, vertical line, bottom whisker (GeomPath, butt) */
static void draw_errorbar(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    const double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    const double *ymin = cy_ldata_num(d, CY_A_YMIN), *ymax = cy_ldata_num(d, CY_A_YMAX);
    if (!x || !xmin || !xmax || !ymin || !ymax) return;
    for (int i = 0; i < d->n; i++) {
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, i);
        seg(c, xmin[i], ymax[i], xmax[i], ymax[i], col, lw, lt);
        seg(c, x[i], ymax[i], x[i], ymin[i], col, lw, lt);
        seg(c, xmin[i], ymin[i], xmax[i], ymin[i], col, lw, lt);
    }
}

static void draw_linerange(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    const double *ymin = cy_ldata_num(d, CY_A_YMIN), *ymax = cy_ldata_num(d, CY_A_YMAX);
    if (!x || !ymin || !ymax) return;
    for (int i = 0; i < d->n; i++) {
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
        seg(c, x[i], ymin[i], x[i], ymax[i], col, cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT),
            cy_geom_linetype(d, l, i));
    }
}

/* pointrange: the linerange, then a point of size * fatten (4) */
static void draw_pointrange(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    draw_linerange(c, d, l);
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y) return;
    double fatten = set(l->params.fatten) ? l->params.fatten : 4;
    double stroke = cy_geom_stroke(l);
    double st = set(stroke) ? stroke : 0;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(y[i])) continue;
        double shape = cy_geom_shape(d, l, i), size = cy_geom_size(d, l, i) * fatten;
        if (!set(shape) || !set(size)) continue;
        double alpha = cy_geom_alpha(d, l, i);
        double fontsize = size * CY_PT + st * CY_STROKE / 2;
        double px, py;
        cy_map_xy(c, x[i], y[i], &px, &py);
        cy_geom_point_px(c, (int)shape, px, py, cy_pt_px(c, fontsize),
                        cy_lwd_px(c, st * CY_STROKE / 2), cy_with_alpha(cy_geom_colour(d, l, i), alpha),
                        cy_with_alpha(cy_geom_fill(d, l, i), alpha));
    }
}

/* crossbar: a box (fill with alpha, mitred border), then the middle line
 * fatten (2.5) times wider */
static void draw_crossbar(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *y = cy_ldata_num(d, CY_A_Y);
    const double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    const double *ymin = cy_ldata_num(d, CY_A_YMIN), *ymax = cy_ldata_num(d, CY_A_YMAX);
    if (!y || !xmin || !xmax || !ymin || !ymax) return;
    double fatten = set(l->params.fatten) ? l->params.fatten : 2.5;
    CyPath p;
    cy_path_init(&p);
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(xmin[i]) || !isfinite(xmax[i]) || !isfinite(ymin[i]) || !isfinite(ymax[i])) continue;
        cy_path_reset(&p);
        cy_geom_rect_path(c, &p, xmin[i], xmax[i], ymin[i], ymax[i]);
        cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, i), cy_geom_alpha(d, l, i));
        cy_rgba col = cy_geom_colour(d, l, i);
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, i);
        if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
        if (col.a > 0 && lw > 0) {
            cy_stroke_style st = cy_stroke_style_default(lw);
            st.join = CY_JOIN_MITER;
            st.cap = CY_CAP_BUTT;
            if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, &p, &st, col);
        }
        seg(c, xmin[i], y[i], xmax[i], y[i], col, lw * fatten, lt);
    }
    cy_path_free(&p);
}

/* draw_key_linerange: a vertical line through the key (draw_key_vpath) */
static void draw_key_linerange(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1,
                               double y1)
{
    cy_draw_key_vline(c, k, x0, y0, x1, y1);
}

/* draw_key_pointrange: the vertical line and a point of size * 4 */
static void draw_key_pointrange(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1,
                                double y1)
{
    cy_draw_key_vline(c, k, x0, y0, x1, y1);
    cy_key_data pt = *k;
    pt.size = (set(k->size) ? k->size : 1.5) * 4;
    cy_draw_key_point(c, &pt, x0, y0, x1, y1);
}

/* draw_key_crossbar: a box 0.75 wide and 0.5 high with a middle line */
static void draw_key_crossbar(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1,
                              double y1)
{
    double w = x1 - x0, h = y1 - y0;
    double lwv = set(k->linewidth) ? k->linewidth : 0.5, lw = cy_lwd_px(c, lwv * CY_PT);
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, x0 + 0.125 * w, y0 + 0.25 * h, 0.75 * w, 0.5 * h);
    cy_rgba fill = cy_with_alpha(k->fill, k->alpha);
    if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
    if (k->colour.a > 0 && lw > 0) {
        cy_stroke_style st = cy_stroke_style_default(lw);
        st.join = CY_JOIN_MITER;
        if (!k->linetype || cy_stroke_set_linetype(&st, k->linetype) != 1)
            cy_canvas_stroke_path(c->cv, &p, &st, k->colour);
        double xs[2] = { x0 + 0.125 * w, x0 + 0.875 * w }, ys[2] = { y0 + 0.5 * h, y0 + 0.5 * h };
        cy_draw_polyline(c->cv, xs, ys, 2, k->colour, lw, k->linetype, 0);
    }
    cy_path_free(&p);
}

#define RANGE_DEFAULTS(fill_, size_, stroke_)                                                \
    { .colour = "ink", .fill = fill_, .linetype = "solid", .size = size_, .linewidth = 0.5, \
      .alpha = NAN, .shape = 19, .stroke = stroke_ }

const cy_geom CY_GEOM_ERRORBAR = {
    .name = "errorbar", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_YMIN, CY_A_YMAX }, .nrequired = 3,
    .setup_data = setup_width, .draw = draw_errorbar, .draw_key = cy_draw_key_path,
    .def = RANGE_DEFAULTS("NA", NAN, NAN), .aes_used = CY_AES_USED_PATH,
    .orient = { .ok = 1, .range_orth = CY_OR_YES },
};

const cy_geom CY_GEOM_LINERANGE = {
    .name = "linerange", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_YMIN, CY_A_YMAX }, .nrequired = 3,
    .draw = draw_linerange, .draw_key = draw_key_linerange,
    .def = RANGE_DEFAULTS("NA", NAN, NAN), .aes_used = CY_AES_USED_PATH,
    .orient = { .ok = 1, .range_orth = CY_OR_YES }, .key_flips = 1,
};

const cy_geom CY_GEOM_POINTRANGE = {
    .name = "pointrange", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y, CY_A_YMIN, CY_A_YMAX }, .nrequired = 4,
    .draw = draw_pointrange, .draw_key = draw_key_pointrange,
    .def = RANGE_DEFAULTS("NA", 0.5, 1),
    .aes_used = CY_AES_USED_PATH | CY_AES_BIT(CY_A_FILL) | CY_AES_BIT(CY_A_SIZE) | CY_AES_BIT(CY_A_SHAPE),
    .orient = { .ok = 1, .range_orth = CY_OR_YES }, .key_flips = 1,
};

const cy_geom CY_GEOM_CROSSBAR = {
    .name = "crossbar", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y, CY_A_YMIN, CY_A_YMAX }, .nrequired = 4,
    .setup_data = setup_width, .draw = draw_crossbar, .draw_key = draw_key_crossbar,
    .def = RANGE_DEFAULTS("NA", NAN, NAN), .aes_used = CY_AES_USED_RECT,
    .orient = { .ok = 1, .range_orth = CY_OR_YES }, .key_flips = 1,
};

/* GeomSegment$setup_data: xend defaults to x, yend to y. */
static int setup_segment(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    cy_aes_id from[2] = { CY_A_X, CY_A_Y }, to[2] = { CY_A_XEND, CY_A_YEND };
    for (int k = 0; k < 2; k++) {
        if (cy_ldata_has(d, to[k]) || !cy_ldata_num(d, from[k])) continue;
        double *e = cy_ldata_set_num(d, to[k]);
        if (!e) {
            snprintf(err, errsz, "out of memory in geom_segment");
            return -1;
        }
        memcpy(e, cy_ldata_num(d, from[k]), (size_t)d->n * sizeof *e);
        d->aes[to[k]].mapped_discrete = d->aes[from[k]].mapped_discrete;
    }
    return 0;
}

/* segments from (x, y) to (xend, yend): butt ends, alpha on the colour */
static void draw_segment(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    const double *xe = cy_ldata_num(d, CY_A_XEND), *ye = cy_ldata_num(d, CY_A_YEND);
    if (!x || !y || !xe || !ye) return;
    int ends = cy_arrow_ends(l);
    cy_dline dl = { 0 };
    for (int i = 0; i < d->n; i++) {
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, i);
        if (!ends) {
            seg(c, x[i], y[i], xe[i], ye[i], col, lw, lt);
            continue;
        }
        if (x[i] != x[i] || y[i] != y[i] || xe[i] != xe[i] || ye[i] != ye[i]) continue;
        cy_dline_reset(&dl);
        cy_dline_add(c, &dl, x[i], y[i]);
        cy_dline_add(c, &dl, xe[i], ye[i]);
        if (col.a > 0 && lw > 0) cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw, lt, 0);
        cy_draw_arrows(c, &l->params.arrow, ends, dl.x, dl.y, dl.n, col, cy_arrow_fill(d, l, i), lw, lt);
    }
    cy_dline_free(&dl);
}

const cy_geom CY_GEOM_SEGMENT = {
    .name = "segment", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y }, .nrequired = 2,
    .setup_data = setup_segment, .draw = draw_segment, .draw_key = cy_draw_key_path,
    .def = RANGE_DEFAULTS("NA", NAN, NAN), .aes_used = CY_AES_USED_PATH,
};

/* geom_rug: ticks 3% of the panel long on the sides in `sides` ("bl") */
static void draw_rug(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const char *sides = l->params.sides ? l->params.sides : "bl";
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    double lx = 0.03 * (c->py1 - c->py0), ly = 0.03 * (c->px1 - c->px0);
    for (int i = 0; i < d->n; i++) {
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, i);
        if (col.a <= 0 || lw <= 0) continue;
        if (c->polar) { /* at the transformed position (GeomRug) */
            if (!x || !y || !isfinite(x[i]) || !isfinite(y[i])) continue;
            double px, py;
            cy_map_xy(c, x[i], y[i], &px, &py);
            const char *sd = sides;
            for (; *sd; sd++) {
                double xs[2] = { px, px }, ys[2] = { c->py1, c->py1 - lx };
                if (*sd == 't') ys[0] = c->py0, ys[1] = c->py0 + lx;
                if (*sd == 'l') xs[0] = c->px0, xs[1] = c->px0 + ly, ys[0] = ys[1] = py;
                if (*sd == 'r') xs[0] = c->px1, xs[1] = c->px1 - ly, ys[0] = ys[1] = py;
                if (strchr("btlr", *sd)) cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
            }
            continue;
        }
        if (x && isfinite(x[i])) {
            double px = cy_map_x(c, x[i]);
            if (strchr(sides, 'b')) {
                double xs[2] = { px, px }, ys[2] = { c->py1, c->py1 - lx };
                cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
            }
            if (strchr(sides, 't')) {
                double xs[2] = { px, px }, ys[2] = { c->py0, c->py0 + lx };
                cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
            }
        }
        if (y && isfinite(y[i])) {
            double py = cy_map_y(c, y[i]);
            if (strchr(sides, 'l')) {
                double xs[2] = { c->px0, c->px0 + ly }, ys[2] = { py, py };
                cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
            }
            if (strchr(sides, 'r')) {
                double xs[2] = { c->px1, c->px1 - ly }, ys[2] = { py, py };
                cy_draw_polyline(c->cv, xs, ys, 2, col, lw, lt, 0);
            }
        }
    }
}

const cy_geom CY_GEOM_RUG = {
    .name = "rug", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .nrequired = 0,
    .draw = draw_rug, .draw_key = cy_draw_key_path,
    .def = RANGE_DEFAULTS("NA", NAN, NAN), .aes_used = CY_AES_USED_PATH,
};
