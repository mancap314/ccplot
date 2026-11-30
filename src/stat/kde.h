/*
 * Kernels of the 2-D kernel density estimate (cc_kde2d) with SIMD paths
 * (raster/simd.h levels). Every path gives the bits of the plain C
 * reference: lanes hold different grid values, each summed over the points
 * in order, and the exponential is ccplot's own (cc_exp_det), the same on
 * every platform.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_STAT_KDE_H
#define CC_STAT_KDE_H

/*
 * e^x for x <= 709, within about one unit in the last place, computed with
 * the same operations everywhere (no libm): 0 below -708, NaN for NaN.
 */
double cc_exp_det(double x);

/*
 * The kernel: the standard normal density at u, 0.3989422804014327 *
 * e^(-u*u/2), and 0 where -u*u/2 <= CC_KDE_CUT (beyond 26.5 bandwidths,
 * below 1e-153 of the peak). Every non-zero value is then at least
 * 2.4e-154, so the product of two never underflows: no subnormal numbers,
 * which some CPUs handle 100 times slower.
 */
double cc_kde_kernel(double u);
#define CC_KDE_CUT (-352.0)

/* out[m] = cc_kde_kernel((g[m] - q) / h), m < n. */
void cc_kde_span_gq(int level, const double *g, int n, double q, double h, double *out);
/* out[m] = cc_kde_kernel((q - x[m]) / h), m < n. */
void cc_kde_span_qx(int level, double q, const double *x, int n, double h, double *out);

/*
 * z[j * nx + i] += sum over kk < kt, in order, of b[kk * nx + i] * a[j * astride + kk],
 * for j < ny, i < nx.
 */
void cc_kde_gram(int level, double *z, const double *a, int astride, const double *b, int ny, int nx, int kt);

/* the paths, for the dispatcher */
void cc_kde_span_gq_scalar(const double *g, int n, double q, double h, double *out);
void cc_kde_span_qx_scalar(double q, const double *x, int n, double h, double *out);
void cc_kde_gram_scalar(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt);
/* the reference for rows j0 .. j0 + R - 1 and columns i0 .. nx - 1 */
void cc_kde_gram_scalar_cols(double *z, const double *a, int astride, const double *b, int j0, int R, int nx,
                             int i0, int kt);
void cc_kde_span_gq_sse2(const double *g, int n, double q, double h, double *out);
void cc_kde_span_qx_sse2(double q, const double *x, int n, double h, double *out);
void cc_kde_gram_sse2(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt);
void cc_kde_span_gq_avx2(const double *g, int n, double q, double h, double *out);
void cc_kde_span_qx_avx2(double q, const double *x, int n, double h, double *out);
void cc_kde_gram_avx2(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt);
void cc_kde_span_gq_neon(const double *g, int n, double q, double h, double *out);
void cc_kde_span_qx_neon(double q, const double *x, int n, double h, double *out);
void cc_kde_gram_neon(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt);

/* constants of cc_exp_det, shared by the paths */
#define CC_EXP_C 11.541560327111707   /* 8 / ln 2 */
#define CC_EXP_SHIFT 6755399441055744.0           /* adding it rounds to an integer */
#define CC_EXP_L2HI 0.08664339754614048 /* ln 2 / 8, high part (exact times n) */
#define CC_EXP_L2LO 2.3852686615882346e-11 /* ln 2 / 8, the rest */
#define CC_EXP_P2 0.5  /* 1 / k! */
#define CC_EXP_P3 0.16666666666666666
#define CC_EXP_P4 0.041666666666666664
#define CC_EXP_P5 0.008333333333333333
#define CC_EXP_P6 0.001388888888888889
#define CC_EXP_P7 0.0001984126984126984
#define CC_EXP_P8 2.48015873015873e-05
#define CC_DNORM_C 0.3989422804014327
extern const double cc_exp_table[8]; /* 2^(j/8), correctly rounded */

#endif /* CC_STAT_KDE_H */
