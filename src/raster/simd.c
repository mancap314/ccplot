/*
 * The plain C reference of the pixel loops, CPU detection and dispatch.
 * SPDX-License-Identifier: MIT
 */
#include "raster/simd.h"

#if defined(CC_SIMD_X86) && defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

/* ------------------------------------------------------------------------ */
/* Reference                                                                 */
/* ------------------------------------------------------------------------ */

void cc_paint_span_scalar(float *d, const float *cov, int n, const float src[4])
{
    const float sr = src[0], sg = src[1], sb = src[2], sa = src[3];
    for (int x = 0; x < n; x++, d += 4) {
        float k = cov[x];
        if (k <= 0.0f) continue;
        float a = sa * k, inv = 1.0f - a;
        d[0] = sr * k + d[0] * inv;
        d[1] = sg * k + d[1] * inv;
        d[2] = sb * k + d[2] * inv;
        d[3] = a + d[3] * inv;
    }
}

void cc_coverage_nonzero_scalar(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb)
{
    for (int y = 0; y < h; y++) {
        float *row = cov + (size_t)y * stride;
        float fy = y == 0 ? fya : y == h - 1 ? fyb : 1.0f;
        float run = 0.0f;
        for (int x = 0; x < w; x++) {
            run += row[x];
            float a = run < 0 ? -run : run;
            float c = a < 1.0f ? a : 1.0f;
            if (x == 0) c *= fxa;
            else if (x == w - 1) c *= fxb;
            row[x] = c * fy;
        }
    }
}

static uint8_t to_u8(float v)
{
    if (!(v > 0.0f)) return 0; /* also maps NaN to 0 */
    if (v >= 1.0f) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

void cc_to_rgba8_scalar(const float *s, uint8_t *d, int n)
{
    for (int x = 0; x < n; x++, s += 4, d += 4) {
        float a = s[3];
        uint8_t a8 = to_u8(a);
        if (a8 == 0) {
            d[0] = d[1] = d[2] = d[3] = 0;
            continue;
        }
        float inv = 1.0f / a;
        d[0] = to_u8(s[0] * inv);
        d[1] = to_u8(s[1] * inv);
        d[2] = to_u8(s[2] * inv);
        d[3] = a8;
    }
}

/* ------------------------------------------------------------------------ */
/* Detection                                                                 */
/* ------------------------------------------------------------------------ */

#if defined(CC_SIMD_X86)
static int x86_avx2(void)
{
#if defined(_MSC_VER) && !defined(__clang__)
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 7) return 0;
    __cpuid(r, 1);
    /* OSXSAVE and AVX, then the OS saves the YMM state (XCR0 bits 1, 2) */
    if (!(r[2] & (1 << 27)) || !(r[2] & (1 << 28))) return 0;
    if ((_xgetbv(0) & 6) != 6) return 0;
    __cpuidex(r, 7, 0);
    return (r[1] & (1 << 5)) != 0;
#elif defined(__GNUC__)
    /* checks the OS support (XCR0) as well */
    return __builtin_cpu_supports("avx2");
#else
    return 0;
#endif
}
#endif

int cc_simd_available(int level)
{
    switch (level) {
    case CC_SIMD_SCALAR: return 1;
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: return 1;
    case CC_SIMD_AVX2: return x86_avx2();
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: return 1;
#endif
    default: return 0;
    }
}

int cc_simd_best(void)
{
    if (cc_simd_available(CC_SIMD_AVX2)) return CC_SIMD_AVX2;
    if (cc_simd_available(CC_SIMD_SSE2)) return CC_SIMD_SSE2;
    if (cc_simd_available(CC_SIMD_NEON)) return CC_SIMD_NEON;
    return CC_SIMD_SCALAR;
}

const char *cc_simd_name(int level)
{
    static const char *const names[CC_SIMD_LEVELS] = { "scalar", "sse2", "avx2", "neon" };
    return level >= 0 && level < CC_SIMD_LEVELS ? names[level] : "?";
}

/* ------------------------------------------------------------------------ */
/* Dispatch                                                                  */
/* ------------------------------------------------------------------------ */

void cc_simd_paint_span(int level, float *d, const float *cov, int n, const float src[4])
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_paint_span_sse2(d, cov, n, src); return;
    case CC_SIMD_AVX2: cc_paint_span_avx2(d, cov, n, src); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_paint_span_neon(d, cov, n, src); return;
#endif
    default: cc_paint_span_scalar(d, cov, n, src); return;
    }
}

void cc_simd_coverage_nonzero(int level, float *cov, int stride, int w, int h, float fxa, float fxb, float fya,
                              float fyb)
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_coverage_nonzero_sse2(cov, stride, w, h, fxa, fxb, fya, fyb); return;
    case CC_SIMD_AVX2: cc_coverage_nonzero_avx2(cov, stride, w, h, fxa, fxb, fya, fyb); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_coverage_nonzero_neon(cov, stride, w, h, fxa, fxb, fya, fyb); return;
#endif
    default: cc_coverage_nonzero_scalar(cov, stride, w, h, fxa, fxb, fya, fyb); return;
    }
}

void cc_simd_to_rgba8(int level, const float *s, uint8_t *d, int n)
{
    switch (level) {
#if defined(CC_SIMD_X86)
    case CC_SIMD_SSE2: cc_to_rgba8_sse2(s, d, n); return;
    case CC_SIMD_AVX2: cc_to_rgba8_avx2(s, d, n); return;
#endif
#if defined(CC_SIMD_ARM64)
    case CC_SIMD_NEON: cc_to_rgba8_neon(s, d, n); return;
#endif
    default: cc_to_rgba8_scalar(s, d, n); return;
    }
}
