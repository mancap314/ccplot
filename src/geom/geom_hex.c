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
static void draw_hex(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y || d->n == 0) return;
    const double *wc = cc_ldata_extra(d, "width"), *hc = cc_ldata_extra(d, "height");
    double dx = wc ? wc[0] / 2 : cc_geom_resolution(&d->aes[CC_A_X]);
    double dy = hc ? hc[0] / sqrt(3.0) / 2 : cc_geom_resolution(&d->aes[CC_A_Y]) / sqrt(3.0) / 2 * 1.15;
    const double hx[6] = { dx, dx, 0, -dx, -dx, 0 };
    const double hy[6] = { dy, -dy, -2 * dy, -dy, dy, 2 * dy };
    CcPath p;
    cc_path_init(&p);
    cc_dline dl = { 0 };
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(y[i])) continue;
        cc_path_reset(&p);
        cc_dline_reset(&dl);
        for (int k = 0; k < 6; k++) cc_dline_add(c, &dl, x[i] + hx[k], y[i] + hy[k]);
        cc_dline_close(c, &dl);
        cc_dline_to_path(&dl, &p);
        cc_path_close(&p);
        cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, i), cc_geom_alpha(d, l, i));
        if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
        cc_rgba col = cc_geom_colour(d, l, i);
        double lw = cc_lwd_px(c, cc_geom_linewidth(d, l, i) * CC_PT);
        if (col.a > 0 && lw > 0) {
            cc_stroke_style st = cc_stroke_style_default(lw);
            st.join = CC_JOIN_MITER;
            st.cap = CC_CAP_BUTT;
            const char *lt = cc_geom_linetype(d, l, i);
            if (!lt || cc_stroke_set_linetype(&st, lt) != 1) cc_canvas_stroke_path(c->cv, &p, &st, col);
        }
    }
    cc_path_free(&p);
    cc_dline_free(&dl);
}

const cc_geom CC_GEOM_HEX = {
    .name = "hex",
    .stat = &CC_STAT_BIN_HEX,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_hex,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "NA", .fill = "mix:0.5", .linetype = "solid", .size = NAN, .linewidth = 0.5,
             .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
};
