/*
 * Pixel loops with SIMD paths: compositing a coverage span, turning
 * accumulated area into coverage, converting to 8-bit RGBA.
 *
 * Every path gives the same bits as the plain C reference (CY_SIMD_SCALAR):
 * each lane does the scalar operations in the scalar order, without fused
 * multiply-adds. The level is chosen per canvas (CyCanvas.simd) from what
 * the build and the CPU support, so tests can run each one.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_SIMD_H
#define CY_RASTER_SIMD_H

#include <stddef.h>
#include <stdint.h>

enum {
    CY_SIMD_SCALAR = 0,
    CY_SIMD_SSE2 = 1, /* x86: every x86-64 CPU */
    CY_SIMD_AVX2 = 2, /* x86: when the CPU and OS support it */
    CY_SIMD_NEON = 3, /* AArch64 */
    CY_SIMD_LEVELS = 4
};

/* The fastest level available here; whether a level is available. */
int cy_simd_best(void);
int cy_simd_available(int level);
const char *cy_simd_name(int level);

/*
 * Composites colour `src` (premultiplied r, g, b and alpha) over n RGBA
 * float pixels at d, with coverage cov[i] for pixel i; pixels with
 * coverage <= 0 are left alone.
 */
void cy_simd_paint_span(int level, float *d, const float *cov, int n, const float src[4]);

/*
 * Turns h rows of w accumulated signed areas (row y at cov + y * stride)
 * into non-zero coverage in place: the running sum's magnitude, at most 1,
 * times fx_first for column 0 and fx_last for column w - 1 (one factor when
 * w is 1), and times fy_first for row 0 and fy_last for row h - 1.
 */
void cy_simd_coverage_nonzero(int level, float *cov, int stride, int w, int h, float fx_first, float fx_last,
                              float fy_first, float fy_last);

/* n premultiplied float RGBA pixels to straight-alpha RGBA8, rounded. */
void cy_simd_to_rgba8(int level, const float *s, uint8_t *d, int n);

/* The paths, for the dispatcher (simd_*.c). */
void cy_paint_span_scalar(float *d, const float *cov, int n, const float src[4]);
void cy_coverage_nonzero_scalar(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb);
void cy_to_rgba8_scalar(const float *s, uint8_t *d, int n);
#if defined(__x86_64__) || defined(_M_X64) || (defined(__i386__) && defined(__SSE2__)) ||                       \
    (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define CY_SIMD_X86 1
void cy_paint_span_sse2(float *d, const float *cov, int n, const float src[4]);
void cy_coverage_nonzero_sse2(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb);
void cy_to_rgba8_sse2(const float *s, uint8_t *d, int n);
void cy_paint_span_avx2(float *d, const float *cov, int n, const float src[4]);
void cy_coverage_nonzero_avx2(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb);
void cy_to_rgba8_avx2(const float *s, uint8_t *d, int n);
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
#define CY_SIMD_ARM64 1
void cy_paint_span_neon(float *d, const float *cov, int n, const float src[4]);
void cy_coverage_nonzero_neon(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb);
void cy_to_rgba8_neon(const float *s, uint8_t *d, int n);
#endif

#endif /* CY_RASTER_SIMD_H */
