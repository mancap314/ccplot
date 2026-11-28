/*
 * Basic 2-D geometry for the raster core: points, rects, affine transforms.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RASTER_GEOM_H
#define CC_RASTER_GEOM_H

#include <math.h>

#define CC_PI 3.14159265358979323846

typedef struct { double x, y; } cc_pt;

/* Axis-aligned rectangle [x0,x1) x [y0,y1). */
typedef struct { double x0, y0, x1, y1; } cc_rect;

/* Affine transform: x' = a*x + c*y + e,  y' = b*x + d*y + f. */
typedef struct { double a, b, c, d, e, f; } cc_affine;

static inline cc_affine cc_affine_identity(void)
{
    cc_affine m = { 1, 0, 0, 1, 0, 0 };
    return m;
}

/* Returns m * n: apply n first, then m. */
static inline cc_affine cc_affine_mul(cc_affine m, cc_affine n)
{
    cc_affine r;
    r.a = m.a * n.a + m.c * n.b;
    r.b = m.b * n.a + m.d * n.b;
    r.c = m.a * n.c + m.c * n.d;
    r.d = m.b * n.c + m.d * n.d;
    r.e = m.a * n.e + m.c * n.f + m.e;
    r.f = m.b * n.e + m.d * n.f + m.f;
    return r;
}

static inline cc_affine cc_affine_translate(double tx, double ty)
{
    cc_affine m = { 1, 0, 0, 1, tx, ty };
    return m;
}

static inline cc_affine cc_affine_scale(double sx, double sy)
{
    cc_affine m = { sx, 0, 0, sy, 0, 0 };
    return m;
}

/* Rotation by `deg` degrees, counter-clockwise on screen (y axis points down),
 * matching R/grid's text angle convention. */
static inline cc_affine cc_affine_rotate_deg(double deg)
{
    double r = deg * CC_PI / 180.0, c = cos(r), s = sin(r);
    cc_affine m = { c, -s, s, c, 0, 0 };
    return m;
}

static inline cc_pt cc_affine_apply(cc_affine m, cc_pt p)
{
    cc_pt r = { m.a * p.x + m.c * p.y + m.e, m.b * p.x + m.d * p.y + m.f };
    return r;
}

/* Geometric-mean scale factor; converts user-space widths to device space. */
static inline double cc_affine_scale_factor(cc_affine m)
{
    return sqrt(fabs(m.a * m.d - m.b * m.c));
}

static inline cc_rect cc_rect_intersect(cc_rect a, cc_rect b)
{
    cc_rect r = { a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0,
                  a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
    if (r.x1 < r.x0) r.x1 = r.x0;
    if (r.y1 < r.y0) r.y1 = r.y0;
    return r;
}

static inline int cc_rect_empty(cc_rect r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }

#endif /* CC_RASTER_GEOM_H */
