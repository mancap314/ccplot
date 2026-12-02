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
static int setup_boxplot(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    if (!x) return 0;
    const double *wcol = cy_ldata_extra(d, "width");
    double wdef = set(l->params.width) ? l->params.width : cy_geom_resolution(&d->aes[CY_A_X]) * 0.9;
    if (!l->params.outliers && d->outl) { /* outliers = FALSE */
        for (int i = 0; i < d->n; i++) free(d->outl[i]);
        free(d->outl);
        free(d->noutl);
        d->outl = NULL;
        d->noutl = NULL;
    }
    if (d->outl) {
        const double *ymin = cy_ldata_num(d, CY_A_YMIN), *ymax = cy_ldata_num(d, CY_A_YMAX);
        double *lo = cy_ldata_set_num(d, CY_A_YMIN_FINAL), *hi = cy_ldata_set_num(d, CY_A_YMAX_FINAL);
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
    const double *rel = l->params.varwidth ? cy_ldata_extra(d, "relvarwidth") : NULL;
    double relmax = 0;
    for (int i = 0; rel && i < d->n; i++)
        if (rel[i] > relmax) relmax = rel[i];
    double *xmin = cy_ldata_set_num(d, CY_A_XMIN), *xmax = cy_ldata_set_num(d, CY_A_XMAX);
    if (!xmin || !xmax) goto oom;
    x = cy_ldata_num(d, CY_A_X);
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

static void segment(const cy_draw_ctx *c, double x0, double y0, double x1, double y1, cy_rgba col,
                    double lw_px, const char *lt)
{
    if (!(col.a > 0 && lw_px > 0)) return;
    cy_dline dl = { 0 };
    cy_dline_add(c, &dl, x0, y0);
    cy_dline_add(c, &dl, x1, y1);
    cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw_px, lt, 0);
    cy_dline_free(&dl);
}

/* A closed polygon in data space: filled, then stroked with mitred joins. */
static void polygon(const cy_draw_ctx *c, const double *px, const double *py, int n, cy_rgba fill,
                    cy_rgba col, double lw_px, const char *lt)
{
    CyPath p;
    cy_path_init(&p);
    cy_dline dl = { 0 };
    for (int k = 0; k < n; k++) cy_dline_add(c, &dl, px[k], py[k]);
    cy_dline_close(c, &dl);
    cy_dline_to_path(&dl, &p);
    cy_dline_free(&dl);
    cy_path_close(&p);
    if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
    if (col.a > 0 && lw_px > 0) {
        cy_stroke_style st = cy_stroke_style_default(lw_px);
        st.join = CY_JOIN_MITER;
        st.cap = CY_CAP_BUTT;
        if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, &p, &st, col);
    }
    cy_path_free(&p);
}

static cy_rgba parse_or(const char *s, cy_rgba fallback)
{
    cy_rgba c = fallback;
    if (s && cy_color_parse(s, &c) != 0) c = fallback;
    return c;
}

typedef struct {
    cy_rgba col;
    double lw; /* px */
    const char *lt;
} part;

/* A part's style: its own colour, linetype and linewidth (mm), else the
 * box's (lw_px already in pixels). */
static part part_style(const cy_draw_ctx *c, const char *colour, const char *color, const char *lt, double lw,
                       cy_rgba dcol, const char *dlt, double dlw_px)
{
    part s = { dcol, dlw_px, dlt };
    const char *cs = colour ? colour : color;
    if (cs) s.col = parse_or(cs, dcol);
    if (lt) s.lt = lt;
    if (set(lw)) s.lw = cy_lwd_px(c, lw * CY_PT);
    return s;
}

