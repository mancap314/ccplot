/*
 * AVX2 paths of stat/kde.h (x86, chosen at run time): four doubles per
 * vector. The exponential does cc_exp_det's operations lane by lane; the
 * sums give each lane its own grid value, added up over the points in
 * order.
 * SPDX-License-Identifier: MIT
 */
#include "stat/kde.h"
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cc_kde_avx2_unit;

#if defined(CC_SIMD_X86)
#include <immintrin.h>

#if defined(__GNUC__) || defined(__clang__)
#define AVX2 __attribute__((target("avx2")))
#else
#define AVX2
#endif

static inline AVX2 __m256d exp4(__m256d x)
{
    const __m256d ok = _mm256_cmp_pd(x, _mm256_set1_pd(-708.0), _CMP_GT_OQ);
    const __m256d nan = _mm256_cmp_pd(x, x, _CMP_UNORD_Q);
    const __m256d xc = _mm256_blendv_pd(_mm256_setzero_pd(), x, ok);
    const __m256d sh = _mm256_set1_pd(CC_EXP_SHIFT);
    __m256d t = _mm256_add_pd(_mm256_mul_pd(xc, _mm256_set1_pd(CC_EXP_C)), sh);
    __m256d nd = _mm256_sub_pd(t, sh);
    __m256d r = _mm256_sub_pd(_mm256_sub_pd(xc, _mm256_mul_pd(nd, _mm256_set1_pd(CC_EXP_L2HI))),
                              _mm256_mul_pd(nd, _mm256_set1_pd(CC_EXP_L2LO)));
    __m256d p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P7), _mm256_mul_pd(r, _mm256_set1_pd(CC_EXP_P8)));
    p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P6), _mm256_mul_pd(r, p));
    p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P5), _mm256_mul_pd(r, p));
    p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P4), _mm256_mul_pd(r, p));
    p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P3), _mm256_mul_pd(r, p));
    p = _mm256_add_pd(_mm256_set1_pd(CC_EXP_P2), _mm256_mul_pd(r, p));
    p = _mm256_add_pd(_mm256_set1_pd(1.0), _mm256_mul_pd(r, p));
    p = _mm256_mul_pd(r, p);
    /* n sits in the low 32 bits of each lane of t: gather them */
    __m128i n = _mm256_castsi256_si128(
        _mm256_permutevar8x32_epi32(_mm256_castpd_si256(t), _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6)));
    __m128i j = _mm_and_si128(n, _mm_set1_epi32(7));
    __m128i k = _mm_srai_epi32(_mm_sub_epi32(n, j), 3);
    __m256d s = _mm256_i32gather_pd(cc_exp_table, j, 8);
    __m256d y = _mm256_add_pd(s, _mm256_mul_pd(s, p));
    __m256i e = _mm256_cvtepi32_epi64(_mm_add_epi32(k, _mm_set1_epi32(1023)));
    y = _mm256_mul_pd(y, _mm256_castsi256_pd(_mm256_slli_epi64(e, 52)));
    return _mm256_blendv_pd(_mm256_blendv_pd(_mm256_setzero_pd(), x, nan), y, ok);
}

static inline AVX2 __m256d dnorm4(__m256d u)
{
    __m256d e = _mm256_mul_pd(_mm256_mul_pd(_mm256_set1_pd(-0.5), u), u);
    __m256d in = _mm256_cmp_pd(e, _mm256_set1_pd(CC_KDE_CUT), _CMP_GT_OQ);
    __m256d k = _mm256_mul_pd(_mm256_set1_pd(CC_DNORM_C), exp4(_mm256_blendv_pd(_mm256_setzero_pd(), e, in)));
    return _mm256_and_pd(in, k);
}

AVX2 void cc_kde_span_gq_avx2(const double *g, int n, double q, double h, double *out)
{
    const __m256d qv = _mm256_set1_pd(q), hv = _mm256_set1_pd(h);
    int m = 0;
    for (; m + 4 <= n; m += 4)
        _mm256_storeu_pd(out + m, dnorm4(_mm256_div_pd(_mm256_sub_pd(_mm256_loadu_pd(g + m), qv), hv)));
    if (m < n) cc_kde_span_gq_scalar(g + m, n - m, q, h, out + m);
}

AVX2 void cc_kde_span_qx_avx2(double q, const double *x, int n, double h, double *out)
{
    const __m256d qv = _mm256_set1_pd(q), hv = _mm256_set1_pd(h);
    int m = 0;
    for (; m + 4 <= n; m += 4)
        _mm256_storeu_pd(out + m, dnorm4(_mm256_div_pd(_mm256_sub_pd(qv, _mm256_loadu_pd(x + m)), hv)));
    if (m < n) cc_kde_span_qx_scalar(q, x + m, n - m, h, out + m);
}

/* rows j0 .. j0 + R - 1, columns i0 .. i0 + 4V - 1 */
static inline AVX2 void tile(double *z, const double *a, int astride, const double *b, int nx, int kt, int j0,
                             int R, int i0, int V)
{
    __m256d c[4][2];
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) c[r][v] = _mm256_loadu_pd(z + (size_t)(j0 + r) * nx + i0 + 4 * v);
    for (int kk = 0; kk < kt; kk++) {
        const double *bk = b + (size_t)kk * nx + i0;
        __m256d bv[2];
        for (int v = 0; v < V; v++) bv[v] = _mm256_loadu_pd(bk + 4 * v);
        for (int r = 0; r < R; r++) {
            __m256d av = _mm256_set1_pd(a[(size_t)(j0 + r) * astride + kk]);
            for (int v = 0; v < V; v++) c[r][v] = _mm256_add_pd(c[r][v], _mm256_mul_pd(bv[v], av));
        }
    }
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) _mm256_storeu_pd(z + (size_t)(j0 + r) * nx + i0 + 4 * v, c[r][v]);
}

AVX2 void cc_kde_gram_avx2(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt)
{
    for (int j = 0; j < ny;) {
        int i = 0;
        if (ny - j >= 4) {
            for (; i + 8 <= nx; i += 8) tile(z, a, astride, b, nx, kt, j, 4, i, 2);
            for (; i + 4 <= nx; i += 4) tile(z, a, astride, b, nx, kt, j, 4, i, 1);
            if (i < nx) cc_kde_gram_scalar_cols(z, a, astride, b, j, 4, nx, i, kt);
            j += 4;
        } else {
            for (; i + 8 <= nx; i += 8) tile(z, a, astride, b, nx, kt, j, 1, i, 2);
            for (; i + 4 <= nx; i += 4) tile(z, a, astride, b, nx, kt, j, 1, i, 1);
            if (i < nx) cc_kde_gram_scalar_cols(z, a, astride, b, j, 1, nx, i, kt);
            j += 1;
        }
    }
}
#endif
