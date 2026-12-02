/*
 * The viridis family of colour maps (viridisLite::viridis(), MIT): magma
 * (A), inferno (B), plasma (C), viridis (D), cividis (E), rocket (F), mako
 * (G) and turbo (H).
 *
 * A palette of n colours samples the option's 256-colour map, given as
 * 8-bit sRGB colours, at n equally spaced positions from `begin` to `end`
 * (swapped for direction -1). Between map colours the three CIE Lab
 * coordinates (D65 white) are each interpolated by a cubic spline with the
 * end conditions of Forsythe, Malcolm and Moler (Computer Methods for
 * Mathematical Computations, 1977): at each end the spline's third
 * derivative equals that of the cubic through the four nearest points.
 * Results are clamped to the sRGB gamut, kept to 5 decimals (as R's colour
 * conversion returns them) and rounded to 8 bits.
 * SPDX-License-Identifier: MIT
 */
#include "scale/palettes.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "scale/viridis_table.inc"

#define K 256

/*
 * sRGB (IEC 61966-2-1) <-> CIE XYZ <-> CIE L*a*b*. The RGB -> XYZ matrix is
 * derived from the sRGB primaries' chromaticities (0.64, 0.33), (0.30,
 * 0.60), (0.15, 0.06) and the D65 white (0.3127, 0.3290), which is also the
 * Lab reference white.
 */
typedef struct {
    double M[3][3], MI[3][3], W[3]; /* RGB -> XYZ, its inverse, the white */
} colour_space;

static void invert3(double a[3][3], double out[3][3])
{
    double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                 a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            int r0 = (j + 1) % 3, r1 = (j + 2) % 3, c0 = (i + 1) % 3, c1 = (i + 2) % 3;
            out[i][j] = (a[r0][c0] * a[r1][c1] - a[r0][c1] * a[r1][c0]) / det;
        }
}

static void init_matrices(colour_space *cs)
{
    const double prim[3][2] = { { 0.64, 0.33 }, { 0.30, 0.60 }, { 0.15, 0.06 } }, wx = 0.3127, wy = 0.3290;
    double *W = cs->W;
    W[0] = wx / wy, W[1] = 1, W[2] = (1 - wx - wy) / wy;
    double P[3][3], PI[3][3];
    for (int c = 0; c < 3; c++) { /* columns: XYZ of each primary with Y = 1 */
        P[0][c] = prim[c][0] / prim[c][1];
        P[1][c] = 1;
        P[2][c] = (1 - prim[c][0] - prim[c][1]) / prim[c][1];
    }
    invert3(P, PI);
    for (int r = 0; r < 3; r++) { /* scale each primary so that white = sum */
        double sc = PI[r][0] * W[0] + PI[r][1] * W[1] + PI[r][2] * W[2];
        for (int q = 0; q < 3; q++) cs->M[q][r] = P[q][r] * sc;
    }
    invert3(cs->M, cs->MI);
}

static double srgb_to_linear(double c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
static double linear_to_srgb(double c) { return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1 / 2.4) - 0.055; }

static double lab_f(double t)
{
    const double d = 6.0 / 29;
    return t > d * d * d ? cbrt(t) : t / (3 * d * d) + 4.0 / 29;
}

static double lab_finv(double t)
{
    const double d = 6.0 / 29;
    return t > d ? t * t * t : 3 * d * d * (t - 4.0 / 29);
}

static void to_lab(const colour_space *cs, const double rgb[3], double lab[3])
{
    const double(*M)[3] = cs->M, *W = cs->W;
    double lin[3], xyz[3];
    for (int c = 0; c < 3; c++) lin[c] = srgb_to_linear(rgb[c]);
    for (int r = 0; r < 3; r++) xyz[r] = M[r][0] * lin[0] + M[r][1] * lin[1] + M[r][2] * lin[2];
    double fx = lab_f(xyz[0] / W[0]), fy = lab_f(xyz[1] / W[1]), fz = lab_f(xyz[2] / W[2]);
    lab[0] = 116 * fy - 16;
    lab[1] = 500 * (fx - fy);
    lab[2] = 200 * (fy - fz);
}

static void from_lab(const colour_space *cs, const double lab[3], double rgb[3])
{
    const double(*MI)[3] = cs->MI, *W = cs->W;
    double fy = (lab[0] + 16) / 116, fx = fy + lab[1] / 500, fz = fy - lab[2] / 200;
    double xyz[3] = { W[0] * lab_finv(fx), W[1] * lab_finv(fy), W[2] * lab_finv(fz) };
    for (int r = 0; r < 3; r++)
        rgb[r] = linear_to_srgb(MI[r][0] * xyz[0] + MI[r][1] * xyz[1] + MI[r][2] * xyz[2]);
}

