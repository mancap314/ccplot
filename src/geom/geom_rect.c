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

/* GeomBar$setup_data: width from the data (stat), the parameter, or
 * 0.9 * resolution; ymin/ymax from y and 0; xmin/xmax from x and width. */
static int setup_bar(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return 0;
    const double *wcol = cc_ldata_extra(d, "width");
    double wdef = l->params.width == l->params.width ? l->params.width
                                                     : cc_geom_resolution(&d->aes[CC_A_X]) * 0.9;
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
        if (xmin[i] != xmin[i] || xmax[i] != xmax[i] || ymin[i] != ymin[i] || ymax[i] != ymax[i])
            continue; /* NA; infinite sides reach the panel edges */
        cc_path_reset(&p);
        cc_geom_rect_path(c, &p, xmin[i], xmax[i], ymin[i], ymax[i]);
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
    { .colour = "NA", .fill = "mix:0.35", .linetype = "solid", .size = NAN, .linewidth = 0.5,  \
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
    .orient = { .ok = 1 },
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
    .orient = { .ok = 1 },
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
    .orient = { .ok = 1 },
};

/* geom_rect: rectangles given by xmin, xmax, ymin, ymax */
const cc_geom CC_GEOM_RECT = {
    .name = "rect",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_XMIN, CC_A_XMAX, CC_A_YMIN, CC_A_YMAX },
    .nrequired = 4,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = BAR_DEFAULTS,
    .aes_used = CC_AES_USED_RECT,
};

/* ------------------------------------------------------------------------ */
/* geom_tile and geom_raster                                                 */
/* ------------------------------------------------------------------------ */

/* GeomTile$setup_data: width / height from the data, the parameters or the
 * resolution of x / y; then the corners. */
static int setup_tile(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return 0;
    double w = l->params.width == l->params.width ? l->params.width : cc_geom_resolution(&d->aes[CC_A_X]);
    double h = l->params.height == l->params.height ? l->params.height : cc_geom_resolution(&d->aes[CC_A_Y]);
    double *xmin = cc_ldata_set_num(d, CC_A_XMIN), *xmax = cc_ldata_set_num(d, CC_A_XMAX);
    double *ymin = cc_ldata_set_num(d, CC_A_YMIN), *ymax = cc_ldata_set_num(d, CC_A_YMAX);
    if (!xmin || !xmax || !ymin || !ymax) {
        snprintf(err, errsz, "out of memory in geom_%s", l->geom->name);
        return -1;
    }
    x = cc_ldata_num(d, CC_A_X);
    y = cc_ldata_num(d, CC_A_Y);
    const double *wc = cc_ldata_extra(d, "width"), *hc = cc_ldata_extra(d, "height");
    for (int i = 0; i < d->n; i++) {
        double wi = wc && wc[i] == wc[i] ? wc[i] : w, hi = hc && hc[i] == hc[i] ? hc[i] : h;
        xmin[i] = x[i] - wi / 2, xmax[i] = x[i] + wi / 2;
        ymin[i] = y[i] - hi / 2, ymax[i] = y[i] + hi / 2;
    }
    return 0;
}

/* geom_bin_2d: stat_bin_2d's counts drawn as tiles (ggplot2 >= 3.5) */
const cc_geom CC_GEOM_BIN_2D = {
    .name = "bin_2d",
    .stat = &CC_STAT_BIN_2D,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_tile,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "NA", .fill = "mix:0.2", .linetype = "solid", .size = NAN, .linewidth = 0.1,
             .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
};

const cc_geom CC_GEOM_TILE = {
    .name = "tile",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_tile,
    .draw = draw_rect,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "NA", .fill = "mix:0.2", .linetype = "solid", .size = NAN, .linewidth = 0.1,
             .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
};

static int cmp_dbl(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* Sorted distinct values of v[0..n-1] (finite ones), in place into u. */
static int distinct(const double *v, int n, double *u)
{
    int m = 0;
    for (int i = 0; i < n; i++)
        if (isfinite(v[i])) u[m++] = v[i];
    qsort(u, (size_t)m, sizeof *u, cmp_dbl);
    int w = 0;
    for (int i = 0; i < m; i++)
        if (w == 0 || u[w - 1] != u[i]) u[w++] = u[i];
    return w;
}

static int find(const double *u, int n, double v)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (u[mid] < v) lo = mid + 1;
        else if (u[mid] > v) hi = mid - 1;
        else return mid;
    }
    return -1;
}

/* geom_raster: the cells as one image (one cell per distinct column and
 * row), edges on whole pixels so that neighbouring cells meet without
 * anti-aliasing seams; vector backends embed it as a picture */
static void draw_raster(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *xmin = cc_ldata_num(d, CC_A_XMIN), *xmax = cc_ldata_num(d, CC_A_XMAX);
    const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
    if (!xmin || !xmax || !ymin || !ymax || d->n == 0) return;
    int n = d->n;
    double *ux = malloc((size_t)n * sizeof *ux), *uy = malloc((size_t)n * sizeof *uy);
    double *xs = malloc((size_t)n * 2 * sizeof *xs), *ys = malloc((size_t)n * 2 * sizeof *ys);
    cc_rgba *cells = NULL;
    if (!ux || !uy || !xs || !ys) goto done;
    int nx = distinct(xmin, n, ux), ny = distinct(ymax, n, uy);
    if (nx == 0 || ny == 0) goto done;
    /* rows top to bottom: the largest ymax first */
    for (int i = 0, j = ny - 1; i < j; i++, j--) {
        double t = uy[i];
        uy[i] = uy[j], uy[j] = t;
    }
    cells = calloc((size_t)nx * ny, sizeof *cells);
    if (!cells) goto done;
    for (int k = 0; k < 2 * nx; k++) xs[k] = 0;
    for (int k = 0; k < 2 * ny; k++) ys[k] = 0;
    for (int i = 0; i < n; i++) {
        if (!isfinite(xmin[i]) || !isfinite(xmax[i]) || !isfinite(ymin[i]) || !isfinite(ymax[i])) continue;
        int cx = find(ux, nx, xmin[i]), ry = -1;
        for (int k = 0; k < ny; k++)
            if (uy[k] == ymax[i]) ry = k;
        if (cx < 0 || ry < 0) continue;
        xs[2 * cx] = floor(cc_map_x(c, xmin[i]) + 0.5), xs[2 * cx + 1] = floor(cc_map_x(c, xmax[i]) + 0.5);
        ys[2 * ry] = floor(cc_map_y(c, ymax[i]) + 0.5), ys[2 * ry + 1] = floor(cc_map_y(c, ymin[i]) + 0.5);
        cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, i), cc_geom_alpha(d, l, i));
        if (fill.a > 0) cells[(size_t)ry * nx + cx] = fill;
    }
    cc_canvas_raster(c->cv, nx, ny, xs, ys, cells);
done:
    free(ux);
    free(uy);
    free(xs);
    free(ys);
    free(cells);
}

const cc_geom CC_GEOM_RASTER = {
    .name = "raster",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_tile,
    .draw = draw_raster,
    .draw_key = cc_draw_key_rect,
    .def = { .colour = "NA", .fill = "mix:0.2", .linetype = "solid", .size = NAN, .linewidth = 0.5,
             .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_BIT(CC_A_FILL) | CC_AES_BIT(CC_A_ALPHA),
};