static void draw_boxplot(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    const double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    const double *ymin = cy_ldata_num(d, CY_A_YMIN), *ymax = cy_ldata_num(d, CY_A_YMAX);
    const double *lower = cy_ldata_num(d, CY_A_LOWER), *upper = cy_ldata_num(d, CY_A_UPPER);
    const double *middle = cy_ldata_num(d, CY_A_MIDDLE);
    if (!x || !xmin || !xmax || !ymin || !ymax || !lower || !upper || !middle) return;
    const double *nu = cy_ldata_extra(d, "notchupper"), *nl = cy_ldata_extra(d, "notchlower");
    const CyLayerArgs *pa = &l->params;
    double fatten = set(pa->fatten) ? pa->fatten : 2;
    double notchwidth = set(pa->notchwidth) ? pa->notchwidth : 0.5;
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(xmin[i]) || !isfinite(xmax[i])) continue;
        double alpha = cy_geom_alpha(d, l, i);
        cy_rgba col = cy_geom_colour(d, l, i), fill = cy_geom_fill(d, l, i);
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, i) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, i);

        /* outliers: points (outlier.* parameters, else the box's values) */
        if (d->outl && d->noutl[i] > 0) {
            double shape = set(pa->outlier_shape) ? pa->outlier_shape : 19;
            double size = set(pa->outlier_size) ? pa->outlier_size : 1.5;
            double stroke = set(pa->outlier_stroke) ? pa->outlier_stroke : 0.5;
            double oa = set(pa->outlier_alpha) ? pa->outlier_alpha : alpha;
            cy_rgba oc = cy_with_alpha(parse_or(pa->outlier_colour, col), oa);
            cy_rgba of = cy_with_alpha(parse_or(pa->outlier_fill, fill), oa);
            double fontsize = size * CY_PT + stroke * CY_STROKE / 2;
            for (int k = 0; k < d->noutl[i]; k++)
                if (set(d->outl[i][k])) {
                    double ox, oy;
                    cy_map_xy(c, x[i], d->outl[i][k], &ox, &oy);
                    cy_geom_point_px(c, (int)shape, ox, oy, cy_pt_px(c, fontsize),
                                     cy_lwd_px(c, stroke * CY_STROKE / 2), oc, of);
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
        cy_rgba bf = cy_with_alpha(fill, alpha);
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
void cy_draw_key_boxplot(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1,
                         double y1)
{
    double w = x1 - x0, h = y1 - y0, xm = x0 + 0.5 * w;
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    double lw = cy_lwd_px(c, lwv * CY_PT);
    cy_rgba col = k->colour;
    if (col.a > 0 && lw > 0) {
        double xs[2] = { xm, xm };
        double ys1[2] = { y1 - 0.1 * h, y1 - 0.25 * h }, ys2[2] = { y1 - 0.75 * h, y1 - 0.9 * h };
        cy_draw_polyline(c->cv, xs, ys1, 2, col, lw, k->linetype, 0);
        cy_draw_polyline(c->cv, xs, ys2, 2, col, lw, k->linetype, 0);
    }
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, x0 + 0.125 * w, y0 + 0.25 * h, 0.75 * w, 0.5 * h);
    cy_rgba fill = cy_with_alpha(k->fill, k->alpha);
    if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
    if (col.a > 0 && lw > 0) {
        cy_stroke_style st = cy_stroke_style_default(lw);
        st.join = CY_JOIN_MITER;
        if (!k->linetype || cy_stroke_set_linetype(&st, k->linetype) != 1)
            cy_canvas_stroke_path(c->cv, &p, &st, col);
        double xs[2] = { x0 + 0.125 * w, x0 + 0.875 * w }, ys[2] = { y0 + 0.5 * h, y0 + 0.5 * h };
        cy_draw_polyline(c->cv, xs, ys, 2, col, lw, k->linetype, 0);
    }
    cy_path_free(&p);
}

const cy_geom CY_GEOM_BOXPLOT = {
    .name = "boxplot",
    .stat = &CY_STAT_BOXPLOT,
    .position = &CY_POS_DODGE2,
    .required = { CY_A_X, CY_A_LOWER, CY_A_UPPER, CY_A_MIDDLE, CY_A_YMIN, CY_A_YMAX },
    .nrequired = 6,
    .setup_data = setup_boxplot,
    .draw = draw_boxplot,
    .draw_key = cy_draw_key_boxplot,
    .def = { .colour = "mix:0.2", .fill = "paper", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = 19, .stroke = 0.5 },
    .aes_used = CY_AES_BIT(CY_A_COLOUR) | CY_AES_BIT(CY_A_FILL) | CY_AES_BIT(CY_A_SIZE) |
                CY_AES_BIT(CY_A_ALPHA) | CY_AES_BIT(CY_A_SHAPE) | CY_AES_BIT(CY_A_LINETYPE) |
                CY_AES_BIT(CY_A_LINEWIDTH),
    .orient = { .ok = 1 }, .key_flips = 1,
};
