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
    cc_dline dl = { 0 };
    if (!rows) goto done;
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) rows[m++] = i;
        if (m < 2) continue; /* a single observation draws nothing */
        if (same_style(d, l, rows, m)) {
            int r = rows[0];
            cc_dline_reset(&dl);
            for (int k = 0; k < m; k++) cc_dline_add(c, &dl, x[rows[k]], y[rows[k]]);
            cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, r), cc_geom_alpha(d, l, r));
            cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, cc_lwd_px(c, cc_geom_linewidth(d, l, r) * CC_PT),
                             cc_geom_linetype(d, l, r), 0);
        } else {
            /* varying aesthetics: one segment per row, styled by its start */
            for (int k = 0; k + 1 < m; k++) {
                int r = rows[k];
                cc_dline_reset(&dl);
                cc_dline_add(c, &dl, x[r], y[r]);
                cc_dline_add(c, &dl, x[rows[k + 1]], y[rows[k + 1]]);
                cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, r), cc_geom_alpha(d, l, r));
                cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, col,
                                 cc_lwd_px(c, cc_geom_linewidth(d, l, r) * CC_PT),
                                 cc_geom_linetype(d, l, r), 0);
            }
        }
    }
done:
    free(rows);
    cc_dline_free(&dl);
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

/* GeomContour: GeomPath drawing stat_contour's isolines. */
const cc_geom CC_GEOM_CONTOUR = {
    .name = "contour",
    .stat = &CC_STAT_CONTOUR,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cc_draw_key_path,
    .def = { .colour = "#3366FF", .fill = "NA", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_PATH,
};

/* GeomDensity2d: GeomPath drawing stat_density_2d's contours. */
const cc_geom CC_GEOM_DENSITY_2D = {
    .name = "density_2d",
    .stat = &CC_STAT_DENSITY_2D,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cc_draw_key_path,
    .def = { .colour = "#3366FF", .fill = "NA", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_PATH,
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
    .orient = { .ok = 1, .ambiguous = 1 },
};

/* ------------------------------------------------------------------------ */
/* geom_step (ggplot2's GeomStep and stairstep())                            */
/* ------------------------------------------------------------------------ */

typedef struct {
    int row;
    double x;
} step_rec;

static int cmp_step(const void *a, const void *b)
{
    const step_rec *p = a, *q = b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return p->row - q->row;
}

static void draw_step(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y || d->n == 0) return;
    const char *dir = l->params.direction ? l->params.direction : "hv";
    int mid = strcmp(dir, "mid") == 0, vh = strcmp(dir, "vh") == 0;
    step_rec *r = malloc((size_t)d->n * sizeof *r);
    double *px = malloc((size_t)d->n * 2 * sizeof *px), *py = malloc((size_t)d->n * 2 * sizeof *py);
    cc_dline dl = { 0 };
    if (!r || !px || !py) goto done;
    for (int g = 0; g < d->ngroups; g++) {
        int n = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) r[n].row = i, r[n].x = x[i], n++;
        if (n < 2) continue; /* stairstep() drops single rows */
        qsort(r, (size_t)n, sizeof *r, cmp_step);
        int m = 0;
#define X_(k) x[r[k].row] /* data units, mapped below */
#define Y_(k) y[r[k].row]
        if (mid) { /* x: first, midpoints (each twice), last; y: each twice */
            px[m] = X_(0), py[m] = Y_(0), m++;
            for (int k = 0; k + 1 < n; k++) {
                double xm = x[r[k].row] + (x[r[k + 1].row] - x[r[k].row]) / 2;
                px[m] = xm, py[m] = Y_(k), m++;
                px[m] = xm, py[m] = Y_(k + 1), m++;
            }
            px[m] = X_(n - 1), py[m] = Y_(n - 1), m++;
        } else {
            for (int k = 0; k < n; k++) {
                if (k > 0) { /* the corner */
                    px[m] = vh ? X_(k - 1) : X_(k);
                    py[m] = vh ? Y_(k) : Y_(k - 1);
                    m++;
                }
                px[m] = X_(k), py[m] = Y_(k), m++;
            }
        }
#undef X_
#undef Y_
        int r0 = r[0].row;
        cc_dline_reset(&dl);
        for (int k = 0; k < m; k++) cc_dline_add(c, &dl, px[k], py[k]);
        cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, r0), cc_geom_alpha(d, l, r0));
        cc_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, cc_lwd_px(c, cc_geom_linewidth(d, l, r0) * CC_PT),
                         cc_geom_linetype(d, l, r0), 0);
    }
done:
    free(r);
    free(px);
    free(py);
    cc_dline_free(&dl);
}

const cc_geom CC_GEOM_STEP = {
    .name = "step",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_step,
    .draw_key = cc_draw_key_path,
    .def = PATH_DEFAULTS,
    .aes_used = CC_AES_USED_PATH,
    .orient = { .ok = 1, .ambiguous = 1 },
};

/* geom_freqpoly: stat_bin counts joined by a path (pad = TRUE) */
const cc_geom CC_GEOM_FREQPOLY = {
    .name = "freqpoly",
    .stat = &CC_STAT_BIN,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cc_draw_key_path,
    .def = PATH_DEFAULTS,
    .aes_used = CC_AES_USED_PATH,
    .orient = { .ok = 1, .ambiguous = 1 },
};
