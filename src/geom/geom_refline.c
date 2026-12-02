/*
 * Reference lines: geom_hline, geom_vline, geom_abline.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* A one-row layer from a parameter, as geom_hline(yintercept = ...) does in
 * ggplot2. Leaves `d` empty when the parameter is not given (the mapping is
 * then evaluated instead). */
static int one_row(cy_ldata *d, cy_aes_id a, double v, cy_aes_id b, double w, char *err,
                   size_t errsz)
{
    memset(d, 0, sizeof *d);
    d->n = 1;
    double *p = cy_ldata_set_num(d, a);
    double *q = b != CY_A_COUNT ? cy_ldata_set_num(d, b) : NULL;
    if (!p || (b != CY_A_COUNT && !q) || cy_ldata_add_group(d)) {
        cy_ldata_free(d);
        snprintf(err, errsz, "out of memory");
        return -1;
    }
    p[0] = v;
    if (q) q[0] = w;
    return 0;
}

static int hline_params(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    if (l->params.yintercept != l->params.yintercept) return 0;
    return one_row(d, CY_A_YINTERCEPT, l->params.yintercept, CY_A_COUNT, 0, err, errsz);
}

static int vline_params(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    if (l->params.xintercept != l->params.xintercept) return 0;
    return one_row(d, CY_A_XINTERCEPT, l->params.xintercept, CY_A_COUNT, 0, err, errsz);
}

/* geom_abline: intercept/slope parameters; with neither parameters nor a
 * mapping, ggplot draws intercept = 0, slope = 1. */
static int abline_params(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    double a = l->params.intercept, b = l->params.slope;
    int mapped = cy_aes_get(&l->mapping, CY_A_INTERCEPT) || cy_aes_get(&l->mapping, CY_A_SLOPE);
    if (mapped && a != a && b != b) return 0;
    return one_row(d, CY_A_INTERCEPT, a == a ? a : 0, CY_A_SLOPE, b == b ? b : 1, err, errsz);
}

static void stroke_line(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l, int i,
                        double x0, double y0, double x1, double y1)
{
    double x[2] = { x0, x1 }, y[2] = { y0, y1 };
    cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
    cy_draw_polyline(c->cv, x, y, 2, col, cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT),
                     cy_geom_linetype(d, l, i), 0);
}

/* A data segment, munched in coord_polar() (GeomSegment) */
static void stroke_data(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l, int i, double x0,
                        double y0, double x1, double y1)
{
    cy_dline dl = { 0 };
    cy_dline_add(c, &dl, x0, y0);
    cy_dline_add(c, &dl, x1, y1);
    cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
    cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT),
                     cy_geom_linetype(d, l, i), 0);
    cy_dline_free(&dl);
}

/* in coord_polar() reference lines span the range: circles and spokes */
static void draw_hline(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *v = cy_ldata_num(d, CY_A_YINTERCEPT);
    if (!v) return;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(v[i])) continue;
        if (c->polar) stroke_data(c, d, l, i, c->xr[0], v[i], c->xr[1], v[i]);
        else stroke_line(c, d, l, i, c->px0, cy_map_y(c, v[i]), c->px1, cy_map_y(c, v[i]));
    }
}

static void draw_vline(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *v = cy_ldata_num(d, CY_A_XINTERCEPT);
    if (!v) return;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(v[i])) continue;
        if (c->polar) stroke_data(c, d, l, i, v[i], c->yr[0], v[i], c->yr[1]);
        else stroke_line(c, d, l, i, cy_map_x(c, v[i]), c->py0, cy_map_x(c, v[i]), c->py1);
    }
}

static void draw_abline(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *a = cy_ldata_num(d, CY_A_INTERCEPT), *b = cy_ldata_num(d, CY_A_SLOPE);
    for (int i = 0; i < d->n; i++) {
        double ai = a ? a[i] : 0, bi = b ? b[i] : 1;
        if (!isfinite(ai) || !isfinite(bi)) continue;
        /* across the x range; the panel clip trims what leaves the panel */
        double x0 = c->xr[0], x1 = c->xr[1];
        if (!cy_coord_linear(c)) { /* the range in data units; the line bends */
            if (c->tx) x0 = cy_trans_inverse((cy_trans)c->tx, x0), x1 = cy_trans_inverse((cy_trans)c->tx, x1);
            stroke_data(c, d, l, i, x0, ai + bi * x0, x1, ai + bi * x1);
            continue;
        }
        stroke_line(c, d, l, i, cy_map_x(c, x0), cy_map_y(c, ai + bi * x0), cy_map_x(c, x1),
                    cy_map_y(c, ai + bi * x1));
    }
}

#define REFLINE_DEFAULTS                                                                     \
    { .colour = "ink", .fill = "NA", .linetype = "solid", .size = NAN, .linewidth = 0.5,   \
      .alpha = NAN, .shape = NAN, .stroke = NAN }

const cy_geom CY_GEOM_HLINE = {
    .name = "hline", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_YINTERCEPT }, .nrequired = 1, .no_inherit = 1,
    .params_data = hline_params, .draw = draw_hline, .draw_key = cy_draw_key_path,
    .def = REFLINE_DEFAULTS, .aes_used = CY_AES_USED_PATH,
};

const cy_geom CY_GEOM_VLINE = {
    .name = "vline", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .required = { CY_A_XINTERCEPT }, .nrequired = 1, .no_inherit = 1,
    .params_data = vline_params, .draw = draw_vline, .draw_key = cy_draw_key_vline,
    .def = REFLINE_DEFAULTS, .aes_used = CY_AES_USED_PATH,
};

const cy_geom CY_GEOM_ABLINE = {
    .name = "abline", .stat = &CY_STAT_IDENTITY, .position = &CY_POS_IDENTITY,
    .nrequired = 0, .no_inherit = 1,
    .params_data = abline_params, .draw = draw_abline, .draw_key = cy_draw_key_abline,
    .def = REFLINE_DEFAULTS, .aes_used = CY_AES_USED_PATH,
};
