/*
 * geom_boxplot (ggplot2's GeomBoxplot, drawn as outlier points, whisker
 * segments and a GeomCrossbar box) and draw_key_boxplot.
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

/* GeomBoxplot$setup_data: box width (stat, parameter or 0.9 * resolution),
 * the outlier extent (ymin_final / ymax_final, which train the y scale)
 * and xmin / xmax, scaled by sqrt(n) with varwidth. */
static int setup_boxplot(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    if (!x) return 0;
    const double *wcol = cc_ldata_extra(d, "width");
    double wdef = set(l->params.width) ? l->params.width : cc_geom_resolution(&d->aes[CC_A_X]) * 0.9;
    if (!l->params.outliers && d->outl) { /* outliers = FALSE */
        for (int i = 0; i < d->n; i++) free(d->outl[i]);
        free(d->outl);
        free(d->noutl);
        d->outl = NULL;
        d->noutl = NULL;
    }
    if (d->outl) {
        const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
        double *lo = cc_ldata_set_num(d, CC_A_YMIN_FINAL), *hi = cc_ldata_set_num(d, CC_A_YMAX_FINAL);
        if (!lo || !hi) goto oom;
        for (int i = 0; i < d->n; i++) {
            lo[i] = ymin ? ymin[i] : NAN;
            hi[i] = ymax ? ymax[i] : NAN;
            for (int k = 0; k < d->noutl[i]; k++) {
                lo[i] = fmin(lo[i], d->outl[i][k]);
                hi[i] = fmax(hi[i], d->outl[i][k]);
            }
        }
    }
    const double *rel = l->params.varwidth ? cc_ldata_extra(d, "relvarwidth") : NULL;
    double relmax = 0;
    for (int i = 0; rel && i < d->n; i++)
        if (rel[i] > relmax) relmax = rel[i];
    double *xmin = cc_ldata_set_num(d, CC_A_XMIN), *xmax = cc_ldata_set_num(d, CC_A_XMAX);
    if (!xmin || !xmax) goto oom;
    x = cc_ldata_num(d, CC_A_X);
    for (int i = 0; i < d->n; i++) {
        double w = wcol && set(wcol[i]) ? wcol[i] : wdef;
        double f = rel && relmax > 0 ? rel[i] / relmax : 1;
        xmin[i] = x[i] - f * w / 2;
        xmax[i] = x[i] + f * w / 2;
    }
    return 0;
oom:
    snprintf(err, errsz, "out of memory in geom_boxplot");
    return -1;
}

static void segment(const cc_draw_ctx *c, double x0, double y0, double x1, double y1, cc_rgba col,
                    double lw_px, const char *lt)
{
    if (!(col.a > 0 && lw_px > 0)) return;
    cc_dline dl = { 0 };
    cc_dline_add(c, &dl, x0, y0);
    cc_dline_add(c, &dl, x1, y1);
    cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw_px, lt, 0);
    cc_dline_free(&dl);
}

/* A closed polygon in data space: filled, then stroked with mitred joins. */
static void polygon(const cc_draw_ctx *c, const double *px, const double *py, int n, cc_rgba fill,
                    cc_rgba col, double lw_px, const char *lt)
{
    CcPath p;
    cc_path_init(&p);
    cc_dline dl = { 0 };
    for (int k = 0; k < n; k++) cc_dline_add(c, &dl, px[k], py[k]);
    cc_dline_close(c, &dl);
    cc_dline_to_path(&dl, &p);
    cc_dline_free(&dl);
    cc_path_close(&p);
    if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
    if (col.a > 0 && lw_px > 0) {
        cc_stroke_style st = cc_stroke_style_default(lw_px);
        st.join = CC_JOIN_MITER;
        st.cap = CC_CAP_BUTT;
        if (!lt || cc_stroke_set_linetype(&st, lt) != 1) cc_canvas_stroke_path(c->cv, &p, &st, col);
    }
    cc_path_free(&p);
}

static cc_rgba parse_or(const char *s, cc_rgba fallback)
{
    cc_rgba c = fallback;
    if (s && cc_color_parse(s, &c) != 0) c = fallback;
    return c;
}

typedef struct {
    cc_rgba col;
    double lw; /* px */
    const char *lt;
} part;

