/*
 * The 3D panel (see panel3d.h).
 * SPDX-License-Identifier: MIT
 */
#include "layout/panel3d.h"
#include "raster/stroke.h"

#include <math.h>
#include <string.h>

/* The faces' corners, ordered so that the right-hand rule gives the
 * outward normal: x low, x high, y low, y high, z low, z high. */
static const int FACE[6][4] = {
    { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 2, 3, 1 }, { 4, 5, 7, 6 },
};

void cy_frame3d_corner(const cy_frame3d *f, int k, double *x, double *y, double *z)
{
    *x = f->xr[k & 1];
    *y = f->yr[(k >> 1) & 1];
    *z = f->zr[(k >> 2) & 1];
}

static void project(const cy_frame3d *f, double x, double y, double z, double *X, double *Y, double *W)
{
    cy_view3d_project(&f->v, x, y, z, X, Y, W);
}

void cy_frame3d_init(cy_frame3d *f, const cy_view3d_params *p, const double xr[2], const double yr[2],
                     const double zr[2], cy_box area, double inset)
{
    memset(f, 0, sizeof *f);
    for (int k = 0; k < 2; k++) f->xr[k] = xr[k], f->yr[k] = yr[k], f->zr[k] = zr[k];
    cy_view3d_init(&f->v, p, xr, yr, zr);
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    for (int k = 0; k < 8; k++) {
        double x, y, z, X, Y, W;
        cy_frame3d_corner(f, k, &x, &y, &z);
        project(f, x, y, z, &X, &Y, &W);
        x0 = fmin(x0, X), x1 = fmax(x1, X), y0 = fmin(y0, Y), y1 = fmax(y1, Y);
    }
    double w = area.x1 - area.x0 - 2 * inset, h = area.y1 - area.y0 - 2 * inset;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    double sx = x1 > x0 ? w / (x1 - x0) : 1, sy = y1 > y0 ? h / (y1 - y0) : 1;
    f->scale = fmin(sx, sy);
    f->mx = (x0 + x1) / 2, f->my = (y0 + y1) / 2;
    f->cx = (area.x0 + area.x1) / 2, f->cy = (area.y0 + area.y1) / 2;
}

void cy_frame3d_map(const cy_frame3d *f, double x, double y, double z, double *dx, double *dy, double *depth)
{
    double X, Y, W;
    project(f, x, y, z, &X, &Y, &W);
    *dx = f->cx + (X - f->mx) * f->scale;
    *dy = f->cy - (Y - f->my) * f->scale; /* device y grows downwards */
    *depth = W;
}

void cy_frame3d_back_faces(const cy_frame3d *f, int back[6])
{
    /* For each axis, the face of the pair whose centre is farther from the
     * eye: three walls behind the data. (With persp()'s close eye, the eye
     * can sit between two opposite faces, and both then face away; the
     * nearer one would be a ceiling or a side wall in front of the view.) */
    double depth[6];
    for (int k = 0; k < 6; k++) {
        double x = 0, y = 0, z = 0;
        for (int j = 0; j < 4; j++) {
            double cx, cyy, cz;
            cy_frame3d_corner(f, FACE[k][j], &cx, &cyy, &cz);
            x += cx / 4, y += cyy / 4, z += cz / 4;
        }
        double X, Y;
        project(f, x, y, z, &X, &Y, &depth[k]);
    }
    for (int a = 0; a < 3; a++) {
        int far = depth[2 * a + 1] > depth[2 * a];
        back[2 * a] = !far;
        back[2 * a + 1] = far;
    }
}

static void line3d(CyCanvas *cv, const cy_frame3d *f, const cy_line_el *el, double lw, double x0, double y0,
                   double z0, double x1, double y1, double z1)
{
    double a, b, c, d, w;
    cy_frame3d_map(f, x0, y0, z0, &a, &b, &w);
    cy_frame3d_map(f, x1, y1, z1, &c, &d, &w);
    cy_draw_line_el(cv, el, lw, a, b, c, d);
}

