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
static int setup_violin(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    if (!x) return 0;
    const double *wcol = cc_ldata_extra(d, "width");
    double wdef = l->params.width == l->params.width ? l->params.width
                                                     : cc_geom_resolution(&d->aes[CC_A_X]) * 0.9;
    double *xmin = cc_ldata_set_num(d, CC_A_XMIN), *xmax = cc_ldata_set_num(d, CC_A_XMAX);
    if (!xmin || !xmax) {
        snprintf(err, errsz, "out of memory in geom_violin");
        return -1;
    }
    x = cc_ldata_num(d, CC_A_X);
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

static void draw_violin(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    const double *xmin = cc_ldata_num(d, CC_A_XMIN), *xmax = cc_ldata_num(d, CC_A_XMAX);
    const double *vw = cc_ldata_extra(d, "violinwidth");
    if (!x || !y || !xmin || !xmax || !vw || d->n == 0) return;
    vrow *r = malloc((size_t)d->n * sizeof *r);
    double *xl = malloc((size_t)d->n * sizeof *xl), *xr = malloc((size_t)d->n * sizeof *xr);
    double *ys = malloc((size_t)d->n * sizeof *ys);
    if (!r || !xl || !xr || !ys) goto done;
    /* quantile lines (ggplot2 4.0): drawn when quantile_linetype is set
     * (not blank), or solid when draw_quantiles is given */
    const CcLayerArgs *pa = &l->params;
    const double *qcol = cc_ldata_extra(d, "quantile_y");
    const char *qlt = pa->quantile_linetype;
    if (!qlt && pa->draw_quantiles[0] > 0 && pa->draw_quantiles[0] <= 1) qlt = "solid";
    int draw_q = qcol && qlt && strcmp(qlt, "blank") != 0 && strcmp(qlt, "0") != 0;
    CcPath p;
    cc_path_init(&p);
    cc_dline dl = { 0 };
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
        cc_path_reset(&p);
        cc_dline_reset(&dl);
        for (int k = 0; k < m; k++) cc_dline_add(c, &dl, xl[k], ys[k]);
        for (int k = m - 1; k >= 0; k--) cc_dline_add(c, &dl, xr[k], ys[k]);
        cc_dline_close(c, &dl);
        cc_dline_to_path(&dl, &p);
        cc_path_close(&p);
        double alpha = cc_geom_alpha(d, l, r0);
        cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, r0), alpha);
        cc_rgba col = cc_geom_colour(d, l, r0);
        double lw = cc_lwd_px(c, cc_geom_linewidth(d, l, r0) * CC_PT);
        const char *lt = cc_geom_linetype(d, l, r0);
        if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
        if (col.a > 0 && lw > 0) { /* GeomPolygon: round joins */
            cc_stroke_style st = cc_stroke_style_default(lw);
            st.join = CC_JOIN_ROUND;
            st.cap = CC_CAP_BUTT;
            if (!lt || cc_stroke_set_linetype(&st, lt) != 1) cc_canvas_stroke_path(c->cv, &p, &st, col);
        }
        /* quantiles of the data: segments across the violin (alpha 1) */
        if (draw_q && ys[m - 1] > ys[0]) {
            cc_rgba qc = col;
            const char *qs = pa->quantile_colour ? pa->quantile_colour : pa->quantile_color;
            if (qs && cc_color_parse(qs, &qc) != 0) qc = col;
            double qlw = pa->quantile_linewidth == pa->quantile_linewidth
                             ? cc_lwd_px(c, pa->quantile_linewidth * CC_PT)
                             : lw;
            for (int i = 0; i < d->n; i++) {
                if (d->group[i] != g || !(qcol[i] == qcol[i])) continue;
                double yq = qcol[i];
                double a = approx_at(ys, xl, m, yq), b = approx_at(ys, xr, m, yq);
                if (!(qc.a > 0 && qlw > 0 && a == a && b == b)) continue;
                cc_dline_reset(&dl);
                cc_dline_add(c, &dl, a, yq);
                cc_dline_add(c, &dl, b, yq);
                cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, qc, qlw, qlt, 0);
            }
        }
    }
    cc_dline_free(&dl);
    cc_path_free(&p);
done:
    free(r);
    free(xl);
    free(xr);
    free(ys);
}

const cc_geom CC_GEOM_VIOLIN = {
    .name = "violin",
    .stat = &CC_STAT_YDENSITY,
    .position = &CC_POS_DODGE,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_violin,
    .draw = draw_violin,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "mix:0.2", .fill = "paper", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
    .orient = { .ok = 1 },
};
