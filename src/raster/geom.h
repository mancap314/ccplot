/*
 * Basic 2-D geometry for the raster core: points, rects, affine transforms.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_GEOM_H
#define CY_RASTER_GEOM_H

#include <math.h>

#define CY_PI 3.14159265358979323846

typedef struct { double x, y; } cy_pt;

/* Axis-aligned rectangle [x0,x1) x [y0,y1). */
typedef struct { double x0, y0, x1, y1; } cy_rect;

/* Affine transform: x' = a*x + c*y + e,  y' = b*x + d*y + f. */
typedef struct { double a, b, c, d, e, f; } cy_affine;

static inline cy_affine cy_affine_identity(void)
{
    cy_affine m = { 1, 0, 0, 1, 0, 0 };
    return m;
}

/* Returns m * n: apply n first, then m. */
static inline cy_affine cy_affine_mul(cy_affine m, cy_affine n)
{
    cy_affine r;
    r.a = m.a * n.a + m.c * n.b;
    r.b = m.b * n.a + m.d * n.b;
    r.c = m.a * n.c + m.c * n.d;
    r.d = m.b * n.c + m.d * n.d;
    r.e = m.a * n.e + m.c * n.f + m.e;
    r.f = m.b * n.e + m.d * n.f + m.f;
    return r;
}

static inline cy_affine cy_affine_translate(double tx, double ty)
{
    cy_affine m = { 1, 0, 0, 1, tx, ty };
    return m;
}

static inline cy_affine cy_affine_scale(double sx, double sy)
{
    cy_affine m = { sx, 0, 0, sy, 0, 0 };
    return m;
}

/* Rotation by `deg` degrees, counter-clockwise on screen (y axis points down),
 * matching R/grid's text angle convention. */
static inline cy_affine cy_affine_rotate_deg(double deg)
{
    double r = deg * CY_PI / 180.0, c = cos(r), s = sin(r);
    cy_affine m = { c, -s, s, c, 0, 0 };
    return m;
}

static inline cy_pt cy_affine_apply(cy_affine m, cy_pt p)
{
    cy_pt r = { m.a * p.x + m.c * p.y + m.e, m.b * p.x + m.d * p.y + m.f };
    return r;
}

/* Geometric-mean scale factor; converts user-space widths to device space. */
static inline double cy_affine_scale_factor(cy_affine m)
{
    return sqrt(fabs(m.a * m.d - m.b * m.c));
}

static inline cy_rect cy_rect_intersect(cy_rect a, cy_rect b)
{
    cy_rect r = { a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0,
                  a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
    if (r.x1 < r.x0) r.x1 = r.x0;
    if (r.y1 < r.y0) r.y1 = r.y0;
    return r;
}

static inline int cy_rect_empty(cy_rect r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }

#endif /* CY_RASTER_GEOM_H */
