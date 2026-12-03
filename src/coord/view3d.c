/*
 * coord_3d()'s viewing transform (see view3d.h).
 * SPDX-License-Identifier: MIT
 */
#include "coord/view3d.h"

#include <math.h>
#include <string.h>

void cy_view3d_init(cy_view3d *v, const cy_view3d_params *p, const double xr[2], const double yr[2],
                    const double zr[2])
{
    const double deg = 3.14159265358979323846 / 180;
    /* 1. into the box [-1, 1]^3: each axis by its own range, or all by the
     * largest one; z also by expand */
    double lo[3] = { xr[0], yr[0], zr[0] }, hi[3] = { xr[1], yr[1], zr[1] }, s[3], c[3];
    double big = 0;
    for (int k = 0; k < 3; k++) {
        double w = hi[k] - lo[k];
        if (!(w > 0)) w = 1; /* a flat axis: unit range */
        s[k] = 2 / w;
        c[k] = (lo[k] + hi[k]) / 2;
        if (w > big) big = w;
    }
    if (!p->scale)
        for (int k = 0; k < 3; k++) s[k] = 2 / big;
    s[2] *= p->expand;
    /* 2. rotation: the screen axes X, Y and the depth Zc of a box point */
    double st = sin(p->theta * deg), ct = cos(p->theta * deg);
    double sp = sin(p->phi * deg), cp = cos(p->phi * deg);
    double R[3][3] = {
        /* rows: x', y', z'; columns: X, Y, Zc */
        { ct, -st * sp, st * cp },
        { st, ct * sp, -ct * cp },
        { 0, cp, sp },
    };
    /* 3. the eye at r from the centre; perspective with strength d:
     * Z = Zc - r - d, W = 1 - Z / d */
    memset(v, 0, sizeof *v);
    double t[3] = { 0, 0, 0 };
    for (int k = 0; k < 3; k++)
        for (int j = 0; j < 3; j++) {
            v->m[k][j] = s[k] * R[k][j];
            t[j] -= s[k] * c[k] * R[k][j];
        }
    v->m[3][0] = t[0], v->m[3][1] = t[1], v->m[3][2] = t[2] - p->r - p->d;
    for (int k = 0; k < 3; k++) v->m[k][3] = -v->m[k][2] / p->d;
    v->m[3][3] = 1 - v->m[3][2] / p->d;
}

void cy_view3d_project(const cy_view3d *v, double x, double y, double z, double *px, double *py,
                       double *depth)
{
    double h[4];
    for (int j = 0; j < 4; j++) h[j] = x * v->m[0][j] + y * v->m[1][j] + z * v->m[2][j] + v->m[3][j];
    *px = h[0] / h[3];
    *py = h[1] / h[3];
    *depth = h[3];
}
