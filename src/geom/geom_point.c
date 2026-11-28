/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"
#include "raster/shapes.h"

#include <math.h>
#include <string.h>

/* ggplot2 GeomPoint$draw_panel: pointsGrob with
 *   fontsize = size * .pt + stroke * .stroke / 2,  lwd = stroke * .stroke / 2,
 *   col = alpha(colour, alpha),  fill = fill_alpha(fill, alpha). */
static void draw_point(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return;
    double stroke = cc_geom_stroke(l);
    for (int i = 0; i < d->n; i++) {
        if (!(x[i] == x[i]) || !(y[i] == y[i])) continue;
        double shape = cc_geom_shape(d, l, i), size = cc_geom_size(d, l, i);
        if (!(shape == shape) || !(size == size)) continue; /* NA: not drawn */
        double alpha = cc_geom_alpha(d, l, i);
        cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, i), alpha);
        cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, i), alpha);
        double st = stroke == stroke ? stroke : 0;
        double fontsize = size * CC_PT + st * CC_STROKE / 2;
        cc_canvas_point(c->cv, (int)shape, cc_map_x(c, x[i]), cc_map_y(c, y[i]),
                        cc_pt_px(c, fontsize), cc_lwd_px(c, st * CC_STROKE / 2), col, fill);
    }
}

const cc_geom CC_GEOM_POINT = {
    .name = "point",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_point,
    .def = { .colour = "black", .fill = "NA", .linetype = "solid", .size = 1.5,
             .linewidth = 0.5, .alpha = NAN, .shape = 19, .stroke = 0.5 },
};

const cc_geom *cc_geom_find(const char *name)
{
    const cc_geom *all[] = { &CC_GEOM_POINT };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (name && strcmp(name, all[i]->name) == 0) return all[i];
    return NULL;
}
