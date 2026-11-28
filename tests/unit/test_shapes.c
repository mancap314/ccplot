/* SPDX-License-Identifier: MIT */
#include "raster/shapes.h"
#include "raster/text.h"
#include "test.h"
#include "golden.h"

#include <stdio.h>

static const cc_rgba WHITE = { 1, 1, 1, 1 };
static const cc_rgba BLACK = { 0, 0, 0, 1 };
static const cc_rgba NONE = { 0, 0, 0, 0 };

static double alpha_sum(const CcCanvas *cv)
{
    double a = 0;
    for (int i = 0; i < cv->width * cv->height; i++) a += cv->px[i * 4 + 3];
    return a;
}

/* Area painted by symbol pch with the given colours (transparent canvas). */
static double symbol_area(int pch, double size, double lwd, cc_rgba col, cc_rgba fill)
{
    CcCanvas *cv = cc_canvas_new(100, 100);
    cc_canvas_point(cv, pch, 50.3, 49.6, size, lwd, col, fill);
    double a = alpha_sum(cv);
    cc_canvas_free(cv);
    return a;
}

static void test_invalid_pch(void)
{
    CcCanvas *cv = cc_canvas_new(10, 10);
    REQUIRE(cv != NULL);
    CHECK_EQ_INT(cc_canvas_point(cv, -1, 5, 5, 8, 1, BLACK, BLACK), -1);
    CHECK_EQ_INT(cc_canvas_point(cv, 26, 5, 5, 8, 1, BLACK, BLACK), -1);
    CHECK_EQ_INT(cc_canvas_point(cv, 19, 5, 5, 0, 1, BLACK, BLACK), -1);
    CHECK_NEAR(alpha_sum(cv), 0, 0);
    cc_canvas_free(cv);
}

static void test_symbol_areas(void)
{
    const double size = 40, R = 0.375 * size, disc = CC_PI * R * R;
    /* 21..25 are scaled so that their filled area equals the circle's. */
    /* Circles lose ~0.3% to curve flattening (chords lie ~0.03 px inside the
     * arc); the polygonal symbols are exact. */
    CHECK_NEAR(symbol_area(21, size, 0, NONE, BLACK), disc, disc * 0.005);
    for (int pch = 22; pch <= 25; pch++)
        CHECK_NEAR(symbol_area(pch, size, 0, NONE, BLACK), disc, disc * 1e-4);
    /* 15: square of half-side R; 16: disc of radius R (no border). */
    CHECK_NEAR(symbol_area(15, size, 1, BLACK, NONE), 4 * R * R, 1e-2);
    CHECK_NEAR(symbol_area(16, size, 1, BLACK, NONE), disc, disc * 0.005);
    /* 19 has a border: radius grows by lwd / 2. */
    CHECK_NEAR(symbol_area(19, size, 2, BLACK, NONE), CC_PI * (R + 1) * (R + 1), disc * 0.005);
    /* 20 is the small dot, radius 0.25 size (plus border). */
    CHECK_NEAR(symbol_area(20, size, 0, BLACK, NONE), CC_PI * 10 * 10, CC_PI * 100 * 0.005);
    /* 0: open square outline of half-side R, width 1, round joins (each outer
     * corner loses (1 - pi/4) * 0.5^2) */
    CHECK_NEAR(symbol_area(0, size, 1, BLACK, NONE),
               (2 * R + 1) * (2 * R + 1) - (2 * R - 1) * (2 * R - 1) - (1 - CC_PI / 4), 0.02);
    /* outline symbols ignore the fill colour */
    CHECK_NEAR(symbol_area(1, size, 1, NONE, BLACK), 0, 1e-9);
}

static void test_triangles_point_up_and_down(void)
{
    /* For pch 24 (up) the ink is heavier below the centre, and vice versa.
     * With R's triangle placement the split is about 1.25 : 1. */
    for (int k = 0; k < 2; k++) {
        CcCanvas *cv = cc_canvas_new(100, 100);
        REQUIRE(cv != NULL);
        cc_canvas_point(cv, k ? 25 : 24, 50, 50, 60, 0, NONE, BLACK);
        double top = 0, bottom = 0;
        for (int y = 0; y < 100; y++)
            for (int x = 0; x < 100; x++) {
                double a = cv->px[(y * 100 + x) * 4 + 3];
                if (y < 50) top += a; else bottom += a;
            }
        if (k == 0) CHECK(bottom > top * 1.2);
        else CHECK(top > bottom * 1.2);
        cc_canvas_free(cv);
    }
}

static void test_golden_shapes(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    CcCanvas *cv = cc_canvas_new(390, 200);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);
    cc_rgba red = { 0.95f, 0.3f, 0.25f, 1 }, navy = { 0.1f, 0.15f, 0.4f, 1 };
    cc_rgba grey = { 0.4f, 0.4f, 0.4f, 1 };
    for (int pch = 0; pch <= 25; pch++) {
        int row = pch / 13, colm = pch % 13;
        double x = 18 + 29 * colm, y = 30 + 85 * row;
        /* large (like ggplot size 5) and small (ggplot default size 1.5) */
        cc_canvas_point(cv, pch, x, y, 20, 1.3, navy, red);
        cc_canvas_point(cv, pch, x, y + 34, 7, 0.95, navy, red);
        char num[4];
        snprintf(num, sizeof num, "%d", pch);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, 10, 1.0, num, x, y + 58, 0.5, 0, 0, grey);
    }
    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("shapes", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_canvas_free(cv);
    cc_fontset_free(fs);
}

TEST_MAIN(TEST_CASE(test_invalid_pch),
          TEST_CASE(test_symbol_areas),
          TEST_CASE(test_triangles_point_up_and_down),
          TEST_CASE(test_golden_shapes))
