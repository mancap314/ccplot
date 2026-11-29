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
static int one_row(cc_ldata *d, cc_aes_id a, double v, cc_aes_id b, double w, char *err,
                   size_t errsz)
{
    memset(d, 0, sizeof *d);
    d->n = 1;
    double *p = cc_ldata_set_num(d, a);
    double *q = b != CC_A_COUNT ? cc_ldata_set_num(d, b) : NULL;
    if (!p || (b != CC_A_COUNT && !q) || cc_ldata_add_group(d)) {
        cc_ldata_free(d);
        snprintf(err, errsz, "out of memory");
        return -1;
    }
    p[0] = v;
    if (q) q[0] = w;
    return 0;
}

static int hline_params(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    if (l->params.yintercept != l->params.yintercept) return 0;
    return one_row(d, CC_A_YINTERCEPT, l->params.yintercept, CC_A_COUNT, 0, err, errsz);
}

static int vline_params(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    if (l->params.xintercept != l->params.xintercept) return 0;
    return one_row(d, CC_A_XINTERCEPT, l->params.xintercept, CC_A_COUNT, 0, err, errsz);
}

/* geom_abline: intercept/slope parameters; with neither parameters nor a
 * mapping, ggplot draws intercept = 0, slope = 1. */
static int abline_params(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    memset(d, 0, sizeof *d);
    double a = l->params.intercept, b = l->params.slope;
    int mapped = cc_aes_get(&l->mapping, CC_A_INTERCEPT) || cc_aes_get(&l->mapping, CC_A_SLOPE);
    if (mapped && a != a && b != b) return 0;
    return one_row(d, CC_A_INTERCEPT, a == a ? a : 0, CC_A_SLOPE, b == b ? b : 1, err, errsz);
}

static void stroke_line(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l, int i,
                        double x0, double y0, double x1, double y1)
{
    double x[2] = { x0, x1 }, y[2] = { y0, y1 };
    cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, i), cc_geom_alpha(d, l, i));
    cc_draw_polyline(c->cv, x, y, 2, col, cc_lwd_px(c, cc_geom_linewidth(d, l, i) * CC_PT),
                     cc_geom_linetype(d, l, i), 0);
}

/* A data segment, munched in coord_polar() (GeomSegment) */
static void stroke_data(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l, int i, double x0,
                        double y0, double x1, double y1)
{
    cc_dline dl = { 0 };
    cc_dline_add(c, &dl, x0, y0);
    cc_dline_add(c, &dl, x1, y1);
    cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, i), cc_geom_alpha(d, l, i));
    cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, cc_lwd_px(c, cc_geom_linewidth(d, l, i) * CC_PT),
                     cc_geom_linetype(d, l, i), 0);
    cc_dline_free(&dl);
}

/* in coord_polar() reference lines span the range: circles and spokes */
static void draw_hline(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *v = cc_ldata_num(d, CC_A_YINTERCEPT);
    if (!v) return;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(v[i])) continue;
        if (c->polar) stroke_data(c, d, l, i, c->xr[0], v[i], c->xr[1], v[i]);
        else stroke_line(c, d, l, i, c->px0, cc_map_y(c, v[i]), c->px1, cc_map_y(c, v[i]));
    }
}

static void draw_vline(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *v = cc_ldata_num(d, CC_A_XINTERCEPT);
    if (!v) return;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(v[i])) continue;
        if (c->polar) stroke_data(c, d, l, i, v[i], c->yr[0], v[i], c->yr[1]);
        else stroke_line(c, d, l, i, cc_map_x(c, v[i]), c->py0, cc_map_x(c, v[i]), c->py1);
    }
}

static void draw_abline(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *a = cc_ldata_num(d, CC_A_INTERCEPT), *b = cc_ldata_num(d, CC_A_SLOPE);
    for (int i = 0; i < d->n; i++) {
        double ai = a ? a[i] : 0, bi = b ? b[i] : 1;
        if (!isfinite(ai) || !isfinite(bi)) continue;
        /* across the x range; the panel clip trims what leaves the panel */
        double x0 = c->xr[0], x1 = c->xr[1];
        if (!cc_coord_linear(c)) { /* the range in data units; the line bends */
            if (c->tx) x0 = cc_trans_inverse((cc_trans)c->tx, x0), x1 = cc_trans_inverse((cc_trans)c->tx, x1);
            stroke_data(c, d, l, i, x0, ai + bi * x0, x1, ai + bi * x1);
            continue;
        }
        stroke_line(c, d, l, i, cc_map_x(c, x0), cc_map_y(c, ai + bi * x0), cc_map_x(c, x1),
                    cc_map_y(c, ai + bi * x1));
    }
}

#define REFLINE_DEFAULTS                                                                     \
    { .colour = "black", .fill = "NA", .linetype = "solid", .size = NAN, .linewidth = 0.5,   \
      .alpha = NAN, .shape = NAN, .stroke = NAN }

const cc_geom CC_GEOM_HLINE = {
    .name = "hline", .stat = &CC_STAT_IDENTITY, .position = &CC_POS_IDENTITY,
    .required = { CC_A_YINTERCEPT }, .nrequired = 1, .no_inherit = 1,
    .params_data = hline_params, .draw = draw_hline, .draw_key = cc_draw_key_path,
    .def = REFLINE_DEFAULTS, .aes_used = CC_AES_USED_PATH,
};

const cc_geom CC_GEOM_VLINE = {
    .name = "vline", .stat = &CC_STAT_IDENTITY, .position = &CC_POS_IDENTITY,
    .required = { CC_A_XINTERCEPT }, .nrequired = 1, .no_inherit = 1,
    .params_data = vline_params, .draw = draw_vline, .draw_key = cc_draw_key_vline,
    .def = REFLINE_DEFAULTS, .aes_used = CC_AES_USED_PATH,
};

const cc_geom CC_GEOM_ABLINE = {
    .name = "abline", .stat = &CC_STAT_IDENTITY, .position = &CC_POS_IDENTITY,
    .nrequired = 0, .no_inherit = 1,
    .params_data = abline_params, .draw = draw_abline, .draw_key = cc_draw_key_abline,
    .def = REFLINE_DEFAULTS, .aes_used = CC_AES_USED_PATH,
};
