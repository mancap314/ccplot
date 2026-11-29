/*
 * Rectangle geoms: geom_col, geom_bar, geom_histogram (ggplot2's GeomBar
 * drawn as GeomRect).
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* ggplot2's resolution(x, zero = FALSE): 1 for mapped discrete positions or
 * a single value, else the smallest gap between distinct values. */
static double resolution(const cc_vec *v)
{
    if (v->mapped_discrete || v->n < 2) return 1;
    double *u = malloc((size_t)v->n * sizeof *u);
    if (!u) return 1;
    int m = 0;
    for (int i = 0; i < v->n; i++)
        if (isfinite(v->num[i])) u[m++] = v->num[i];
    qsort(u, (size_t)m, sizeof *u, cmp_d);
    double r = INFINITY;
    for (int i = 1; i < m; i++)
        if (u[i] > u[i - 1] && u[i] - u[i - 1] < r) r = u[i] - u[i - 1];
    free(u);
    return isfinite(r) ? r : 1;
}

/* GeomBar$setup_data: width from the data (stat), the parameter, or
 * 0.9 * resolution; ymin/ymax from y and 0; xmin/xmax from x and width. */
static int setup_bar(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return 0;
    const double *wcol = cc_ldata_extra(d, "width");
    double wdef = l->params.width == l->params.width ? l->params.width
                                                     : resolution(&d->aes[CC_A_X]) * 0.9;
    double *xmin = cc_ldata_set_num(d, CC_A_XMIN), *xmax = cc_ldata_set_num(d, CC_A_XMAX);
    double *ymin = cc_ldata_set_num(d, CC_A_YMIN), *ymax = cc_ldata_set_num(d, CC_A_YMAX);
    if (!xmin || !xmax || !ymin || !ymax) {
        snprintf(err, errsz, "out of memory in geom_bar");
        return -1;
    }
    x = cc_ldata_num(d, CC_A_X); /* unchanged, re-read for clarity */
    for (int i = 0; i < d->n; i++) {
        double w = wcol && wcol[i] == wcol[i] ? wcol[i] : wdef;
        xmin[i] = x[i] - w / 2;
        xmax[i] = x[i] + w / 2;
        ymin[i] = y[i] == y[i] ? fmin(y[i], 0) : NAN;
        ymax[i] = y[i] == y[i] ? fmax(y[i], 0) : NAN;
    }
    return 0;
}

/* GeomRect: one rectangle per row; fill with alpha, border without. */
static void draw_rect(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *xmin = cc_ldata_num(d, CC_A_XMIN), *xmax = cc_ldata_num(d, CC_A_XMAX);
    const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
    if (!xmin || !xmax || !ymin || !ymax) return;
    CcPath p;
    cc_path_init(&p);
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(xmin[i]) || !isfinite(xmax[i]) || !isfinite(ymin[i]) || !isfinite(ymax[i]))
            continue;
        double x0 = cc_map_x(c, xmin[i]), x1 = cc_map_x(c, xmax[i]);
        double y0 = cc_map_y(c, ymax[i]), y1 = cc_map_y(c, ymin[i]);
        cc_path_reset(&p);
        cc_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
        double alpha = cc_geom_alpha(d, l, i);
        cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, i), alpha);
        if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
        cc_rgba col = cc_geom_colour(d, l, i); /* border: no alpha in GeomRect */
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
}

#define BAR_DEFAULTS                                                                         \
    { .colour = "NA", .fill = "grey35", .linetype = "solid", .size = NAN, .linewidth = 0.5,  \
      .alpha = NAN, .shape = NAN, .stroke = NAN }

const cc_geom CC_GEOM_COL = {
    .name = "col",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_STACK,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_bar,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = BAR_DEFAULTS, .aes_used = CC_AES_USED_RECT,
};

/* geom_histogram: GeomBar with stat_bin (bar widths are the bin widths) */
const cc_geom CC_GEOM_HISTOGRAM = {
    .name = "histogram",
    .stat = &CC_STAT_BIN,
    .position = &CC_POS_STACK,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_bar,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = BAR_DEFAULTS, .aes_used = CC_AES_USED_RECT,
};

const cc_geom CC_GEOM_BAR = {
    .name = "bar",
    .stat = &CC_STAT_COUNT,
    .position = &CC_POS_STACK,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_bar,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = BAR_DEFAULTS, .aes_used = CC_AES_USED_RECT,
};