/* A part's style: its own colour, linetype and linewidth (mm), else the
 * box's (lw_px already in pixels). */
static part part_style(const cc_draw_ctx *c, const char *colour, const char *color, const char *lt, double lw,
                       cc_rgba dcol, const char *dlt, double dlw_px)
{
    part s = { dcol, dlw_px, dlt };
    const char *cs = colour ? colour : color;
    if (cs) s.col = parse_or(cs, dcol);
    if (lt) s.lt = lt;
    if (set(lw)) s.lw = cc_lwd_px(c, lw * CC_PT);
    return s;
}

static void draw_boxplot(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    const double *xmin = cc_ldata_num(d, CC_A_XMIN), *xmax = cc_ldata_num(d, CC_A_XMAX);
    const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
    const double *lower = cc_ldata_num(d, CC_A_LOWER), *upper = cc_ldata_num(d, CC_A_UPPER);
    const double *middle = cc_ldata_num(d, CC_A_MIDDLE);
    if (!x || !xmin || !xmax || !ymin || !ymax || !lower || !upper || !middle) return;
    const double *nu = cc_ldata_extra(d, "notchupper"), *nl = cc_ldata_extra(d, "notchlower");
    const CcLayerArgs *pa = &l->params;
    double fatten = set(pa->fatten) ? pa->fatten : 2;
    double notchwidth = set(pa->notchwidth) ? pa->notchwidth : 0.5;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(xmin[i]) || !isfinite(xmax[i])) continue;
        double alpha = cc_geom_alpha(d, l, i);
        cc_rgba col = cc_geom_colour(d, l, i), fill = cc_geom_fill(d, l, i);
        double lw = cc_lwd_px(c, cc_geom_linewidth(d, l, i) * CC_PT);
        const char *lt = cc_geom_linetype(d, l, i);

        /* outliers: points (outlier.* parameters, else the box's values) */
        if (d->outl && d->noutl[i] > 0) {
            double shape = set(pa->outlier_shape) ? pa->outlier_shape : 19;
            double size = set(pa->outlier_size) ? pa->outlier_size : 1.5;
            double stroke = set(pa->outlier_stroke) ? pa->outlier_stroke : 0.5;
            double oa = set(pa->outlier_alpha) ? pa->outlier_alpha : alpha;
            cc_rgba oc = cc_with_alpha(parse_or(pa->outlier_colour, col), oa);
            cc_rgba of = cc_with_alpha(parse_or(pa->outlier_fill, fill), oa);
            double fontsize = size * CC_PT + stroke * CC_STROKE / 2;
            for (int k = 0; k < d->noutl[i]; k++)
                if (set(d->outl[i][k])) {
                    double ox, oy;
                    cc_map_xy(c, x[i], d->outl[i][k], &ox, &oy);
                    cc_geom_point_px(c, (int)shape, ox, oy, cc_pt_px(c, fontsize),
                                     cc_lwd_px(c, stroke * CC_STROKE / 2), oc, of);
                }
        }
        /* ggplot2 4.0 part styles: whisker, staple, median, box (each
         * defaulting to the box's colour, linetype and linewidth) */
        part wh = part_style(c, pa->whisker_colour, pa->whisker_color, pa->whisker_linetype,
                             pa->whisker_linewidth, col, lt, lw);
        part sp = part_style(c, pa->staple_colour, pa->staple_color, pa->staple_linetype,
                             pa->staple_linewidth, col, lt, lw);
        part bx = part_style(c, pa->box_colour, pa->box_color, pa->box_linetype, pa->box_linewidth, col, lt, lw);
        part md = part_style(c, pa->median_colour, pa->median_color, pa->median_linetype,
                             pa->median_linewidth, col, lt, lw * fatten);
        /* staples, then whiskers: segments without alpha */
        double sw = set(pa->staplewidth) ? pa->staplewidth : 0;
        if (sw != 0) {
            double s0 = (xmin[i] - x[i]) * sw + x[i], s1 = (xmax[i] - x[i]) * sw + x[i];
            segment(c, s0, ymax[i], s1, ymax[i], sp.col, sp.lw, sp.lt);
            segment(c, s0, ymin[i], s1, ymin[i], sp.col, sp.lw, sp.lt);
        }
        segment(c, x[i], upper[i], x[i], ymax[i], wh.col, wh.lw, wh.lt);
        segment(c, x[i], lower[i], x[i], ymin[i], wh.col, wh.lw, wh.lt);

        /* crossbar: the box (fill with alpha), then the median (fatten) */
        cc_rgba bf = cc_with_alpha(fill, alpha);
        double mx0 = xmin[i], mx1 = xmax[i];
        if (pa->notch && nu && nl) {
            double indent = (1 - notchwidth) * (xmax[i] - xmin[i]) / 2;
            double px[11] = { xmin[i], xmin[i], xmin[i] + indent, xmin[i], xmin[i], xmax[i],
                              xmax[i], xmax[i] - indent, xmax[i], xmax[i], xmin[i] };
            double py[11] = { upper[i], nu[i], middle[i], nl[i], lower[i], lower[i],
                              nl[i], middle[i], nu[i], upper[i], upper[i] };
            polygon(c, px, py, 11, bf, bx.col, bx.lw, bx.lt);
            mx0 += indent;
            mx1 -= indent;
        } else {
            double px[5] = { xmin[i], xmin[i], xmax[i], xmax[i], xmin[i] };
            double py[5] = { upper[i], lower[i], lower[i], upper[i], upper[i] };
            polygon(c, px, py, 5, bf, bx.col, bx.lw, bx.lt);
        }
        segment(c, mx0, middle[i], mx1, middle[i], md.col, md.lw, md.lt);
    }
}

