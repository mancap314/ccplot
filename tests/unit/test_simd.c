/*
 * Every SIMD level available on this machine gives the same bits as the
 * plain C reference: the pixel loops alone, on awkward inputs, and whole
 * plots replayed onto canvases at each level.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "draw/dlist.h"
#include "layout/render.h"
#include "raster/canvas.h"
#include "raster/raster.h"
#include "raster/simd.h"
#include "stat/kde.h"
#include "stat/stat.h"
#include "test.h"

#include <stdint.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rng(unsigned *s)
{
    *s = *s * 1103515245u + 12345u;
    return *s >> 8;
}
static double urand(unsigned *s) { return rng(s) / 16777216.0; }

static void test_levels(void)
{
    CHECK(cy_simd_available(CY_SIMD_SCALAR));
    CHECK(cy_simd_available(cy_simd_best()));
    printf("       best level here: %s; available:", cy_simd_name(cy_simd_best()));
    for (int l = 0; l < CY_SIMD_LEVELS; l++)
        if (cy_simd_available(l)) printf(" %s", cy_simd_name(l));
    printf("\n");
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(cy_simd_available(CY_SIMD_SSE2));
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    CHECK(cy_simd_available(CY_SIMD_NEON));
#endif
}

/* Polygons of every size and shape, clipped at fractional edges. */
static void test_coverage(void)
{
    unsigned s = 3;
    int compared = 0;
    for (int t = 0; t < 400; t++) {
        cy_polyset ps;
        cy_polyset_init(&ps);
        double cx = 50 * urand(&s), cy = 40 * urand(&s);
        double rx = t < 40 ? 0.2 + urand(&s) : 1 + 30 * urand(&s), ry = t % 7 == 0 ? 0.3 : 1 + 25 * urand(&s);
        int n = 3 + (int)(rng(&s) % 40);
        int star = t % 3 == 0;
        for (int c = 0; c < 1 + t % 2; c++) { /* sometimes two overlapping contours */
            cy_polyset_begin(&ps);
            for (int i = 0; i < n; i++) {
                double a = 2 * 3.14159265358979 * i / n * (c ? -1 : 1), r = star && i % 2 ? 0.4 : 1.0;
                cy_pt p = { cx + c * 3 + rx * r * cos(a), cy + ry * r * sin(a) };
                cy_polyset_add(&ps, p);
            }
            cy_polyset_set_closed(&ps, 1);
        }
        cy_rect clip = { 2.3 + 10 * urand(&s), 1.7 + 8 * urand(&s), 30 + 20 * urand(&s), 25 + 20 * urand(&s) };
        if (t % 5 == 0) clip = (cy_rect){ -100, -100, 1000, 1000 };
        if (t % 11 == 0) clip = (cy_rect){ cx - 0.3, cy - 0.6, cx + 0.45, cy + 0.2 }; /* one cell */
        cy_mask ref;
        cy_mask_init(&ref);
        int rr = cy_raster_coverage(&ps, clip, CY_FILL_NONZERO, &ref);
        for (int l = 1; l < CY_SIMD_LEVELS; l++) {
            if (!cy_simd_available(l)) continue;
            cy_mask m;
            cy_mask_init(&m);
            m.simd = l;
            int r = cy_raster_coverage(&ps, clip, CY_FILL_NONZERO, &m);
            CHECK_EQ_INT(r, rr);
            if (r == 1 && rr == 1) {
                CHECK(m.w == ref.w && m.h == ref.h && m.x0 == ref.x0 && m.y0 == ref.y0);
                int same = memcmp(m.cov, ref.cov, sizeof(float) * (size_t)ref.stride * ref.h) == 0;
                if (!same) printf("       coverage differs: %s, case %d (%dx%d)\n", cy_simd_name(l), t, ref.w, ref.h);
                CHECK(same);
                compared++;
            }
            cy_mask_free(&m);
        }
        cy_mask_free(&ref);
        cy_polyset_free(&ps);
    }
    printf("       %d coverage masks compared\n", compared);
}

