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
static int same_style(const cy_ldata *d, const cy_layer *l, const int *rows, int m)
{
    cy_rgba c0 = cy_geom_colour(d, l, rows[0]);
    double w0 = cy_geom_linewidth(d, l, rows[0]), a0 = cy_geom_alpha(d, l, rows[0]);
    const char *t0 = cy_geom_linetype(d, l, rows[0]);
    for (int k = 1; k < m; k++) {
        cy_rgba c = cy_geom_colour(d, l, rows[k]);
        double w = cy_geom_linewidth(d, l, rows[k]), a = cy_geom_alpha(d, l, rows[k]);
        const char *t = cy_geom_linetype(d, l, rows[k]);
        if (c.r != c0.r || c.g != c0.g || c.b != c0.b || c.a != c0.a) return 0;
        if (w != w0 || !(a == a0 || (a != a && a0 != a0))) return 0;
        if ((t && t0 && strcmp(t, t0) != 0) || (!t != !t0)) return 0;
    }
    return 1;
}

static void draw_path(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y || d->n == 0) return;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    cy_dline dl = { 0 };
    if (!rows) goto done;
    int ends = cy_arrow_ends(l);
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) rows[m++] = i;
        if (m < 2) continue; /* a single observation draws nothing */
        if (same_style(d, l, rows, m)) {
            int r = rows[0];
            cy_dline_reset(&dl);
            for (int k = 0; k < m; k++) cy_dline_add(c, &dl, x[rows[k]], y[rows[k]]);
            cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, r), cy_geom_alpha(d, l, r));
            double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r) * CY_PT);
            cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw, cy_geom_linetype(d, l, r), 0);
            cy_draw_arrows(c, &l->params.arrow, ends, dl.x, dl.y, dl.n, col, cy_arrow_fill(d, l, r), lw,
                           cy_geom_linetype(d, l, r));
        } else {
            /* varying aesthetics: one segment per row, styled by its start;
             * only the group's first and last segments get arrow heads
             * (ggplot2's repair_segment_arrow()) */
            for (int k = 0; k + 1 < m; k++) {
                int r = rows[k];
                cy_dline_reset(&dl);
                cy_dline_add(c, &dl, x[r], y[r]);
                cy_dline_add(c, &dl, x[rows[k + 1]], y[rows[k + 1]]);
                cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, r), cy_geom_alpha(d, l, r));
                double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r) * CY_PT);
                cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw, cy_geom_linetype(d, l, r), 0);
                int e = (k == 0 ? ends & 1 : 0) | (k + 2 == m ? ends & 2 : 0);
                cy_draw_arrows(c, &l->params.arrow, e, dl.x, dl.y, dl.n, col, cy_arrow_fill(d, l, r), lw,
                               cy_geom_linetype(d, l, r));
            }
        }
    }
done:
    free(rows);
    cy_dline_free(&dl);
}

/* coord_3d(): each step of a group's path is a segment at its own depth,
 * styled by its first row, with round ends so the pieces join smoothly; an
 * NA row breaks the path. (Arrows are not drawn in 3D.) */
static void draw_path3d(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    if (d->n == 0) return;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    if (!rows) {
        c->prims->oom = 1;
        return;
    }
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) rows[m++] = i;
        double px = 0, py = 0, pd = 0;
        int have = 0;
        for (int k = 0; k < m; k++) {
            double x, y, depth;
            if (!cy_map3d(c, d, rows[k], &x, &y, &depth)) {
                have = 0;
                continue;
            }
            if (have) {
                int r = rows[k - 1];
                cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, r), cy_geom_alpha(d, l, r));
                double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r) * CY_PT);
                cy_prims_segment(c->prims, px, py, x, y, (pd + depth) / 2, col, lw, cy_geom_linetype(d, l, r), 1);
            }
            px = x, py = y, pd = depth, have = 1;
        }
    }
    free(rows);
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

