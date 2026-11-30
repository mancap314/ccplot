/*
 * AVX2 paths of raster/simd.h (x86, chosen at run time). Two pixels per
 * vector for compositing and conversion; coverage runs eight rows at once,
 * one per lane, so each row keeps the scalar order of additions.
 * SPDX-License-Identifier: MIT
 */
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cc_simd_avx2_unit;

#if defined(CC_SIMD_X86)
#include <immintrin.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define AVX2 __attribute__((target("avx2")))
#else
#define AVX2
#endif

AVX2 void cc_paint_span_avx2(float *d, const float *cov, int n, const float src[4])
{
    const __m256 s = _mm256_setr_ps(src[0], src[1], src[2], src[3], src[0], src[1], src[2], src[3]);
    const __m256 zero = _mm256_setzero_ps();
    const float sa = src[3];
    const int opaque = sa == 1.0f;
    int x = 0;
    for (; x + 2 <= n; x += 2, d += 8) {
        float k0 = cov[x], k1 = cov[x + 1];
        if (k0 <= 0.0f && k1 <= 0.0f) continue;
        if (opaque && k0 == 1.0f && k1 == 1.0f) {
            /* s * 1 + d * 0 is s exactly: d is finite and not negative */
            _mm256_storeu_ps(d, s);
            continue;
        }
        __m256 kv = _mm256_setr_ps(k0, k0, k0, k0, k1, k1, k1, k1);
        float i0 = 1.0f - sa * k0, i1 = 1.0f - sa * k1;
        __m256 inv = _mm256_setr_ps(i0, i0, i0, i0, i1, i1, i1, i1);
        __m256 dv = _mm256_loadu_ps(d);
        __m256 r = _mm256_add_ps(_mm256_mul_ps(s, kv), _mm256_mul_ps(dv, inv));
        /* pixels with coverage <= 0 keep their value (NaN coverage paints,
         * as in the scalar code) */
        __m256 paint = _mm256_cmp_ps(kv, zero, _CMP_NLE_UQ);
        _mm256_storeu_ps(d, _mm256_blendv_ps(dv, r, paint));
    }
    if (x < n) cc_paint_span_scalar(d, cov + x, n - x, src);
}

static inline AVX2 __m256 sel8(__m256 c, __m256 a, __m256 b) { return _mm256_blendv_ps(b, a, c); }

static inline AVX2 __m256 cov_step8(__m256 *run, __m256 col)
{
    const __m256 one = _mm256_set1_ps(1.0f), zero = _mm256_setzero_ps();
    *run = _mm256_add_ps(*run, col);
    __m256 r = *run;
    __m256 a = sel8(_mm256_cmp_ps(r, zero, _CMP_LT_OQ), _mm256_xor_ps(r, _mm256_set1_ps(-0.0f)), r);
    return sel8(_mm256_cmp_ps(a, one, _CMP_LT_OQ), a, one);
}

static inline AVX2 __m256 col_factor8(__m256 c, int x, int w, float fxa, float fxb)
{
    if (x == 0) return _mm256_mul_ps(c, _mm256_set1_ps(fxa));
    if (x == w - 1) return _mm256_mul_ps(c, _mm256_set1_ps(fxb));
    return c;
}

