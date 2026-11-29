/*
 * geom_path / geom_line (ggplot2's GeomPath, GeomLine).
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Same colour, width and line type in every row? */
static int same_style(const cc_ldata *d, const cc_layer *l, const int *rows, int m)
{
    cc_rgba c0 = cc_geom_colour(d, l, rows[0]);
    double w0 = cc_geom_linewidth(d, l, rows[0]), a0 = cc_geom_alpha(d, l, rows[0]);
    const char *t0 = cc_geom_linetype(d, l, rows[0]);
    for (int k = 1; k < m; k++) {
        cc_rgba c = cc_geom_colour(d, l, rows[k]);
        double w = cc_geom_linewidth(d, l, rows[k]), a = cc_geom_alpha(d, l, rows[k]);
        const char *t = cc_geom_linetype(d, l, rows[k]);
        if (c.r != c0.r || c.g != c0.g || c.b != c0.b || c.a != c0.a) return 0;
        if (w != w0 || !(a == a0 || (a != a && a0 != a0))) return 0;
        if ((t && t0 && strcmp(t, t0) != 0) || (!t != !t0)) return 0;
    }
    return 1;
}

static void draw_path(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y || d->n == 0) return;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    double *px = malloc((size_t)d->n * sizeof *px), *py = malloc((size_t)d->n * sizeof *py);
    if (!rows || !px || !py) goto done;
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) rows[m++] = i;
        if (m < 2) continue; /* a single observation draws nothing */
        for (int k = 0; k < m; k++) {
            px[k] = x[rows[k]] == x[rows[k]] ? cc_map_x(c, x[rows[k]]) : NAN;
            py[k] = y[rows[k]] == y[rows[k]] ? cc_map_y(c, y[rows[k]]) : NAN;
        }
        if (same_style(d, l, rows, m)) {
            int r = rows[0];
            cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, r), cc_geom_alpha(d, l, r));
            cc_draw_polyline(c->cv, px, py, m, col, cc_lwd_px(c, cc_geom_linewidth(d, l, r) * CC_PT),
                             cc_geom_linetype(d, l, r), 0);
        } else {
            /* varying aesthetics: one segment per row, styled by its start */
            for (int k = 0; k + 1 < m; k++) {
                int r = rows[k];
                cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, r), cc_geom_alpha(d, l, r));
                cc_draw_polyline(c->cv, px + k, py + k, 2, col,
                                 cc_lwd_px(c, cc_geom_linewidth(d, l, r) * CC_PT),
                                 cc_geom_linetype(d, l, r), 0);
            }
        }
    }
done:
    free(rows);
    free(px);
    free(py);
}

/* Orders rows by group, then x (stable), as GeomLine$setup_data does. */
typedef struct {
    int row, group;
    double x;
} line_rec;

static int cmp_line(const void *a, const void *b)
{
    const line_rec *p = a, *q = b;
    if (p->group != q->group) return p->group < q->group ? -1 : 1;
    if (p->x != q->x) {
        if (p->x != p->x) return 1; /* NA last */
        if (q->x != q->x) return -1;
        return p->x < q->x ? -1 : 1;
    }
    return p->row - q->row;
}

static int setup_line(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    if (!x || d->n < 2) return 0;
    line_rec *r = malloc((size_t)d->n * sizeof *r);
    int *idx = malloc((size_t)d->n * sizeof *idx);
    if (!r || !idx) goto oom;
    for (int i = 0; i < d->n; i++) r[i].row = i, r[i].group = d->group ? d->group[i] : 0, r[i].x = x[i];
    qsort(r, (size_t)d->n, sizeof *r, cmp_line);
    for (int i = 0; i < d->n; i++) idx[i] = r[i].row;
    cc_ldata sorted;
    if (cc_ldata_subset(&sorted, d, idx, d->n)) goto oom;
    cc_ldata_free(d);
    *d = sorted;
    free(r);
    free(idx);
    return 0;
oom:
    free(r);
    free(idx);
    snprintf(err, errsz, "out of memory in geom_line");
    return -1;
}

#define PATH_DEFAULTS                                                                         \
    { .colour = "black", .fill = "NA", .linetype = "solid", .size = NAN, .linewidth = 0.5,  \
      .alpha = NAN, .shape = NAN, .stroke = NAN }

const cc_geom CC_GEOM_PATH = {
    .name = "path",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cc_draw_key_path,
    .def = PATH_DEFAULTS, .aes_used = CC_AES_USED_PATH,
};

const cc_geom CC_GEOM_LINE = {
    .name = "line",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_line,
    .draw = draw_path,
    .draw_key = cc_draw_key_path,
    .def = PATH_DEFAULTS, .aes_used = CC_AES_USED_PATH,
};
