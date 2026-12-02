/*
 * geom_violin (ggplot2's GeomViolin): a mirrored density polygon per group,
 * with optional quantile lines.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* GeomViolin$setup_data: width (stat, parameter, 0.9 * resolution) and
 * the bounding box xmin / xmax of each row. */
static int setup_violin(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    if (!x) return 0;
    const double *wcol = cy_ldata_extra(d, "width");
    double wdef = l->params.width == l->params.width ? l->params.width
                                                     : cy_geom_resolution(&d->aes[CY_A_X]) * 0.9;
    double *xmin = cy_ldata_set_num(d, CY_A_XMIN), *xmax = cy_ldata_set_num(d, CY_A_XMAX);
    if (!xmin || !xmax) {
        snprintf(err, errsz, "out of memory in geom_violin");
        return -1;
    }
    x = cy_ldata_num(d, CY_A_X);
    for (int i = 0; i < d->n; i++) {
        double w = wcol && wcol[i] == wcol[i] ? wcol[i] : wdef;
        xmin[i] = x[i] - w / 2;
        xmax[i] = x[i] + w / 2;
    }
    return 0;
}

typedef struct {
    int row;
    double y;
} vrow;

static int cmp_vrow(const void *a, const void *b)
{
    const vrow *p = a, *q = b;
    if (p->y != q->y) return p->y < q->y ? -1 : 1;
    return p->row - q->row;
}

/* approxfun(xs, ys) at v (xs ascending), NA outside [xs[0], xs[m-1]]. */
static double approx_at(const double *xs, const double *ys, int m, double v)
{
    if (m == 0 || !(v >= xs[0] && v <= xs[m - 1])) return NAN;
    int i = 0;
    while (i < m - 1 && xs[i + 1] < v) i++;
    if (i == m - 1 || xs[i] == v) return ys[i];
    if (xs[i + 1] == xs[i]) return ys[i];
    return ys[i] + (ys[i + 1] - ys[i]) * ((v - xs[i]) / (xs[i + 1] - xs[i]));
}

static void draw_violin(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    const double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    const double *vw = cy_ldata_extra(d, "violinwidth");
    if (!x || !y || !xmin || !xmax || !vw || d->n == 0) return;
    vrow *r = malloc((size_t)d->n * sizeof *r);
    double *xl = malloc((size_t)d->n * sizeof *xl), *xr = malloc((size_t)d->n * sizeof *xr);
    double *ys = malloc((size_t)d->n * sizeof *ys);
    if (!r || !xl || !xr || !ys) goto done;
    /* quantile lines (ggplot2 4.0): drawn when quantile_linetype is set
     * (not blank), or solid when draw_quantiles is given */
    const CyLayerArgs *pa = &l->params;
    const double *qcol = cy_ldata_extra(d, "quantile_y");
    const char *qlt = pa->quantile_linetype;
    if (!qlt && pa->draw_quantiles[0] > 0 && pa->draw_quantiles[0] <= 1) qlt = "solid";
    int draw_q = qcol && qlt && strcmp(qlt, "blank") != 0 && strcmp(qlt, "0") != 0;
    CyPath p;
    cy_path_init(&p);
    cy_dline dl = { 0 };
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g && isfinite(y[i]) && isfinite(x[i]) && isfinite(vw[i]))
                r[m].row = i, r[m].y = y[i], m++;
        if (m < 2) continue;
        qsort(r, (size_t)m, sizeof *r, cmp_vrow);
        for (int k = 0; k < m; k++) { /* xminv / xmaxv */
            int i = r[k].row;
            xl[k] = x[i] - vw[i] * (x[i] - xmin[i]);
            xr[k] = x[i] + vw[i] * (xmax[i] - x[i]);
            ys[k] = y[i];
        }
        int r0 = r[0].row;
        cy_path_reset(&p);
        cy_dline_reset(&dl);
        for (int k = 0; k < m; k++) cy_dline_add(c, &dl, xl[k], ys[k]);
        for (int k = m - 1; k >= 0; k--) cy_dline_add(c, &dl, xr[k], ys[k]);
        cy_dline_close(c, &dl);
        cy_dline_to_path(&dl, &p);
        cy_path_close(&p);
        double alpha = cy_geom_alpha(d, l, r0);
        cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, r0), alpha);
        cy_rgba col = cy_geom_colour(d, l, r0);
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r0) * CY_PT);
        const char *lt = cy_geom_linetype(d, l, r0);
        if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
        if (col.a > 0 && lw > 0) { /* GeomPolygon: round joins */
            cy_stroke_style st = cy_stroke_style_default(lw);
            st.join = CY_JOIN_ROUND;
            st.cap = CY_CAP_BUTT;
            if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, &p, &st, col);
        }
        /* quantiles of the data: segments across the violin (alpha 1) */
        if (draw_q && ys[m - 1] > ys[0]) {
            cy_rgba qc = col;
            const char *qs = pa->quantile_colour ? pa->quantile_colour : pa->quantile_color;
            if (qs && cy_color_parse(qs, &qc) != 0) qc = col;
            double qlw = pa->quantile_linewidth == pa->quantile_linewidth
                             ? cy_lwd_px(c, pa->quantile_linewidth * CY_PT)
                             : lw;
            for (int i = 0; i < d->n; i++) {
                if (d->group[i] != g || !(qcol[i] == qcol[i])) continue;
                double yq = qcol[i];
                double a = approx_at(ys, xl, m, yq), b = approx_at(ys, xr, m, yq);
                if (!(qc.a > 0 && qlw > 0 && a == a && b == b)) continue;
                cy_dline_reset(&dl);
                cy_dline_add(c, &dl, a, yq);
                cy_dline_add(c, &dl, b, yq);
                cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, qc, qlw, qlt, 0);
            }
        }
    }
    cy_dline_free(&dl);
    cy_path_free(&p);
done:
    free(r);
    free(xl);
    free(xr);
    free(ys);
}

const cy_geom CY_GEOM_VIOLIN = {
    .name = "violin",
    .stat = &CY_STAT_YDENSITY,
    .position = &CY_POS_DODGE,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .setup_data = setup_violin,
    .draw = draw_violin,
    .draw_key = cy_draw_key_polygon,
    .def = { .colour = "mix:0.2", .fill = "paper", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_RECT,
    .orient = { .ok = 1 },
};
