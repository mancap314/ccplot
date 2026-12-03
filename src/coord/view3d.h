/*
 * coord_3d(): the viewing transform of 3D plots, as R's persp() documents
 * it and returns it (the 4 x 4 matrix trans3d() uses). Derived from that
 * documentation and from the matrices R returns, not from R's source.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_COORD_VIEW3D_H
#define CY_COORD_VIEW3D_H

/* coord_3d()'s settings (persp()'s parameters). */
typedef struct {
    double theta, phi;    /* azimuth and colatitude of the view, degrees */
    double r, d;          /* eye distance; perspective strength (> 1 weaker) */
    int scale;            /* 1: each axis fills the box; 0: common scale */
    double expand;        /* z expansion */
    double ltheta, lphi;  /* light direction, degrees */
    double shade;         /* NaN: no shading */
    int box, axes;        /* draw the box, the axes */
} cy_view3d_params;

/*
 * The transform for view ranges xr, yr, zr (data units, transformed by the
 * scales): row vector [x y z 1] times m gives homogeneous (X, Y, Z, W);
 * the projection is (X / W, Y / W), and W grows with the distance from the
 * eye.
 */
typedef struct {
    double m[4][4];
} cy_view3d;

void cy_view3d_init(cy_view3d *v, const cy_view3d_params *p, const double xr[2], const double yr[2],
                    const double zr[2]);

/* Projects a data point: (*px, *py) in projected units, *depth = W (larger
 * is farther). */
void cy_view3d_project(const cy_view3d *v, double x, double y, double z, double *px, double *py,
                       double *depth);

#endif /* CY_COORD_VIEW3D_H */
