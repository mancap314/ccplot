/* SPDX-License-Identifier: MIT */
#include "scale/palettes.h"

#include <math.h>
#include <stddef.h>

cy_rgba cy_pal_hue(int i, int n)
{
    if (n < 1) n = 1;
    /* h = c(0, 360) + 15; since diff(h) %% 360 < 1, h[2] -= 360 / n;
     * hues = seq(h[1], h[2], length.out = n) */
    double h0 = 15, h1 = 375 - 360.0 / n;
    double h = n == 1 ? h0 : h0 + (h1 - h0) * i / (n - 1);
    h = fmod(h, 360);
    return cy_hcl(h, 100, 65, 1);
}

/* --- sRGB <-> CIE Lab (D65), standard formulas --------------------------- */

static double srgb_to_linear(double c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
static double linear_to_srgb(double c) { return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1 / 2.4) - 0.055; }

static const double XN = 0.95047, YN = 1.0, ZN = 1.08883;

static double lab_f(double t) { return t > 216.0 / 24389 ? cbrt(t) : (24389.0 / 27 * t + 16) / 116; }
static double lab_finv(double t) { return t * t * t > 216.0 / 24389 ? t * t * t : (116 * t - 16) / (24389.0 / 27); }

static void rgb_to_lab(cy_rgba c, double lab[3])
{
    double r = srgb_to_linear(c.r), g = srgb_to_linear(c.g), b = srgb_to_linear(c.b);
    double X = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    double Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    double Z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
    double fx = lab_f(X / XN), fy = lab_f(Y / YN), fz = lab_f(Z / ZN);
    lab[0] = 116 * fy - 16;
    lab[1] = 500 * (fx - fy);
    lab[2] = 200 * (fy - fz);
}

static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static cy_rgba lab_to_rgb(const double lab[3], float alpha)
{
    double fy = (lab[0] + 16) / 116, fx = fy + lab[1] / 500, fz = fy - lab[2] / 200;
    double X = XN * lab_finv(fx), Y = YN * lab_finv(fy), Z = ZN * lab_finv(fz);
    double r = 3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z;
    double g = -0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z;
    double b = 0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z;
    /* round to 8 bits, as colour_ramp returns hex colours */
    int R = (int)floor(clamp01(linear_to_srgb(r)) * 255 + 0.5);
    int G = (int)floor(clamp01(linear_to_srgb(g)) * 255 + 0.5);
    int B = (int)floor(clamp01(linear_to_srgb(b)) * 255 + 0.5);
    cy_rgba out = cy_rgba8(R, G, B, 255);
    out.a = alpha;
    return out;
}

cy_rgba cy_pal_gradient(cy_rgba low, cy_rgba high, double t)
{
    t = clamp01(t);
    double a[3], b[3], m[3];
    rgb_to_lab(low, a);
    rgb_to_lab(high, b);
    for (int k = 0; k < 3; k++) m[k] = a[k] + (b[k] - a[k]) * t;
    return lab_to_rgb(m, (float)(low.a + (high.a - low.a) * t));
}

cy_rgba cy_pal_ramp(const cy_rgba *cols, int n, double t, cy_rgba na)
{
    if (n <= 0 || !(t >= 0 && t <= 1)) return na;
    if (n == 1) return cols[0];
    double pos = t * (n - 1);
    int i = (int)floor(pos);
    if (i >= n - 1) i = n - 2;
    double f = pos - i, a[3], b[3], m[3];
    rgb_to_lab(cols[i], a);
    rgb_to_lab(cols[i + 1], b);
    for (int k = 0; k < 3; k++) m[k] = a[k] + (b[k] - a[k]) * f;
    return lab_to_rgb(m, (float)(cols[i].a + (cols[i + 1].a - cols[i].a) * f));
}

cy_rgba cy_pal_gradient_default(double t)
{
    return cy_pal_gradient(cy_rgba8(0x13, 0x2B, 0x43, 255), cy_rgba8(0x56, 0xB1, 0xF7, 255), t);
}

double cy_pal_area(double t, double lo, double hi) { return lo + sqrt(clamp01(t)) * (hi - lo); }

double cy_pal_size_ordinal(int i, int n, double lo, double hi)
{
    if (n <= 1) return hi;
    double a = lo * lo + (hi * hi - lo * lo) * i / (n - 1);
    return sqrt(a);
}

double cy_pal_shape(int i)
{
    static const double shapes[6] = { 16, 17, 15, 3, 7, 8 };
    return i >= 0 && i < 6 ? shapes[i] : NAN;
}

const char *cy_pal_linetype(int i)
{
    static const char *const types[13] = { "solid", "22", "42", "44", "13", "1343", "73",
                                           "2262", "12223242", "F282", "F4448444", "224282F2",
                                           "F1" };
    return i >= 0 && i < 13 ? types[i] : NULL;
}

double cy_rescale(double v, double lo, double hi)
{
    if (!(hi - lo > 1e-12 * fmax(1.0, fabs(lo)))) return 0.5;
    return (v - lo) / (hi - lo);
}
