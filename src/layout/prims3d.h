/*
 * Depth-sorted drawing for coord_3d(): geoms emit primitives (points,
 * segments, polygons) in device coordinates with a depth; after all
 * layers they are sorted far to near and drawn (the painter's algorithm).
 * Ties keep the layer order, then the order of emission, so the output is
 * the same every time, and in PNG, SVG and PDF alike.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_LAYOUT_PRIMS3D_H
#define CY_LAYOUT_PRIMS3D_H

#include "raster/canvas.h"

typedef enum { CY_PRIM_POINT, CY_PRIM_SEGMENT, CY_PRIM_POLYGON } cy_prim_kind;

typedef struct {
    cy_prim_kind kind;
    double depth;      /* larger: farther */
    int layer, seq;    /* tie-breaks: layer order, then emission order */
    int pt, npt;       /* its vertices: xy[2 * pt ...] */
    cy_rgba colour, fill;
    double lwd;        /* px: stroke width (points: their outline) */
    double size;       /* points: the glyph size, px */
    int shape;         /* points: R's pch */
    const char *linetype; /* NULL: solid; must outlive the drawing */
    int round_cap;     /* segments: round ends (pieces of a path join smoothly) */
} cy_prim;

typedef struct cy_prims {
    cy_prim *p;
    int n, cap;
    double *xy;
    int nxy, capxy;    /* in doubles */
    int layer;         /* the layer emitting now */
    int oom;
    int *order;        /* after cy_prims_sort(): the drawing order */
} cy_prims;

void cy_prims_init(cy_prims *s);
void cy_prims_free(cy_prims *s);

/* Emit primitives (device coordinates; depth from cy_frame3d_map). */
void cy_prims_point(cy_prims *s, double x, double y, double depth, int shape, double size, double lwd,
                    cy_rgba colour, cy_rgba fill);
void cy_prims_segment(cy_prims *s, double x0, double y0, double x1, double y1, double depth, cy_rgba colour,
                      double lwd, const char *linetype, int round_cap);
/* A closed polygon of n vertices xy[2n]: filled, then outlined when
 * colour and lwd are set. */
void cy_prims_polygon(cy_prims *s, const double *xy, int n, double depth, cy_rgba fill, cy_rgba colour,
                      double lwd, const char *linetype);

/* Sorts far to near (stable on layer, then emission). */
void cy_prims_sort(cy_prims *s);

/* Draws them in order. */
void cy_prims_draw(const cy_prims *s, CyCanvas *cv);

#endif /* CY_LAYOUT_PRIMS3D_H */
