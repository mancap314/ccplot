/*
 * NEON paths of raster/simd.h (AArch64). One pixel per vector for
 * compositing and conversion; coverage runs four rows at once, one per
 * lane, so each row keeps the scalar order of additions. Multiplies and
 * adds stay separate (no vfma / vmla), like the scalar code.
 * SPDX-License-Identifier: MIT
 */
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cy_simd_neon_unit;

#if defined(CY_SIMD_ARM64)
#include <arm_neon.h>
#include <string.h>

void cy_paint_span_neon(float *d, const float *cov, int n, const float src[4])
{
    const float32x4_t s = vld1q_f32(src), one = vdupq_n_f32(1.0f);
    const float sa = src[3];
    const int opaque = sa == 1.0f;
    for (int x = 0; x < n; x++, d += 4) {
        float k = cov[x];
        if (k <= 0.0f) continue;
        if (opaque && k == 1.0f) {
            vst1q_f32(d, s); /* s * 1 + d * 0 is s exactly */
            continue;
        }
        float32x4_t inv = vsubq_f32(one, vdupq_n_f32(sa * k));
        float32x4_t r = vaddq_f32(vmulq_n_f32(s, k), vmulq_f32(vld1q_f32(d), inv));
        vst1q_f32(d, r);
    }
}

static inline float32x4_t cov_step(float32x4_t *run, float32x4_t col)
{
    const float32x4_t one = vdupq_n_f32(1.0f), zero = vdupq_n_f32(0.0f);
    *run = vaddq_f32(*run, col);
    float32x4_t r = *run;
    float32x4_t a = vbslq_f32(vcltq_f32(r, zero), vnegq_f32(r), r);
    return vbslq_f32(vcltq_f32(a, one), a, one); /* a < 1 ? a : 1, NaN gives 1 */
}

static inline float32x4_t col_factor(float32x4_t c, int x, int w, float fxa, float fxb)
{
    if (x == 0) return vmulq_n_f32(c, fxa);
    if (x == w - 1) return vmulq_n_f32(c, fxb);
    return c;
}

/* rows r0..r3 <-> columns */
static inline void transpose4(float32x4_t *c0, float32x4_t *c1, float32x4_t *c2, float32x4_t *c3)
{
    float32x4x2_t t01 = vtrnq_f32(*c0, *c1), t23 = vtrnq_f32(*c2, *c3);
    *c0 = vcombine_f32(vget_low_f32(t01.val[0]), vget_low_f32(t23.val[0]));
    *c1 = vcombine_f32(vget_low_f32(t01.val[1]), vget_low_f32(t23.val[1]));
    *c2 = vcombine_f32(vget_high_f32(t01.val[0]), vget_high_f32(t23.val[0]));
    *c3 = vcombine_f32(vget_high_f32(t01.val[1]), vget_high_f32(t23.val[1]));
}

void cy_coverage_nonzero_neon(float *cov, int stride, int w, int h, float fxa, float fxb, float fya, float fyb)
{
    int y = 0;
    for (; y + 4 <= h; y += 4) {
        float *r0 = cov + (size_t)y * stride, *r1 = r0 + stride, *r2 = r1 + stride, *r3 = r2 + stride;
        float f[4];
        for (int k = 0; k < 4; k++) f[k] = y + k == 0 ? fya : y + k == h - 1 ? fyb : 1.0f;
        const float32x4_t fy = vld1q_f32(f);
        float32x4_t run = vdupq_n_f32(0.0f);
        int x = 0;
        for (; x + 4 <= w; x += 4) {
            float32x4_t c0 = vld1q_f32(r0 + x), c1 = vld1q_f32(r1 + x), c2 = vld1q_f32(r2 + x),
                        c3 = vld1q_f32(r3 + x);
            transpose4(&c0, &c1, &c2, &c3);
            c0 = vmulq_f32(col_factor(cov_step(&run, c0), x, w, fxa, fxb), fy);
            c1 = vmulq_f32(col_factor(cov_step(&run, c1), x + 1, w, fxa, fxb), fy);
            c2 = vmulq_f32(col_factor(cov_step(&run, c2), x + 2, w, fxa, fxb), fy);
            c3 = vmulq_f32(col_factor(cov_step(&run, c3), x + 3, w, fxa, fxb), fy);
            transpose4(&c0, &c1, &c2, &c3);
            vst1q_f32(r0 + x, c0);
            vst1q_f32(r1 + x, c1);
            vst1q_f32(r2 + x, c2);
            vst1q_f32(r3 + x, c3);
        }
        for (; x < w; x++) {
            float in[4] = { r0[x], r1[x], r2[x], r3[x] }, o[4];
            float32x4_t c = vmulq_f32(col_factor(cov_step(&run, vld1q_f32(in)), x, w, fxa, fxb), fy);
            vst1q_f32(o, c);
            r0[x] = o[0], r1[x] = o[1], r2[x] = o[2], r3[x] = o[3];
        }
    }
    if (y < h) {
        int left = h - y;
        float fa = y == 0 ? fya : left == 1 ? fyb : 1.0f; /* a single row takes the first factor */
        cy_coverage_nonzero_scalar(cov + (size_t)y * stride, stride, w, left, fxa, fxb, fa, fyb);
    }
}

void cy_to_rgba8_neon(const float *s, uint8_t *d, int n)
{
    const float32x4_t zero = vdupq_n_f32(0.0f), one = vdupq_n_f32(1.0f), k255 = vdupq_n_f32(255.0f),
                      half = vdupq_n_f32(0.5f);
    const uint32x4_t alpha_lane = vsetq_lane_u32(0xFFFFFFFFu, vdupq_n_u32(0), 3);
    for (int x = 0; x < n; x++, s += 4, d += 4) {
        float a = s[3];
        if (!(a > 0.0f) || (a < 1.0f && (int)(a * 255.0f + 0.5f) == 0)) {
            memset(d, 0, 4);
            continue;
        }
        float32x4_t av = vdupq_n_f32(a), u = vld1q_f32(s);
        if (a != 1.0f) { /* opaque: v * (1 / 1) is v */
            u = vmulq_f32(u, vdivq_f32(one, av));
            u = vbslq_f32(alpha_lane, av, u); /* alpha itself, not a * (1 / a) */
        }
        int32x4_t t = vcvtq_s32_f32(vaddq_f32(vmulq_f32(u, k255), half)); /* truncates */
        uint32x4_t pos = vcgtq_f32(u, zero), ge1 = vcgeq_f32(u, one);
        uint32x4_t r = vandq_u32(vreinterpretq_u32_s32(t), pos);
        r = vbslq_u32(ge1, vdupq_n_u32(255), r);
        uint16x4_t h16 = vmovn_u32(r);
        uint8x8_t b8 = vmovn_u16(vcombine_u16(h16, h16));
        uint32_t px = vget_lane_u32(vreinterpret_u32_u8(b8), 0);
        memcpy(d, &px, 4);
    }
}
#endif
