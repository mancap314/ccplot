/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"
#include "raster/shapes.h"

#include <math.h>
#include <string.h>

/* ggplot2 GeomPoint$draw_panel: pointsGrob with
 *   fontsize = size * .pt + stroke * .stroke / 2,  lwd = stroke * .stroke / 2,
 *   col = alpha(colour, alpha),  fill = fill_alpha(fill, alpha). */
static void draw_point(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y) return;
    double stroke = cy_geom_stroke(l);
    for (int i = 0; i < d->n; i++) {
        if (!(x[i] == x[i]) || !(y[i] == y[i])) continue;
        double shape = cy_geom_shape(d, l, i), size = cy_geom_size(d, l, i);
        if (!(shape == shape) || !(size == size)) continue; /* NA: not drawn */
        double alpha = cy_geom_alpha(d, l, i);
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), alpha);
        cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, i), alpha);
        double st = stroke == stroke ? stroke : 0;
        double fontsize = size * CY_PT + st * CY_STROKE / 2;
        double px, py;
        cy_map_xy(c, x[i], y[i], &px, &py);
        cy_geom_point_px(c, (int)shape, px, py,
                        cy_pt_px(c, fontsize), cy_lwd_px(c, st * CY_STROKE / 2), col, fill);
    }
}

/* coord_3d(): one point primitive per row, at its depth; the glyph keeps
 * its size (no perspective scaling of the marks) */
static void draw_point3d(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    double stroke = cy_geom_stroke(l);
    for (int i = 0; i < d->n; i++) {
        double px, py, depth;
        if (!cy_map3d(c, d, i, &px, &py, &depth)) continue;
        double shape = cy_geom_shape(d, l, i), size = cy_geom_size(d, l, i);
        if (!(shape == shape) || !(size == size)) continue;
        double alpha = cy_geom_alpha(d, l, i);
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), alpha);
        cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, i), alpha);
        double st = stroke == stroke ? stroke : 0;
        double fontsize = size * CY_PT + st * CY_STROKE / 2;
        cy_prims_point(c->prims, px, py, depth, (int)shape, cy_pt_px(c, fontsize), cy_lwd_px(c, st * CY_STROKE / 2),
                       col, fill);
    }
}

const cy_geom CY_GEOM_POINT = {
    .name = "point",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_point,
    .draw3d = draw_point3d,
    .draw_key = cy_draw_key_point,
    .def = { .colour = "ink", .fill = "NA", .linetype = "solid", .size = 1.5,
             .linewidth = 0.5, .alpha = NAN, .shape = 19, .stroke = 0.5 }, .aes_used = CY_AES_USED_POINT,
};
