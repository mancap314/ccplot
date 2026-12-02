/*
 * SSE2 paths of stat/kde.h (x86): two doubles per vector. The exponential
 * does cy_exp_det's operations lane by lane; the sums give each lane its
 * own grid value, added up over the points in order.
 * SPDX-License-Identifier: MIT
 */
#include "stat/kde.h"
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cy_kde_sse2_unit;

#if defined(CY_SIMD_X86)
#include <emmintrin.h>

static inline __m128d sel(__m128d c, __m128d a, __m128d b) { return _mm_or_pd(_mm_and_pd(c, a), _mm_andnot_pd(c, b)); }

static inline __m128d exp2v(__m128d x)
{
    const __m128d ok = _mm_cmpgt_pd(x, _mm_set1_pd(-708.0)), nan = _mm_cmpunord_pd(x, x);
    const __m128d xc = sel(ok, x, _mm_setzero_pd()); /* other lanes: any value that converts */
    const __m128d sh = _mm_set1_pd(CY_EXP_SHIFT);
    __m128d t = _mm_add_pd(_mm_mul_pd(xc, _mm_set1_pd(CY_EXP_C)), sh);
    __m128d nd = _mm_sub_pd(t, sh);
    __m128d r = _mm_sub_pd(_mm_sub_pd(xc, _mm_mul_pd(nd, _mm_set1_pd(CY_EXP_L2HI))),
                           _mm_mul_pd(nd, _mm_set1_pd(CY_EXP_L2LO)));
    __m128d p = _mm_add_pd(_mm_set1_pd(CY_EXP_P7), _mm_mul_pd(r, _mm_set1_pd(CY_EXP_P8)));
    p = _mm_add_pd(_mm_set1_pd(CY_EXP_P6), _mm_mul_pd(r, p));
    p = _mm_add_pd(_mm_set1_pd(CY_EXP_P5), _mm_mul_pd(r, p));
    p = _mm_add_pd(_mm_set1_pd(CY_EXP_P4), _mm_mul_pd(r, p));
    p = _mm_add_pd(_mm_set1_pd(CY_EXP_P3), _mm_mul_pd(r, p));
    p = _mm_add_pd(_mm_set1_pd(CY_EXP_P2), _mm_mul_pd(r, p));
    p = _mm_add_pd(_mm_set1_pd(1.0), _mm_mul_pd(r, p));
    p = _mm_mul_pd(r, p);
    /* n sits in the low 32 bits of each lane of t */
    __m128i n = _mm_castpd_si128(t);
    __m128i j = _mm_and_si128(n, _mm_set1_epi32(7));
    __m128i k = _mm_srai_epi32(_mm_sub_epi32(n, j), 3);
    int j0 = _mm_cvtsi128_si32(j), j1 = _mm_cvtsi128_si32(_mm_srli_si128(j, 8));
    __m128d s = _mm_set_pd(cy_exp_table[j1], cy_exp_table[j0]);
    __m128d y = _mm_add_pd(s, _mm_mul_pd(s, p));
    __m128i e = _mm_and_si128(_mm_add_epi32(k, _mm_set1_epi32(1023)), _mm_set_epi32(0, 0x7FF, 0, 0x7FF));
    y = _mm_mul_pd(y, _mm_castsi128_pd(_mm_slli_epi64(e, 52)));
    return sel(ok, y, sel(nan, x, _mm_setzero_pd()));
}

static inline __m128d dnorm2(__m128d u)
{
    __m128d e = _mm_mul_pd(_mm_mul_pd(_mm_set1_pd(-0.5), u), u);
    __m128d in = _mm_cmpgt_pd(e, _mm_set1_pd(CY_KDE_CUT));
    __m128d k = _mm_mul_pd(_mm_set1_pd(CY_DNORM_C), exp2v(sel(in, e, _mm_setzero_pd())));
    return _mm_and_pd(in, k);
}

void cy_kde_span_gq_sse2(const double *g, int n, double q, double h, double *out)
{
    const __m128d qv = _mm_set1_pd(q), hv = _mm_set1_pd(h);
    int m = 0;
    for (; m + 2 <= n; m += 2) _mm_storeu_pd(out + m, dnorm2(_mm_div_pd(_mm_sub_pd(_mm_loadu_pd(g + m), qv), hv)));
    if (m < n) cy_kde_span_gq_scalar(g + m, n - m, q, h, out + m);
}

void cy_kde_span_qx_sse2(double q, const double *x, int n, double h, double *out)
{
    const __m128d qv = _mm_set1_pd(q), hv = _mm_set1_pd(h);
    int m = 0;
    for (; m + 2 <= n; m += 2) _mm_storeu_pd(out + m, dnorm2(_mm_div_pd(_mm_sub_pd(qv, _mm_loadu_pd(x + m)), hv)));
    if (m < n) cy_kde_span_qx_scalar(q, x + m, n - m, h, out + m);
}

/* rows j0 .. j0 + R - 1, columns i0 .. i0 + 2V - 1 */
static inline void tile(double *z, const double *a, int astride, const double *b, int nx, int kt, int j0, int R,
                        int i0, int V)
{
    __m128d c[4][2];
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) c[r][v] = _mm_loadu_pd(z + (size_t)(j0 + r) * nx + i0 + 2 * v);
    for (int kk = 0; kk < kt; kk++) {
        const double *bk = b + (size_t)kk * nx + i0;
        __m128d bv[2];
        for (int v = 0; v < V; v++) bv[v] = _mm_loadu_pd(bk + 2 * v);
        for (int r = 0; r < R; r++) {
            __m128d av = _mm_set1_pd(a[(size_t)(j0 + r) * astride + kk]);
            for (int v = 0; v < V; v++) c[r][v] = _mm_add_pd(c[r][v], _mm_mul_pd(bv[v], av));
        }
    }
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) _mm_storeu_pd(z + (size_t)(j0 + r) * nx + i0 + 2 * v, c[r][v]);
}

void cy_kde_gram_sse2(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt)
{
    for (int j = 0; j < ny;) {
        int i = 0;
        if (ny - j >= 4) {
            for (; i + 4 <= nx; i += 4) tile(z, a, astride, b, nx, kt, j, 4, i, 2);
            for (; i + 2 <= nx; i += 2) tile(z, a, astride, b, nx, kt, j, 4, i, 1);
            if (i < nx) cy_kde_gram_scalar_cols(z, a, astride, b, j, 4, nx, i, kt);
            j += 4;
        } else {
            for (; i + 4 <= nx; i += 4) tile(z, a, astride, b, nx, kt, j, 1, i, 2);
            for (; i + 2 <= nx; i += 2) tile(z, a, astride, b, nx, kt, j, 1, i, 1);
            if (i < nx) cy_kde_gram_scalar_cols(z, a, astride, b, j, 1, nx, i, kt);
            j += 1;
        }
    }
}
#endif
