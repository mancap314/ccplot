/*
 * geom_surface (beyond ggplot2): a surface from gridded x, y and z, one row
 * per grid point, drawn as quads between neighbouring points. Under
 * coord_3d() the quads are depth-sorted polygons; elsewhere they draw as a
 * flat map of the cells. A cell's fill is the mean of its four corners'
 * fills (from the fill scale, e.g. mapped to z, or a constant); its edges
 * (.colour, .linewidth) make the wireframe, and .fill = "NA" leaves the
 * wireframe alone.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The grid: sorted distinct x and y, and the row at each node (-1: none). */
typedef struct {
    double *xs, *ys;
    int nx, ny;
    int *row; /* [iy * nx + ix] */
} grid_t;

static int cmp_dbl(const void *a, const void *b)
{
    double p = *(const double *)a, q = *(const double *)b;
    return (p > q) - (p < q);
}

static int uniq(double *v, int n)
{
    qsort(v, (size_t)n, sizeof *v, cmp_dbl);
    int m = 0;
    for (int i = 0; i < n; i++)
        if (m == 0 || v[i] != v[m - 1]) v[m++] = v[i];
    return m;
}

static int find(const double *v, int n, double x)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (v[mid] < x) lo = mid + 1;
        else if (v[mid] > x) hi = mid - 1;
        else return mid;
    }
    return -1;
}

static void grid_free(grid_t *g)
{
    free(g->xs), free(g->ys), free(g->row);
    memset(g, 0, sizeof *g);
}

/* 0, or -1 when out of memory. Rows with NA x or y are left out. */
static int grid_build(grid_t *g, const cy_ldata *d)
{
    memset(g, 0, sizeof *g);
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y || d->n == 0) return 0;
    g->xs = malloc((size_t)d->n * sizeof *g->xs);
    g->ys = malloc((size_t)d->n * sizeof *g->ys);
    if (!g->xs || !g->ys) goto oom;
    int n = 0;
    for (int i = 0; i < d->n; i++)
        if (x[i] == x[i] && y[i] == y[i]) g->xs[n] = x[i], g->ys[n] = y[i], n++;
    g->nx = uniq(g->xs, n);
    g->ny = uniq(g->ys, n);
    if (g->nx == 0 || g->ny == 0) return 0;
    g->row = malloc((size_t)g->nx * (size_t)g->ny * sizeof *g->row);
    if (!g->row) goto oom;
    for (int k = 0; k < g->nx * g->ny; k++) g->row[k] = -1;
    for (int i = 0; i < d->n; i++) {
        if (!(x[i] == x[i]) || !(y[i] == y[i])) continue;
        int ix = find(g->xs, g->nx, x[i]), iy = find(g->ys, g->ny, y[i]);
        if (ix >= 0 && iy >= 0) g->row[iy * g->nx + ix] = i; /* a repeated node: the last row */
    }
    return 0;
oom:
    grid_free(g);
    return -1;
}

/* The cell (ix, iy): its four rows (corners counter-clockwise from
 * (x0, y0)), or 0 if a node is missing. */
static int cell(const grid_t *g, int ix, int iy, int r[4])
{
    r[0] = g->row[iy * g->nx + ix];
    r[1] = g->row[iy * g->nx + ix + 1];
    r[2] = g->row[(iy + 1) * g->nx + ix + 1];
    r[3] = g->row[(iy + 1) * g->nx + ix];
    return r[0] >= 0 && r[1] >= 0 && r[2] >= 0 && r[3] >= 0;
}

/* The mean of the corners' fills, with alpha. */
static cy_rgba cell_fill(const cy_ldata *d, const cy_layer *l, const int r[4])
{
    cy_rgba m = { 0, 0, 0, 0 };
    for (int k = 0; k < 4; k++) {
        cy_rgba f = cy_with_alpha(cy_geom_fill(d, l, r[k]), cy_geom_alpha(d, l, r[k]));
        m.r += f.r / 4, m.g += f.g / 4, m.b += f.b / 4, m.a += f.a / 4;
    }
    return m;
}

static void draw_surface3d(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y), *z = cy_ldata_num(d, CY_A_Z);
    if (!x || !y || !z) return;
    grid_t g;
    if (grid_build(&g, d)) {
        c->prims->oom = 1;
        return;
    }
    for (int iy = 0; iy + 1 < g.ny; iy++)
        for (int ix = 0; ix + 1 < g.nx; ix++) {
            int r[4];
            if (!cell(&g, ix, iy, r)) continue;
            double xy[8], depth = 0;
            int ok = 1;
            for (int k = 0; k < 4 && ok; k++) {
                double w;
                ok = cy_map3d(c, d, r[k], &xy[2 * k], &xy[2 * k + 1], &w);
                depth += w / 4;
            }
            if (!ok) continue; /* an NA z: a hole */
            cy_rgba fill = cell_fill(d, l, r);
            /* coord_3d(.shade): Lambert shading of the fill (persp()'s) */
            double cx[4] = { x[r[0]], x[r[1]], x[r[2]], x[r[3]] }, cyy[4] = { y[r[0]], y[r[1]], y[r[2]], y[r[3]] };
            double cz[4] = { z[r[0]], z[r[1]], z[r[2]], z[r[3]] };
            double sh = cy_frame3d_shade(c->f3, cx, cyy, cz, 4);
            fill.r *= (float)sh, fill.g *= (float)sh, fill.b *= (float)sh;
            cy_rgba col = cy_geom_colour(d, l, r[0]);
            double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r[0]) * CY_PT);
            cy_prims_polygon(c->prims, xy, 4, depth, fill, col, lw, cy_geom_linetype(d, l, r[0]));
        }
    grid_free(&g);
}

/* Without coord_3d(): the cells as a flat map */
static void draw_surface(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    grid_t g;
    if (grid_build(&g, d)) return;
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    cy_dline dl = { 0 };
    CyPath p;
    cy_path_init(&p);
    for (int iy = 0; iy + 1 < g.ny; iy++)
        for (int ix = 0; ix + 1 < g.nx; ix++) {
            int r[4];
            if (!cell(&g, ix, iy, r)) continue;
            cy_dline_reset(&dl);
            for (int k = 0; k < 4; k++) cy_dline_add(c, &dl, x[r[k]], y[r[k]]);
            cy_dline_close(c, &dl);
            cy_path_reset(&p);
            cy_dline_to_path(&dl, &p);
            cy_path_close(&p);
            cy_rgba fill = cell_fill(d, l, r);
            if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
            cy_rgba col = cy_geom_colour(d, l, r[0]);
            double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r[0]) * CY_PT);
            if (col.a <= 0 && fill.a >= 1) { /* no edges: close the seams between cells */
                col = fill;
                lw = 0.75;
            }
            if (col.a > 0 && lw > 0) {
                cy_stroke_style st = cy_stroke_style_default(lw);
                st.join = CY_JOIN_ROUND;
                const char *lt = cy_geom_linetype(d, l, r[0]);
                if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, &p, &st, col);
            }
        }
    cy_path_free(&p);
    cy_dline_free(&dl);
    grid_free(&g);
}

const cy_geom CY_GEOM_SURFACE = {
    .name = "surface",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y, CY_A_Z },
    .nrequired = 3,
    .draw = draw_surface,
    .draw3d = draw_surface3d,
    .draw_key = cy_draw_key_polygon,
    .def = { .colour = "ink", .fill = "white", .linetype = "solid", .size = NAN,
             .linewidth = 0.25, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_RECT,
};
