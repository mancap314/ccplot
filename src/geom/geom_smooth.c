/*
 * geom_smooth (ggplot2's GeomSmooth): a confidence ribbon without outline
 * and the fitted line, and draw_key_smooth.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int row, group;
    double x;
} smooth_rec;

static int cmp_smooth(const void *a, const void *b)
{
    const smooth_rec *p = a, *q = b;
    if (p->group != q->group) return p->group < q->group ? -1 : 1;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return p->row - q->row;
}

/* GeomLine$setup_data: rows ordered by group and x. */
static int setup_smooth(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    if (!x || d->n == 0) return 0;
    smooth_rec *r = malloc((size_t)d->n * sizeof *r);
    int *idx = malloc((size_t)d->n * sizeof *idx);
    cc_ldata sorted;
    if (!r || !idx) goto oom;
    for (int i = 0; i < d->n; i++) r[i].row = i, r[i].group = d->group ? d->group[i] : 0, r[i].x = x[i];
    qsort(r, (size_t)d->n, sizeof *r, cmp_smooth);
    for (int i = 0; i < d->n; i++) idx[i] = r[i].row;
    if (cc_ldata_subset(&sorted, d, idx, d->n)) goto oom;
    cc_ldata_free(d);
    *d = sorted;
    free(r);
    free(idx);
    return 0;
oom:
    free(r);
    free(idx);
    snprintf(err, errsz, "out of memory in geom_smooth");
    return -1;
}

static void draw_smooth(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
    if (!x || !y || d->n == 0) return;
    int ribbon = l->params.se && ymin && ymax;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    double *px = malloc((size_t)d->n * sizeof *px), *py = malloc((size_t)d->n * sizeof *py);
    if (!rows || !px || !py) goto done;
    CcPath p;
    cc_path_init(&p);
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g && isfinite(x[i]) && isfinite(y[i])) rows[m++] = i;
        if (m < 2) continue;
        int r0 = rows[0];
        if (ribbon) { /* the band: fill with alpha, no outline */
            cc_path_reset(&p);
            for (int k = 0; k < m; k++) {
                double X = cc_map_x(c, x[rows[k]]), Y = cc_map_y(c, ymax[rows[k]]);
                if (k == 0) cc_path_move_to(&p, X, Y);
                else cc_path_line_to(&p, X, Y);
            }
            for (int k = m - 1; k >= 0; k--)
                cc_path_line_to(&p, cc_map_x(c, x[rows[k]]), cc_map_y(c, ymin[rows[k]]));
            cc_path_close(&p);
            cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, r0), cc_geom_alpha(d, l, r0));
            if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
        }
        /* the line: no alpha */
        for (int k = 0; k < m; k++) px[k] = cc_map_x(c, x[rows[k]]), py[k] = cc_map_y(c, y[rows[k]]);
        cc_rgba col = cc_geom_colour(d, l, r0);
        double lw = cc_lwd_px(c, cc_geom_linewidth(d, l, r0) * CC_PT);
        if (col.a > 0 && lw > 0) cc_draw_polyline(c->cv, px, py, m, col, lw, cc_geom_linetype(d, l, r0), 0);
    }
    cc_path_free(&p);
done:
    free(rows);
    free(px);
    free(py);
}

/* draw_key_smooth: the band's fill (with alpha) over the whole key when
 * se is on, then the line as draw_key_path with alpha 1. */
static void draw_key_smooth(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1,
                            double y1)
{
    cc_rgba fill = cc_with_alpha(k->fill, k->alpha);
    if (k->se && fill.a > 0) {
        CcPath p;
        cc_path_init(&p);
        cc_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
        cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
        cc_path_free(&p);
    }
    cc_key_data line = *k;
    line.alpha = 1;
    cc_draw_key_path(c, &line, x0, y0, x1, y1);
}

const cc_geom CC_GEOM_SMOOTH = {
    .name = "smooth",
    .stat = &CC_STAT_SMOOTH,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_smooth,
    .draw = draw_smooth,
    .draw_key = draw_key_smooth,
    .def = { .colour = "#3366FF", .fill = "grey60", .linetype = "solid", .size = NAN,
             .linewidth = 1, .alpha = 0.4, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
    .orient = { .ok = 1, .ambiguous = 1 },
};