/*
 * Second derivatives m[0..k-1] of the FMM spline through y[0..k-1] at unit
 * spacing: m[i-1] + 4 m[i] + m[i+1] = 6 (y[i+1] - 2 y[i] + y[i-1]) inside,
 * and m[1] - m[0] (resp. m[k-1] - m[k-2]) equal to the third difference of
 * the first (resp. last) four points. The end rows are folded into their
 * neighbours and the tridiagonal system is solved by elimination.
 */
static void fmm_second_derivatives(const double *y, int k, double *m)
{
    double d0 = y[3] - 3 * y[2] + 3 * y[1] - y[0];
    double d1 = y[k - 1] - 3 * y[k - 2] + 3 * y[k - 3] - y[k - 4];
    int n = k - 2; /* unknowns m[1..k-2] */
    double *diag = malloc((size_t)n * sizeof *diag), *rhs = malloc((size_t)n * sizeof *rhs);
    if (!diag || !rhs) {
        free(diag), free(rhs);
        memset(m, 0, (size_t)k * sizeof *m);
        return;
    }
    for (int i = 0; i < n; i++) {
        diag[i] = 4;
        rhs[i] = 6 * (y[i + 2] - 2 * y[i + 1] + y[i]);
    }
    /* m[0] = m[1] - d0 and m[k-1] = m[k-2] + d1 */
    diag[0] += 1, rhs[0] += d0;
    diag[n - 1] += 1, rhs[n - 1] -= d1;
    for (int i = 1; i < n; i++) { /* forward elimination, off-diagonals 1 */
        double f = 1 / diag[i - 1];
        diag[i] -= f;
        rhs[i] -= f * rhs[i - 1];
    }
    m[n] = rhs[n - 1] / diag[n - 1];
    for (int i = n - 2; i >= 0; i--) m[i + 1] = (rhs[i] - m[i + 2]) / diag[i];
    m[0] = m[1] - d0;
    m[k - 1] = m[k - 2] + d1;
    free(diag);
    free(rhs);
}

static double spline_at(const double *y, const double *m, int k, double s)
{
    int i = (int)floor(s);
    if (i < 0) i = 0;
    if (i > k - 2) i = k - 2;
    double t = s - i, u = 1 - t;
    /* cubic with values y[i], y[i+1] and second derivatives m[i], m[i+1] */
    return u * y[i] + t * y[i + 1] + ((u * u * u - u) * m[i] + (t * t * t - t) * m[i + 1]) / 6;
}

int cy_viridis_option(const char *name)
{
    static const char *const names[8] = { "magma", "inferno", "plasma", "viridis",
                                          "cividis", "rocket", "mako", "turbo" };
    if (!name) return 3;
    if (name[0] && !name[1]) {
        if (name[0] >= 'A' && name[0] <= 'H') return name[0] - 'A';
        if (name[0] >= 'a' && name[0] <= 'h') return name[0] - 'a';
    }
    for (int i = 0; i < 8; i++)
        if (!strcmp(name, names[i])) return i;
    return -1;
}

int cy_viridis_colours(int option, int n, double begin, double end, int direction, cy_rgba *out)
{
    if (option < 0 || option > 7 || n <= 0) return 0;
    if (direction == -1) {
        double t = begin;
        begin = end, end = t;
    }
    colour_space cs; /* recomputed per call: no shared state (cheap) */
    init_matrices(&cs);
    double lab[3][K], m[3][K];
    for (int j = 0; j < K; j++) {
        double rgb[3], l[3];
        for (int c = 0; c < 3; c++) /* the map as 8-bit colours */
            rgb[c] = floor(255 * VIRIDIS_MAP[option][j][c] + 0.5) / 255;
        to_lab(&cs, rgb, l);
        for (int c = 0; c < 3; c++) lab[c][j] = l[c];
    }
    for (int c = 0; c < 3; c++) fmm_second_derivatives(lab[c], K, m[c]);
    for (int i = 0; i < n; i++) {
        double pos = n > 1 ? begin + i * ((end - begin) / (n - 1)) : begin;
        if (n > 1 && i == n - 1) pos = end;
        double s = pos * (K - 1), l[3], rgb[3];
        for (int c = 0; c < 3; c++) l[c] = spline_at(lab[c], m[c], K, s);
        from_lab(&cs, l, rgb);
        int v[3];
        for (int c = 0; c < 3; c++) {
            double x = rgb[c] < 0 ? 0 : rgb[c] > 1 ? 1 : rgb[c];
            x = floor(x * 1e5 + 0.5) / 1e5; /* R's colour conversion yields 5 decimals */
            v[c] = (int)floor(255 * x + 0.5);
        }
        out[i] = cy_rgba8(v[0], v[1], v[2], 255);
    }
    return n;
}