static float pick(unsigned *s, const float *special, int nspecial)
{
    unsigned r = rng(s) % 10;
    if (r < 3) return special[rng(s) % (unsigned)nspecial];
    return (float)urand(s);
}

static void test_paint_and_convert(void)
{
    static const float covs[] = { 0.0f, -0.0f, 1.0f, 1e-30f, 0.999999f, 0.5f, -0.25f };
    static const float vals[] = { 0.0f, 1.0f, 1e-7f, 0.00196f, 0.00197f, 0.5f, 1.5f, 0.99803f };
    unsigned s = 11;
    enum { N = 37 };
    for (int t = 0; t < 300; t++) {
        float cov[N], base[N * 4], src[4];
        for (int i = 0; i < N; i++) cov[i] = pick(&s, covs, 7);
        for (int i = 0; i < N; i++) {
            float a = pick(&s, vals, 8);
            if (a > 1) a = 1;
            base[i * 4 + 3] = a;
            for (int c = 0; c < 3; c++) base[i * 4 + c] = a * (float)urand(&s);
        }
        float sa = t % 3 == 0 ? 1.0f : (float)urand(&s);
        for (int c = 0; c < 3; c++) src[c] = sa * (float)urand(&s);
        src[3] = sa;
        int n = 1 + t % N;
        float ref[N * 4];
        memcpy(ref, base, sizeof ref);
        cy_paint_span_scalar(ref, cov, n, src);
        uint8_t ref8[N * 4];
        cy_to_rgba8_scalar(base, ref8, n);
        for (int l = 1; l < CY_SIMD_LEVELS; l++) {
            if (!cy_simd_available(l)) continue;
            float d[N * 4];
            memcpy(d, base, sizeof d);
            cy_simd_paint_span(l, d, cov, n, src);
            CHECK(memcmp(d, ref, sizeof d) == 0);
            uint8_t d8[N * 4];
            memset(d8, 0xAB, sizeof d8);
            cy_simd_to_rgba8(l, base, d8, n);
            int same = memcmp(d8, ref8, (size_t)n * 4) == 0;
            if (!same) printf("       to_rgba8 differs: %s, case %d\n", cy_simd_name(l), t);
            CHECK(same);
        }
    }
}

/* Whole plots: one recording, replayed at every level. */
static void test_plots(void)
{
    Plot *plots[3];
    plots[0] = cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point(.alpha = 0.6)->geom_smooth()->labs(.title = "Engines")->$$;
    plots[1] = cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ drv")->coord_polar()->$$;
    plots[2] = cyplot(mtcars, aes("wt", "mpg", .fill = "factor(cyl)"))->geom_point(.shape = 21, .size = 4)->theme_dark()->$$;
    for (int k = 0; k < 3; k++) {
        REQUIRE(plots[k] != NULL);
        cy_fontset *fs = cy_fontset_new();
        cy_dlist dl;
        cy_dlist_init(&dl, 413, 297);
        char err[256];
        CHECK_EQ_INT(cy_plot_record(plots[k]->impl_, 96, fs, &dl, err, sizeof err), 0);
        CyCanvas *ref = cy_canvas_new(413, 297);
        REQUIRE(ref != NULL);
        cy_canvas_set_simd(ref, CY_SIMD_SCALAR);
        cy_dlist_replay(&dl, ref, fs);
        CyImage *ri = cy_canvas_to_image(ref);
        for (int l = 1; l < CY_SIMD_LEVELS; l++) {
            if (!cy_simd_available(l)) continue;
            CyCanvas *cv = cy_canvas_new(413, 297);
            REQUIRE(cv != NULL);
            cy_canvas_set_simd(cv, l);
            CHECK_EQ_INT(cv->simd, l);
            cy_dlist_replay(&dl, cv, fs);
            int same = memcmp(cv->px, ref->px, sizeof(float) * 4 * 413 * 297) == 0;
            if (!same) printf("       plot %d differs at %s\n", k, cy_simd_name(l));
            CHECK(same);
            CyImage *img = cy_canvas_to_image(cv);
            CHECK(img && ri && memcmp(img->pixels, ri->pixels, (size_t)ri->stride * ri->height) == 0);
            cy_image_free(img);
            cy_canvas_free(cv);
        }
        cy_image_free(ri);
        cy_canvas_free(ref);
        cy_dlist_free(&dl);
        cy_fontset_free(fs);
        cyplot_free(plots[k]);
    }
}