static int setup_line(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    const double *x = cy_ldata_num(d, CY_A_X);
    if (!x || d->n < 2) return 0;
    line_rec *r = malloc((size_t)d->n * sizeof *r);
    int *idx = malloc((size_t)d->n * sizeof *idx);
    if (!r || !idx) goto oom;
    for (int i = 0; i < d->n; i++) r[i].row = i, r[i].group = d->group ? d->group[i] : 0, r[i].x = x[i];
    qsort(r, (size_t)d->n, sizeof *r, cmp_line);
    for (int i = 0; i < d->n; i++) idx[i] = r[i].row;
    cy_ldata sorted;
    if (cy_ldata_subset(&sorted, d, idx, d->n)) goto oom;
    cy_ldata_free(d);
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
    { .colour = "ink", .fill = "NA", .linetype = "solid", .size = NAN, .linewidth = 0.5,  \
      .alpha = NAN, .shape = NAN, .stroke = NAN }

const cy_geom CY_GEOM_PATH = {
    .name = "path",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw3d = draw_path3d,
    .draw_key = cy_draw_key_path,
    .def = PATH_DEFAULTS, .aes_used = CY_AES_USED_PATH,
};

/* GeomContour: GeomPath drawing stat_contour's isolines. */
const cy_geom CY_GEOM_CONTOUR = {
    .name = "contour",
    .stat = &CY_STAT_CONTOUR,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cy_draw_key_path,
    .def = { .colour = "accent", .fill = "NA", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_PATH,
};

/* GeomDensity2d: GeomPath drawing stat_density_2d's contours. */
const cy_geom CY_GEOM_DENSITY_2D = {
    .name = "density_2d",
    .stat = &CY_STAT_DENSITY_2D,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cy_draw_key_path,
    .def = { .colour = "accent", .fill = "NA", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_PATH,
};

const cy_geom CY_GEOM_LINE = {
    .name = "line",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .setup_data = setup_line,
    .draw = draw_path,
    .draw3d = draw_path3d,
    .draw_key = cy_draw_key_path,
    .def = PATH_DEFAULTS, .aes_used = CY_AES_USED_PATH,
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

static void draw_step(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y || d->n == 0) return;
    const char *dir = l->params.direction ? l->params.direction : "hv";
    int mid = strcmp(dir, "mid") == 0, vh = strcmp(dir, "vh") == 0;
    step_rec *r = malloc((size_t)d->n * sizeof *r);
    double *px = malloc((size_t)d->n * 2 * sizeof *px), *py = malloc((size_t)d->n * 2 * sizeof *py);
    cy_dline dl = { 0 };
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
        cy_dline_reset(&dl);
        for (int k = 0; k < m; k++) cy_dline_add(c, &dl, px[k], py[k]);
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, r0), cy_geom_alpha(d, l, r0));
        double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r0) * CY_PT);
        cy_draw_polyline(c->cv, dl.x, dl.y, dl.n, col, lw, cy_geom_linetype(d, l, r0), 0);
        cy_draw_arrows(c, &l->params.arrow, cy_arrow_ends(l), dl.x, dl.y, dl.n, col, cy_arrow_fill(d, l, r0), lw,
                       cy_geom_linetype(d, l, r0));
    }
done:
    free(r);
    free(px);
    free(py);
    cy_dline_free(&dl);
}

const cy_geom CY_GEOM_STEP = {
    .name = "step",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_step,
    .draw_key = cy_draw_key_path,
    .def = PATH_DEFAULTS,
    .aes_used = CY_AES_USED_PATH,
    .orient = { .ok = 1, .ambiguous = 1 },
};

/* geom_freqpoly: stat_bin counts joined by a path (pad = TRUE) */
const cy_geom CY_GEOM_FREQPOLY = {
    .name = "freqpoly",
    .stat = &CY_STAT_BIN,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_path,
    .draw_key = cy_draw_key_path,
    .def = PATH_DEFAULTS,
    .aes_used = CY_AES_USED_PATH,
    .orient = { .ok = 1, .ambiguous = 1 },
};