/* draw_key_boxplot: whiskers at 0.1-0.25 and 0.75-0.9 of the key height, a
 * box 0.75 wide and 0.5 high, and the median (not fattened). */
void cc_draw_key_boxplot(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1,
                         double y1)
{
    double w = x1 - x0, h = y1 - y0, xm = x0 + 0.5 * w;
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    double lw = cc_lwd_px(c, lwv * CC_PT);
    cc_rgba col = k->colour;
    if (col.a > 0 && lw > 0) {
        double xs[2] = { xm, xm };
        double ys1[2] = { y1 - 0.1 * h, y1 - 0.25 * h }, ys2[2] = { y1 - 0.75 * h, y1 - 0.9 * h };
        cc_draw_polyline(c->cv, xs, ys1, 2, col, lw, k->linetype, 0);
        cc_draw_polyline(c->cv, xs, ys2, 2, col, lw, k->linetype, 0);
    }
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, x0 + 0.125 * w, y0 + 0.25 * h, 0.75 * w, 0.5 * h);
    cc_rgba fill = cc_with_alpha(k->fill, k->alpha);
    if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
    if (col.a > 0 && lw > 0) {
        cc_stroke_style st = cc_stroke_style_default(lw);
        st.join = CC_JOIN_MITER;
        if (!k->linetype || cc_stroke_set_linetype(&st, k->linetype) != 1)
            cc_canvas_stroke_path(c->cv, &p, &st, col);
        double xs[2] = { x0 + 0.125 * w, x0 + 0.875 * w }, ys[2] = { y0 + 0.5 * h, y0 + 0.5 * h };
        cc_draw_polyline(c->cv, xs, ys, 2, col, lw, k->linetype, 0);
    }
    cc_path_free(&p);
}

const cc_geom CC_GEOM_BOXPLOT = {
    .name = "boxplot",
    .stat = &CC_STAT_BOXPLOT,
    .position = &CC_POS_DODGE2,
    .required = { CC_A_X, CC_A_LOWER, CC_A_UPPER, CC_A_MIDDLE, CC_A_YMIN, CC_A_YMAX },
    .nrequired = 6,
    .setup_data = setup_boxplot,
    .draw = draw_boxplot,
    .draw_key = cc_draw_key_boxplot,
    .def = { .colour = "mix:0.2", .fill = "paper", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = 19, .stroke = 0.5 },
    .aes_used = CC_AES_BIT(CC_A_COLOUR) | CC_AES_BIT(CC_A_FILL) | CC_AES_BIT(CC_A_SIZE) |
                CC_AES_BIT(CC_A_ALPHA) | CC_AES_BIT(CC_A_SHAPE) | CC_AES_BIT(CC_A_LINETYPE) |
                CC_AES_BIT(CC_A_LINEWIDTH),
    .orient = { .ok = 1 }, .key_flips = 1,
};