/* Grid lines on face k at breaks `br` of axis `ax` (0 x, 1 y, 2 z). */
static void face_grid(CyCanvas *cv, const cy_frame3d *f, int k, int ax, const cy_breaks *br, const cy_line_el *el,
                      double lw)
{
    if (!br || el->blank) return;
    const double *r[3] = { f->xr, f->yr, f->zr };
    int fixed = k / 2;                     /* the axis the face is at an end of */
    int other = 3 - fixed - ax;            /* the axis the lines run along */
    double at = r[fixed][k & 1];
    for (int i = 0; i < br->n; i++) {
        double v = br->pos[i];
        if (v < fmin(r[ax][0], r[ax][1]) - 1e-9 || v > fmax(r[ax][0], r[ax][1]) + 1e-9) continue;
        double p0[3], p1[3];
        p0[fixed] = p1[fixed] = at;
        p0[ax] = p1[ax] = v;
        p0[other] = r[other][0], p1[other] = r[other][1];
        line3d(cv, f, el, lw, p0[0], p0[1], p0[2], p1[0], p1[1], p1[2]);
    }
}

void cy_draw_box3d_back(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, const cy_breaks *xb,
                        const cy_breaks *yb, const cy_breaks *zb, double lw)
{
    int back[6];
    cy_frame3d_back_faces(f, back);
    const cy_breaks *br[3] = { xb, yb, zb };
    const cy_line_el *gl[3] = { &t->grid_x, &t->grid_y, &t->grid_z };
    for (int k = 0; k < 6; k++) {
        if (!back[k]) continue;
        if (!t->panel_bg.blank) {
            CyPath p;
            cy_path_init(&p);
            for (int j = 0; j < 4; j++) {
                double x, y, z, dx, dy, w;
                cy_frame3d_corner(f, FACE[k][j], &x, &y, &z);
                cy_frame3d_map(f, x, y, z, &dx, &dy, &w);
                if (j == 0) cy_path_move_to(&p, dx, dy);
                else cy_path_line_to(&p, dx, dy);
            }
            cy_path_close(&p);
            if (t->panel_bg.fill.a > 0) cy_canvas_fill_path(cv, &p, CY_FILL_NONZERO, t->panel_bg.fill);
            if (t->panel_bg.colour.a > 0 && t->panel_bg.linewidth > 0) {
                cy_stroke_style st = cy_stroke_style_default(t->panel_bg.linewidth * lw);
                st.join = CY_JOIN_ROUND;
                if (cy_stroke_set_linetype(&st, t->panel_bg.linetype) != 1)
                    cy_canvas_stroke_path(cv, &p, &st, t->panel_bg.colour);
            }
            cy_path_free(&p);
        }
        for (int ax = 0; ax < 3; ax++)
            if (ax != k / 2) face_grid(cv, f, k, ax, br[ax], gl[ax], lw);
    }
    /* panel.border around each back face (theme_bw & co), over the grid */
    if (t->border.blank || t->border.colour.a <= 0 || !(t->border.linewidth > 0)) return;
    cy_line_el el = { 0, t->border.colour, t->border.linewidth, "", 0 };
    memcpy(el.linetype, t->border.linetype, sizeof el.linetype);
    for (int k = 0; k < 6; k++) {
        if (!back[k]) continue;
        for (int j = 0; j < 4; j++) {
            double x0, y0, z0, x1, y1, z1;
            cy_frame3d_corner(f, FACE[k][j], &x0, &y0, &z0);
            cy_frame3d_corner(f, FACE[k][(j + 1) % 4], &x1, &y1, &z1);
            line3d(cv, f, &el, lw, x0, y0, z0, x1, y1, z1);
        }
    }
}

void cy_draw_box3d_front(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, double lw)
{
    int back[6];
    cy_frame3d_back_faces(f, back);
    /* an edge joins corners a and b differing in one bit; it lies on the
     * two faces at the ends of the other two axes */
    for (int a = 0; a < 8; a++)
        for (int bit = 0; bit < 3; bit++) {
            int b = a | (1 << bit);
            if (b == a) continue;
            int front = 1;
            for (int ax = 0; ax < 3; ax++) {
                if (ax == bit) continue;
                int face = 2 * ax + ((a >> ax) & 1);
                front &= !back[face];
            }
            if (!front) continue;
            double x0, y0, z0, x1, y1, z1;
            cy_frame3d_corner(f, a, &x0, &y0, &z0);
            cy_frame3d_corner(f, b, &x1, &y1, &z1);
            line3d(cv, f, &t->edge, lw, x0, y0, z0, x1, y1, z1);
        }
}