/* cy_exp_det: within one unit in the last place of libm's exp (itself
 * within about one of the true value), exact at 0, 0 below -708. */
static void test_exp(void)
{
    unsigned s = 5;
    long long worst = 0;
    for (int i = 0; i < 200000; i++) {
        double x = i % 2 ? -708 * urand(&s) : -4 * urand(&s);
        double a = cy_exp_det(x), b = exp(x);
        int64_t ia, ib;
        memcpy(&ia, &a, 8);
        memcpy(&ib, &b, 8);
        long long d = ia > ib ? ia - ib : ib - ia;
        if (d > worst) worst = d;
    }
    printf("       cy_exp_det vs exp: at most %lld ulp apart\n", worst);
    CHECK(worst <= 2);
    CHECK(cy_exp_det(0) == 1.0);
    CHECK(cy_exp_det(-1000) == 0.0);
    CHECK(cy_exp_det(-INFINITY) == 0.0);
    CHECK(isnan(cy_exp_det(NAN)));
    CHECK(cy_kde_kernel(30) == 0.0);           /* beyond the cut */
    CHECK(cy_kde_kernel(26) > 2.4e-154);       /* inside: never tiny enough to underflow a product */
    CHECK(fabs(cy_kde_kernel(1) / 0.24197072451914337 - 1) < 1e-15);
}

/* kde2d: every level gives the bits of the reference, for grids and point
 * counts that leave remainders everywhere (tiles, rows, columns). */
static void test_kde2d(void)
{
    unsigned s = 17;
    const int ns[] = { 1, 3, 127, 128, 129, 700 }, grids[][2] = { { 1, 1 }, { 3, 2 }, { 7, 9 }, { 20, 20 }, { 33, 17 } };
    double x[700], y[700];
    for (int i = 0; i < 700; i++) x[i] = urand(&s) * 5, y[i] = x[i] * x[i] + urand(&s) * 3;
    int compared = 0;
    for (size_t a = 0; a < sizeof ns / sizeof *ns; a++)
        for (size_t g = 0; g < sizeof grids / sizeof *grids; g++) {
            int n = ns[a], nx = grids[g][0], ny = grids[g][1];
            double h[2] = { 0.7, 2.5 }, lims[4] = { -1, 6, -2, 30 };
            double gx[40], gy[40], ref[40 * 40], z[40 * 40];
            CHECK_EQ_INT(cy_kde2d_level(CY_SIMD_SCALAR, x, y, n, h, nx, ny, lims, gx, gy, ref), 0);
            for (int l = 1; l < CY_SIMD_LEVELS; l++) {
                if (!cy_simd_available(l)) continue;
                CHECK_EQ_INT(cy_kde2d_level(l, x, y, n, h, nx, ny, lims, gx, gy, z), 0);
                int same = memcmp(z, ref, sizeof(double) * nx * ny) == 0;
                if (!same) printf("       kde2d differs: %s, n %d, %dx%d\n", cy_simd_name(l), n, nx, ny);
                CHECK(same);
                compared++;
            }
            /* the density integrates to about 1 over a wide grid */
            if (n == 700 && nx == 33) {
                double sum = 0;
                for (int i = 0; i < nx * ny; i++) sum += ref[i];
                sum *= (gx[1] - gx[0]) * (gy[1] - gy[0]);
                CHECK(sum > 0.8 && sum < 1.05);
            }
        }
    printf("       %d kde2d grids compared\n", compared);
}

TEST_MAIN(TEST_CASE(test_levels), TEST_CASE(test_coverage), TEST_CASE(test_paint_and_convert),
          TEST_CASE(test_plots), TEST_CASE(test_exp), TEST_CASE(test_kde2d))
