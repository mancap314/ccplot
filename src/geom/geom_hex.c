/*
 * geom_hex (ggplot2's GeomHex): one hexagon per row.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>

/* GeomHex$draw_group: hexagon half-width dx = width / 2 and dy = height /
 * sqrt(3) / 2 (from the stat), else from the resolution; corners as
 * hexbin::hexcoords(dx, dy). */
static void draw_hex(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y || d->n == 0) return;
    const double *wc = cy_ldata_extra(d, "width"), *hc = cy_ldata_extra(d, "height");
    double dx = wc ? wc[0] / 2 : cy_geom_resolution(&d->aes[CY_A_X]);
    double dy = hc ? hc[0] / sqrt(3.0) / 2 : cy_geom_resolution(&d->aes[CY_A_Y]) / sqrt(3.0) / 2 * 1.15;
    const double hx[6] = { dx, dx, 0, -dx, -dx, 0 };
    const double hy[6] = { dy, -dy, -2 * dy, -dy, dy, 2 * dy };
    CyPath p;
    cy_path_init(&p);
    cy_dline dl = { 0 };
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(y[i])) continue;
        cy_path_reset(&p);
        cy_dline_reset(&dl);
        for (int k = 0; k < 6; k++) cy_dline_add(c, &dl, x[i] + hx[k], y[i] + hy[k]);
        cy_dline_close(c, &dl);
        cy_dline_to_path(&dl, &p);
        cy_path_close(&p);
        cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, i), cy_geom_alpha(d, l, i));
        if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
        cy_rgba col = cy_geom_colour(d, l, i);
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        if (col.a > 0 && lw > 0) {
            cy_stroke_style st = cy_stroke_style_default(lw);
            st.join = CY_JOIN_MITER;
            st.cap = CY_CAP_BUTT;
            const char *lt = cy_geom_linetype(d, l, i);
            if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, &p, &st, col);
        }
    }
    cy_path_free(&p);
    cy_dline_free(&dl);
}

const cy_geom CY_GEOM_HEX = {
    .name = "hex",
    .stat = &CY_STAT_BIN_HEX,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_hex,
    .draw_key = cy_draw_key_polygon,
    .def = { .colour = "NA", .fill = "mix:0.5", .linetype = "solid", .size = NAN, .linewidth = 0.5,
             .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_RECT,
};
