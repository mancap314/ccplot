/*
 * NEON paths of stat/kde.h (AArch64): two doubles per vector, multiplies
 * and adds kept separate. The exponential does cy_exp_det's operations
 * lane by lane; the sums give each lane its own grid value, added up over
 * the points in order.
 * SPDX-License-Identifier: MIT
 */
#include "stat/kde.h"
#include "raster/simd.h"

/* keeps the file a translation unit where the paths do not apply */
typedef int cy_kde_neon_unit;

#if defined(CY_SIMD_ARM64)
#include <arm_neon.h>

static inline float64x2_t exp2v(float64x2_t x)
{
    const uint64x2_t ok = vcgtq_f64(x, vdupq_n_f64(-708.0)), num = vceqq_f64(x, x);
    const float64x2_t zero = vdupq_n_f64(0.0);
    const float64x2_t xc = vbslq_f64(ok, x, zero);
    const float64x2_t sh = vdupq_n_f64(CY_EXP_SHIFT);
    float64x2_t t = vaddq_f64(vmulq_f64(xc, vdupq_n_f64(CY_EXP_C)), sh);
    float64x2_t nd = vsubq_f64(t, sh);
    float64x2_t r = vsubq_f64(vsubq_f64(xc, vmulq_f64(nd, vdupq_n_f64(CY_EXP_L2HI))),
                              vmulq_f64(nd, vdupq_n_f64(CY_EXP_L2LO)));
    float64x2_t p = vaddq_f64(vdupq_n_f64(CY_EXP_P7), vmulq_f64(r, vdupq_n_f64(CY_EXP_P8)));
    p = vaddq_f64(vdupq_n_f64(CY_EXP_P6), vmulq_f64(r, p));
    p = vaddq_f64(vdupq_n_f64(CY_EXP_P5), vmulq_f64(r, p));
    p = vaddq_f64(vdupq_n_f64(CY_EXP_P4), vmulq_f64(r, p));
    p = vaddq_f64(vdupq_n_f64(CY_EXP_P3), vmulq_f64(r, p));
    p = vaddq_f64(vdupq_n_f64(CY_EXP_P2), vmulq_f64(r, p));
    p = vaddq_f64(vdupq_n_f64(1.0), vmulq_f64(r, p));
    p = vmulq_f64(r, p);
    int32x2_t n = vmovn_s64(vreinterpretq_s64_f64(t)); /* the low 32 bits of each lane */
    int32x2_t j = vand_s32(n, vdup_n_s32(7));
    int32x2_t k = vshr_n_s32(vsub_s32(n, j), 3);
    float64x2_t s = vcombine_f64(vdup_n_f64(cy_exp_table[vget_lane_s32(j, 0)]),
                                 vdup_n_f64(cy_exp_table[vget_lane_s32(j, 1)]));
    float64x2_t y = vaddq_f64(s, vmulq_f64(s, p));
    int64x2_t e = vshlq_n_s64(vmovl_s32(vadd_s32(k, vdup_n_s32(1023))), 52);
    y = vmulq_f64(y, vreinterpretq_f64_s64(e));
    return vbslq_f64(ok, y, vbslq_f64(num, zero, x));
}

static inline float64x2_t dnorm2(float64x2_t u)
{
    float64x2_t e = vmulq_f64(vmulq_f64(vdupq_n_f64(-0.5), u), u);
    uint64x2_t in = vcgtq_f64(e, vdupq_n_f64(CY_KDE_CUT));
    float64x2_t k = vmulq_f64(vdupq_n_f64(CY_DNORM_C), exp2v(vbslq_f64(in, e, vdupq_n_f64(0.0))));
    return vreinterpretq_f64_u64(vandq_u64(in, vreinterpretq_u64_f64(k)));
}

void cy_kde_span_gq_neon(const double *g, int n, double q, double h, double *out)
{
    const float64x2_t qv = vdupq_n_f64(q), hv = vdupq_n_f64(h);
    int m = 0;
    for (; m + 2 <= n; m += 2) vst1q_f64(out + m, dnorm2(vdivq_f64(vsubq_f64(vld1q_f64(g + m), qv), hv)));
    if (m < n) cy_kde_span_gq_scalar(g + m, n - m, q, h, out + m);
}

void cy_kde_span_qx_neon(double q, const double *x, int n, double h, double *out)
{
    const float64x2_t qv = vdupq_n_f64(q), hv = vdupq_n_f64(h);
    int m = 0;
    for (; m + 2 <= n; m += 2) vst1q_f64(out + m, dnorm2(vdivq_f64(vsubq_f64(qv, vld1q_f64(x + m)), hv)));
    if (m < n) cy_kde_span_qx_scalar(q, x + m, n - m, h, out + m);
}

/* rows j0 .. j0 + R - 1, columns i0 .. i0 + 2V - 1 */
static inline void tile(double *z, const double *a, int astride, const double *b, int nx, int kt, int j0, int R,
                        int i0, int V)
{
    float64x2_t c[4][2];
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) c[r][v] = vld1q_f64(z + (size_t)(j0 + r) * nx + i0 + 2 * v);
    for (int kk = 0; kk < kt; kk++) {
        const double *bk = b + (size_t)kk * nx + i0;
        float64x2_t bv[2];
        for (int v = 0; v < V; v++) bv[v] = vld1q_f64(bk + 2 * v);
        for (int r = 0; r < R; r++) {
            float64x2_t av = vdupq_n_f64(a[(size_t)(j0 + r) * astride + kk]);
            for (int v = 0; v < V; v++) c[r][v] = vaddq_f64(c[r][v], vmulq_f64(bv[v], av));
        }
    }
    for (int r = 0; r < R; r++)
        for (int v = 0; v < V; v++) vst1q_f64(z + (size_t)(j0 + r) * nx + i0 + 2 * v, c[r][v]);
}

void cy_kde_gram_neon(double *z, const double *a, int astride, const double *b, int ny, int nx, int kt)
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
