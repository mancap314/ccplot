/*
 * The plain C reference of the density kernels and their dispatch.
 *
 * cc_exp_det: x = n ln2 / 8 + r with |r| <= ln2 / 16 (Cody-Waite reduction
 * with a two-part ln2 / 8), e^r - 1 by its Taylor series to r^8 (the next
 * term is below 2e-18), then 2^(n/8) from a table of the eight
 * 2^(j/8) and a power of two built from its bits.
 * SPDX-License-Identifier: MIT
 */
#include "stat/kde.h"
#include "raster/simd.h"

#include <stdint.h>
#include <string.h>

const double cc_exp_table[8] = { 1.0,
                                 1.0905077326652577,
                                 1.189207115002721,
                                 1.2968395546510096,
                                 1.4142135623730951,
                                 1.5422108254079407,
                                 1.681792830507429,
                                 1.8340080864093424 };

double cc_exp_det(double x)
{
    if (!(x > -708.0)) return x != x ? x : 0.0;
    double t = x * CC_EXP_C + CC_EXP_SHIFT;
    double nd = t - CC_EXP_SHIFT; /* x * 8 / ln2 rounded to an integer */
    int n = (int)nd;
    double r = (x - nd * CC_EXP_L2HI) - nd * CC_EXP_L2LO;
    double p =
        r * (1.0 + r * (CC_EXP_P2 + r * (CC_EXP_P3 + r * (CC_EXP_P4 + r * (CC_EXP_P5 + r * (CC_EXP_P6 + r * (CC_EXP_P7 + r * CC_EXP_P8)))))));
    int j = n & 7, k = (n - j) / 8;
    double s = cc_exp_table[j];
    double y = s + s * p;
    uint64_t bits = (uint64_t)(k + 1023) << 52;
    double scale;
    memcpy(&scale, &bits, sizeof scale);
    return y * scale;
}

double cc_kde_kernel(double u)
{
    double e = -0.5 * u * u;
    return e > CC_KDE_CUT ? CC_DNORM_C * cc_exp_det(e) : 0.0;
}

void cc_kde_span_gq_scalar(const double *g, int n, double q, double h, double *out)
{
    for (int m = 0; m < n; m++) out[m] = cc_kde_kernel((g[m] - q) / h);
}

void cc_kde_span_qx_scalar(double q, const double *x, int n, double h, double *out)
{
    for (int m = 0; m < n; m++) out[m] = cc_kde_kernel((q - x[m]) / h);
}

void cc_kde_gram_scalar(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt)
{
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            double s = z[(size_t)j * nx + i];
            const double *aj = a + (size_t)j * astride;
            for (int kk = 0; kk < kt; kk++) s += b[(size_t)kk * nx + i] * aj[kk];
            z[(size_t)j * nx + i] = s;
        }
}

void cc_kde_gram_scalar_cols(double *z, const double *a, int astride, const double *b, int j0, int R, int nx,
                             int i0, int kt)
{
    for (int j = j0; j < j0 + R; j++)
        for (int i = i0; i < nx; i++) {
            double s = z[(size_t)j * nx + i];
            const double *aj = a + (size_t)j * astride;
            for (int kk = 0; kk < kt; kk++) s += b[(size_t)kk * nx + i] * aj[kk];
            z[(size_t)j * nx + i] = s;
        }
}

void cc_kde_span_gq(int level, const double *g, int n, double q, double h, double *out)
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_kde_span_gq_sse2(g, n, q, h, out); return;
    case CC_SIMD_AVX2: cc_kde_span_gq_avx2(g, n, q, h, out); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_kde_span_gq_neon(g, n, q, h, out); return;
#endif
    default: cc_kde_span_gq_scalar(g, n, q, h, out); return;
    }
}

void cc_kde_span_qx(int level, double q, const double *x, int n, double h, double *out)
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_kde_span_qx_sse2(q, x, n, h, out); return;
    case CC_SIMD_AVX2: cc_kde_span_qx_avx2(q, x, n, h, out); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_kde_span_qx_neon(q, x, n, h, out); return;
#endif
    default: cc_kde_span_qx_scalar(q, x, n, h, out); return;
    }
}

void cc_kde_gram(int level, double *z, const double *a, int astride, const double *b, int ny, int nx, int kt)
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_kde_gram_sse2(z, a, astride, b, ny, nx, kt); return;
    case CC_SIMD_AVX2: cc_kde_gram_avx2(z, a, astride, b, ny, nx, kt); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_kde_gram_neon(z, a, astride, b, ny, nx, kt); return;
#endif
    default: cc_kde_gram_scalar(z, a, astride, b, ny, nx, kt); return;
    }
}