static inline AVX2 void transpose8(__m256 *r)
{
    __m256 t0 = _mm256_unpacklo_ps(r[0], r[1]), t1 = _mm256_unpackhi_ps(r[0], r[1]);
    __m256 t2 = _mm256_unpacklo_ps(r[2], r[3]), t3 = _mm256_unpackhi_ps(r[2], r[3]);
    __m256 t4 = _mm256_unpacklo_ps(r[4], r[5]), t5 = _mm256_unpackhi_ps(r[4], r[5]);
    __m256 t6 = _mm256_unpacklo_ps(r[6], r[7]), t7 = _mm256_unpackhi_ps(r[6], r[7]);
    __m256 s0 = _mm256_shuffle_ps(t0, t2, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 s1 = _mm256_shuffle_ps(t0, t2, _MM_SHUFFLE(3, 2, 3, 2));
    __m256 s2 = _mm256_shuffle_ps(t1, t3, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 s3 = _mm256_shuffle_ps(t1, t3, _MM_SHUFFLE(3, 2, 3, 2));
    __m256 s4 = _mm256_shuffle_ps(t4, t6, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 s5 = _mm256_shuffle_ps(t4, t6, _MM_SHUFFLE(3, 2, 3, 2));
    __m256 s6 = _mm256_shuffle_ps(t5, t7, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 s7 = _mm256_shuffle_ps(t5, t7, _MM_SHUFFLE(3, 2, 3, 2));
    r[0] = _mm256_permute2f128_ps(s0, s4, 0x20);
    r[1] = _mm256_permute2f128_ps(s1, s5, 0x20);
    r[2] = _mm256_permute2f128_ps(s2, s6, 0x20);
    r[3] = _mm256_permute2f128_ps(s3, s7, 0x20);
    r[4] = _mm256_permute2f128_ps(s0, s4, 0x31);
    r[5] = _mm256_permute2f128_ps(s1, s5, 0x31);
    r[6] = _mm256_permute2f128_ps(s2, s6, 0x31);
    r[7] = _mm256_permute2f128_ps(s3, s7, 0x31);
}

AVX2 void cc_coverage_nonzero_avx2(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb)
{
    int y = 0;
    for (; y + 8 <= h; y += 8) {
        float *row[8];
        float f[8];
        for (int k = 0; k < 8; k++) {
            row[k] = cov + (size_t)(y + k) * stride;
            f[k] = y + k == 0 ? fya : y + k == h - 1 ? fyb : 1.0f;
        }
        const __m256 fy = _mm256_loadu_ps(f);
        __m256 run = _mm256_setzero_ps();
        int x = 0;
        for (; x + 8 <= w; x += 8) {
            __m256 c[8];
            for (int k = 0; k < 8; k++) c[k] = _mm256_loadu_ps(row[k] + x);
            transpose8(c); /* now c[k] is column x + k */
            for (int k = 0; k < 8; k++)
                c[k] = _mm256_mul_ps(col_factor8(cov_step8(&run, c[k]), x + k, w, fxa, fxb), fy);
            transpose8(c);
            for (int k = 0; k < 8; k++) _mm256_storeu_ps(row[k] + x, c[k]);
        }
        for (; x < w; x++) {
            __m256 c = _mm256_setr_ps(row[0][x], row[1][x], row[2][x], row[3][x], row[4][x], row[5][x], row[6][x],
                                      row[7][x]);
            c = _mm256_mul_ps(col_factor8(cov_step8(&run, c), x, w, fxa, fxb), fy);
            float o[8];
            _mm256_storeu_ps(o, c);
            for (int k = 0; k < 8; k++) row[k][x] = o[k];
        }
    }
    if (y < h) {
        /* the last rows, with their own first / last factors (a single row
         * takes the first) */
        int left = h - y;
        float fa = y == 0 ? fya : left == 1 ? fyb : 1.0f;
        cc_coverage_nonzero_sse2(cov + (size_t)y * stride, stride, w, left, fxa, fxb, fa, fyb);
    }
}

AVX2 void cc_to_rgba8_avx2(const float *s, uint8_t *d, int n)
{
    const __m256 zero = _mm256_setzero_ps(), one = _mm256_set1_ps(1.0f), k255 = _mm256_set1_ps(255.0f),
                 half = _mm256_set1_ps(0.5f);
    const __m256i i255 = _mm256_set1_epi32(255);
    int x = 0;
    for (; x + 2 <= n; x += 2, s += 8, d += 8) {
        __m256 v = _mm256_loadu_ps(s);
        float a0 = s[3], a1 = s[7];
        __m256 u = v;
        if (a0 != 1.0f || a1 != 1.0f) { /* opaque: v * (1 / 1) is v */
            __m256 av = _mm256_setr_ps(a0, a0, a0, a0, a1, a1, a1, a1);
            u = _mm256_mul_ps(v, _mm256_div_ps(one, av));
            u = _mm256_blend_ps(u, av, 0x88); /* alpha itself, not a * (1 / a) */
        }
        /* to_u8 per lane: 0 unless > 0 (NaN too), 255 from 1, else rounded */
        __m256i t = _mm256_cvttps_epi32(_mm256_add_ps(_mm256_mul_ps(u, k255), half));
        __m256i pos = _mm256_castps_si256(_mm256_cmp_ps(u, zero, _CMP_GT_OQ));
        __m256i ge1 = _mm256_castps_si256(_mm256_cmp_ps(u, one, _CMP_GE_OQ));
        t = _mm256_and_si256(t, pos);
        t = _mm256_blendv_epi8(t, i255, ge1);
        /* a pixel whose alpha byte is 0 is all zeros */
        __m256i az = _mm256_cmpeq_epi32(_mm256_shuffle_epi32(t, 0xFF), _mm256_setzero_si256());
        t = _mm256_andnot_si256(az, t);
        __m128i p = _mm_packs_epi32(_mm256_castsi256_si128(t), _mm256_extracti128_si256(t, 1));
        _mm_storel_epi64((__m128i *)(void *)d, _mm_packus_epi16(p, p));
    }
    if (x < n) cc_to_rgba8_scalar(s, d, n - x);
}
#endif
