/*
 * The 3D panel of coord_3d(): the view fitted into the panel, the box with
 * its back faces filled and gridded, and its front edges.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_LAYOUT_PANEL3D_H
#define CY_LAYOUT_PANEL3D_H

#include "coord/view3d.h"
#include "layout/gtable.h"
#include "raster/canvas.h"
#include "raster/text.h"
#include "scale/scale.h"
#include "theme/theme.h"

/* A view fitted into a device rectangle. */
typedef struct {
    cy_view3d v;
    double xr[2], yr[2], zr[2]; /* the box, transformed data units */
    double scale, cx, cy;       /* projected units to px, about the centre */
    double mx, my;              /* projected centre of the box */
    /* shading (persp()'s shade, ltheta, lphi): the box scaling of each
     * axis, the light direction in the box, the exponent (NaN: none) */
    double s[3], light[3], shade;
} cy_frame3d;

/* Fits the projected box into `area` (keeping its aspect), inset by `inset`
 * px on every side. */
void cy_frame3d_init(cy_frame3d *f, const cy_view3d_params *p, const double xr[2], const double yr[2],
                     const double zr[2], cy_box area, double inset);

/* Device position and depth (larger: farther) of a data point. */
void cy_frame3d_map(const cy_frame3d *f, double x, double y, double z, double *dx, double *dy,
                    double *depth);

/* The shade of a planar facet through 3 or 4 data points, as persp()
 * documents it: ((1 + d) / 2)^shade, d the cosine between the facet's
 * upward normal (in the scaled box, scale and expand included) and the
 * light; 1 without shading. */
double cy_frame3d_shade(const cy_frame3d *f, const double *x, const double *y, const double *z, int n);

/* Corner k of the box: bit 0 x high, bit 1 y high, bit 2 z high. */
void cy_frame3d_corner(const cy_frame3d *f, int k, double *x, double *y, double *z);

/* The 3 walls behind the data: of each pair of opposite faces (x low,
 * x high, y low, y high, z low, z high), the one farther from the eye. */
void cy_frame3d_back_faces(const cy_frame3d *f, int back[6]);

typedef struct {
    cy_rect_el panel_bg;
    cy_rect_el border;                 /* panel.border: outlines the back faces */
    cy_line_el grid_x, grid_y, grid_z; /* lines at the x, y and z breaks */
    cy_line_el edge;                   /* the front edges */
} cy_theme3d;

/* The back faces, filled and gridded at the breaks (drawn first). */
void cy_draw_box3d_back(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, const cy_breaks *xb,
                        const cy_breaks *yb, const cy_breaks *zb, double lw);

/* The edges between two front faces (drawn last, over the data). */
void cy_draw_box3d_front(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, double lw);

/* The axes' theme: text and title per axis (x, y, z), ticks and lines. */
typedef struct {
    cy_text_el text[3], title[3];
    cy_line_el ticks, line;
    double tick_len; /* px */
} cy_axes3d_theme;

/* Space the axes need around the box, px: ticks, the largest label and a
 * title line. */
double cy_axes3d_inset(cy_fontset *fs, const cy_axes3d_theme *t, const cy_breaks *const br[3],
                       const char *const titles[3], double pt);

/* The edges the axes run along: x and y on the front edges of the floor
 * wall (the ceiling when seen from below), z on the left vertical edge
 * between a wall and a visible face. edge[a] = the two corners. */
void cy_axes3d_edges(const cy_frame3d *f, int edge[3][2]);

/* Draws the axes: ticks pointing out of the box, tick labels justified
 * along their direction, titles along the edges. */
void cy_draw_axes3d(CyCanvas *cv, cy_fontset *fs, const cy_frame3d *f, const cy_axes3d_theme *t,
                    const cy_breaks *const br[3], const char *const titles[3], double pt, double lw);

#endif /* CY_LAYOUT_PANEL3D_H */
