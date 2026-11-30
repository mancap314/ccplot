/*
 * SSE2 paths of raster/simd.h (x86). One pixel per vector for compositing
 * and conversion; coverage runs four rows at once, one per lane, so each
 * row keeps the scalar order of additions.
 * SPDX-License-Identifier: MIT
 */
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cc_simd_sse2_unit;

#if defined(CC_SIMD_X86)
#include <emmintrin.h>
#include <string.h>

/* c ? a : b, lane by lane (c all ones or all zeros) */
static inline __m128 sel(__m128 c, __m128 a, __m128 b) { return _mm_or_ps(_mm_and_ps(c, a), _mm_andnot_ps(c, b)); }

void cc_paint_span_sse2(float *d, const float *cov, int n, const float src[4])
{
    const __m128 s = _mm_loadu_ps(src), one = _mm_set1_ps(1.0f);
    const float sa = src[3];
    const int opaque = sa == 1.0f;
    for (int x = 0; x < n; x++, d += 4) {
        float k = cov[x];
        if (k <= 0.0f) continue;
        if (opaque && k == 1.0f) {
            /* s * 1 + d * 0 is s exactly: d is finite and not negative */
            _mm_storeu_ps(d, s);
            continue;
        }
        __m128 kv = _mm_set1_ps(k);
        __m128 inv = _mm_sub_ps(one, _mm_set1_ps(sa * k));
        /* lanes r, g, b: s * k + d * inv; lane a: sa * k + d * inv */
        _mm_storeu_ps(d, _mm_add_ps(_mm_mul_ps(s, kv), _mm_mul_ps(_mm_loadu_ps(d), inv)));
    }
}

/* the scalar steps for one column of four rows */
static inline __m128 cov_step(__m128 *run, __m128 col, __m128 one, __m128 zero)
{
    *run = _mm_add_ps(*run, col);
    __m128 r = *run;
    /* run < 0 ? -run : run, with -run as a sign flip like the scalar code */
    __m128 a = sel(_mm_cmplt_ps(r, zero), _mm_xor_ps(r, _mm_set1_ps(-0.0f)), r);
    return sel(_mm_cmplt_ps(a, one), a, one);
}

static inline __m128 col_factor(__m128 c, int x, int w, float fxa, float fxb)
{
    if (x == 0) return _mm_mul_ps(c, _mm_set1_ps(fxa));
    if (x == w - 1) return _mm_mul_ps(c, _mm_set1_ps(fxb));
    return c;
}

void cc_coverage_nonzero_sse2(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb)
{
    const __m128 one = _mm_set1_ps(1.0f), zero = _mm_setzero_ps();
    int y = 0;
    for (; y + 4 <= h; y += 4) {
        float *r0 = cov + (size_t)y * stride, *r1 = r0 + stride, *r2 = r1 + stride, *r3 = r2 + stride;
        float f[4];
        for (int k = 0; k < 4; k++) f[k] = y + k == 0 ? fya : y + k == h - 1 ? fyb : 1.0f;
        const __m128 fy = _mm_loadu_ps(f);
        __m128 run = zero;
        int x = 0;
        for (; x + 4 <= w; x += 4) {
            __m128 c0 = _mm_loadu_ps(r0 + x), c1 = _mm_loadu_ps(r1 + x), c2 = _mm_loadu_ps(r2 + x),
                   c3 = _mm_loadu_ps(r3 + x);
            _MM_TRANSPOSE4_PS(c0, c1, c2, c3); /* now c_k is column x + k */
            c0 = _mm_mul_ps(col_factor(cov_step(&run, c0, one, zero), x, w, fxa, fxb), fy);
            c1 = _mm_mul_ps(col_factor(cov_step(&run, c1, one, zero), x + 1, w, fxa, fxb), fy);
            c2 = _mm_mul_ps(col_factor(cov_step(&run, c2, one, zero), x + 2, w, fxa, fxb), fy);
            c3 = _mm_mul_ps(col_factor(cov_step(&run, c3, one, zero), x + 3, w, fxa, fxb), fy);
            _MM_TRANSPOSE4_PS(c0, c1, c2, c3);
            _mm_storeu_ps(r0 + x, c0);
            _mm_storeu_ps(r1 + x, c1);
            _mm_storeu_ps(r2 + x, c2);
            _mm_storeu_ps(r3 + x, c3);
        }
        for (; x < w; x++) {
            __m128 c = _mm_set_ps(r3[x], r2[x], r1[x], r0[x]);
            c = _mm_mul_ps(col_factor(cov_step(&run, c, one, zero), x, w, fxa, fxb), fy);
            float o[4];
            _mm_storeu_ps(o, c);
            r0[x] = o[0], r1[x] = o[1], r2[x] = o[2], r3[x] = o[3];
        }
    }
    if (y < h) {
        /* the last rows: the reference, with their own first / last factors */
        float *rest = cov + (size_t)y * stride;
        int left = h - y;
        /* (a single row takes the first factor) */
        float fa = y == 0 ? fya : left == 1 ? fyb : 1.0f;
        cc_coverage_nonzero_scalar(rest, stride, w, left, fxa, fxb, fa, fyb);
    }
}

void cc_to_rgba8_sse2(const float *s, uint8_t *d, int n)
{
    const __m128 zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f), k255 = _mm_set1_ps(255.0f),
                 half = _mm_set1_ps(0.5f);
    const __m128 alpha_lane = _mm_castsi128_ps(_mm_set_epi32(-1, 0, 0, 0));
    const __m128i i255 = _mm_set1_epi32(255);
    for (int x = 0; x < n; x++, s += 4, d += 4) {
        float a = s[3];
        /* to_u8(a) == 0 exactly when !(a > 0) or a * 255 + 0.5 < 1 */
        if (!(a > 0.0f) || (a < 1.0f && (int)(a * 255.0f + 0.5f) == 0)) {
            memset(d, 0, 4);
            continue;
        }
        __m128 v = _mm_loadu_ps(s), av = _mm_set1_ps(a), u = v;
        if (a != 1.0f) { /* opaque: v * (1 / 1) is v */
            u = _mm_mul_ps(v, _mm_div_ps(one, av));
            u = sel(alpha_lane, av, u); /* alpha itself, not a * (1 / a) */
        }
        /* to_u8 per lane: 0 unless > 0 (NaN too), 255 from 1, else rounded */
        __m128i t = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(u, k255), half));
        __m128i pos = _mm_castps_si128(_mm_cmpgt_ps(u, zero)), ge1 = _mm_castps_si128(_mm_cmpge_ps(u, one));
        t = _mm_and_si128(t, pos);
        t = _mm_or_si128(_mm_and_si128(ge1, i255), _mm_andnot_si128(ge1, t));
        __m128i b = _mm_packus_epi16(_mm_packs_epi32(t, t), _mm_setzero_si128());
        int32_t px = _mm_cvtsi128_si32(b);
        memcpy(d, &px, 4);
    }
}
#endif
