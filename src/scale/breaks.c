/* SPDX-License-Identifier: MIT */
#include "scale/breaks.h"

#include <float.h>
#include <math.h>

/* Scoring components of the extended algorithm. Q is 0-indexed here, so
 * a nice number's position i gives the paper's (i - 1). */
static const double Q[] = { 1, 5, 2, 2.5, 4, 3 };
enum { NQ = 6 };
static const double W[4] = { 0.25, 0.2, 0.5, 0.05 }; /* simplicity, coverage, density, legibility */

/* R-style modulo (result has the sign of the divisor). */
static double rmod(double a, double b) { return a - b * floor(a / b); }

static double simplicity(int qi, int j, double lmin, double lmax, double lstep)
{
    const double eps = 1e-10;
    double m = rmod(lmin, lstep);
    int v = (m < eps || lstep - m < eps) && lmin <= 0 && lmax >= 0;
    return 1.0 - (double)qi / (NQ - 1) - j + v;
}

static double simplicity_max(int qi, int j) { return 1.0 - (double)qi / (NQ - 1) - j + 1.0; }

static double coverage(double dmin, double dmax, double lmin, double lmax)
{
    double r = dmax - dmin;
    return 1.0 - 0.5 * ((dmax - lmax) * (dmax - lmax) + (dmin - lmin) * (dmin - lmin)) /
                     ((0.1 * r) * (0.1 * r));
}

static double coverage_max(double dmin, double dmax, double span)
{
    double r = dmax - dmin;
    if (span > r) {
        double half = (span - r) / 2;
        return 1.0 - 0.5 * (2 * half * half) / ((0.1 * r) * (0.1 * r));
    }
    return 1.0;
}

static double density(int k, int m, double dmin, double dmax, double lmin, double lmax)
{
    double r = (k - 1) / (lmax - lmin);
    double rt = (m - 1) / (fmax(lmax, dmax) - fmin(dmin, lmin));
    return 2.0 - fmax(r / rt, rt / r);
}

static double density_max(int k, int m) { return k >= m ? 2.0 - (double)(k - 1) / (m - 1) : 1.0; }

int cy_extended_breaks(double dmin, double dmax, int m, double *out, int max)
{
    if (!isfinite(dmin) || !isfinite(dmax) || max < 1) return 0;
    if (dmin > dmax) { double t = dmin; dmin = dmax; dmax = t; }
    /* scales::extended_breaks: a zero-width range gives that single value */
    if (dmax - dmin < 1000 * DBL_EPSILON * fmax(1.0, fabs(dmin))) {
        out[0] = dmin;
        return 1;
    }
    if (m < 2) m = 2;

    double best_score = -2;
    double best_lmin = 0, best_step = 0;
    int best_k = 0, found = 0;

    for (int j = 1; j < 100; j++) {
        int stop_j = 0;
        for (int qi = 0; qi < NQ; qi++) {
            double q = Q[qi];
            double sm = simplicity_max(qi, j);
            if (W[0] * sm + W[1] + W[2] + W[3] < best_score) {
                stop_j = 1;
                break;
            }
            for (int k = 2; k < 1000; k++) {
                double dm = density_max(k, m);
                if (W[0] * sm + W[1] + W[2] * dm + W[3] < best_score) break;
                double delta = (dmax - dmin) / (k + 1) / j / q;
                for (int z = (int)ceil(log10(delta)); z < 400; z++) {
                    double step = j * q * pow(10.0, z);
                    double cm = coverage_max(dmin, dmax, step * (k - 1));
                    if (W[0] * sm + W[1] * cm + W[2] * dm + W[3] < best_score) break;
                    double min_start = floor(dmax / step) * j - (k - 1) * j;
                    double max_start = ceil(dmin / step) * j;
                    if (min_start > max_start) continue;
                    for (double start = min_start; start <= max_start; start++) {
                        double lmin = start * (step / j);
                        double lmax = lmin + step * (k - 1);
                        double s = simplicity(qi, j, lmin, lmax, step);
                        double c = coverage(dmin, dmax, lmin, lmax);
                        double g = density(k, m, dmin, dmax, lmin, lmax);
                        double score = W[0] * s + W[1] * c + W[2] * g + W[3] * 1.0;
                        if (score > best_score) {
                            best_score = score;
                            best_lmin = lmin;
                            best_step = step;
                            best_k = k;
                            found = 1;
                        }
                    }
                }
            }
        }
        if (stop_j) break;
    }
    if (!found) return 0;
    int n = 0;
    for (int i = 0; i < best_k && n < max; i++) {
        double v = best_lmin + i * best_step;
        /* snap tiny floating-point residue to exact multiples of the step */
        double r = round(v / best_step) * best_step;
        if (fabs(v - r) < 1e-10 * best_step) v = r;
        if (v == 0) v = 0; /* no negative zero */
        out[n++] = v;
    }
    return n;
}

int cy_minor_breaks(const double *major, int nmajor, double lo, double hi, double *out, int max)
{
    if (nmajor < 2) return 0;
    double b[1024];
    if (nmajor > 1000) nmajor = 1000;
    int nb = 0;
    double bd = major[1] - major[0];
    if (lo < major[0]) b[nb++] = major[0] - bd;
    for (int i = 0; i < nmajor; i++) b[nb++] = major[i];
    if (hi > major[nmajor - 1]) b[nb++] = major[nmajor - 1] + bd;
    int n = 0;
    for (int i = 0; i + 1 < nb && n < max; i++) {
        double mid = 0.5 * (b[i] + b[i + 1]); /* seq(a, b, length.out = 3)[2] */
        if (mid >= lo && mid <= hi) out[n++] = mid;
    }
    return n;
}
