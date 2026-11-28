/* SPDX-License-Identifier: MIT */
#include "raster/canvas.h"
#include "test.h"
#include "golden.h"

static const cc_rgba WHITE = { 1, 1, 1, 1 };

static const uint8_t *pix(const CcImage *img, int x, int y)
{
    return img->pixels + (size_t)y * img->stride + x * 4;
}

static void test_exact_pixel_values(void)
{
    CcCanvas *cv = cc_canvas_new(10, 10);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, 2, 2, 4.5, 4); /* x in [2, 6.5]: column 6 half covered */
    cc_rgba red = { 1, 0, 0, 1 };
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, red);

    cc_path_reset(&p);
    cc_path_rect(&p, 0, 8, 10, 2);
    cc_rgba blue50 = { 0, 0, 1, 0.5f };
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, blue50);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    const uint8_t *in = pix(img, 3, 3), *half = pix(img, 6, 3), *out = pix(img, 8, 3);
    CHECK(in[0] == 255 && in[1] == 0 && in[2] == 0 && in[3] == 255);
    CHECK(half[0] == 255 && half[1] == 128 && half[2] == 128 && half[3] == 255);
    CHECK(out[0] == 255 && out[1] == 255 && out[2] == 255);
    const uint8_t *b = pix(img, 4, 9); /* 50% blue over white */
    CHECK(b[0] == 128 && b[1] == 128 && b[2] == 255 && b[3] == 255);

    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

static void test_alpha_over_transparent(void)
{
    CcCanvas *cv = cc_canvas_new(4, 4); /* transparent background */
    REQUIRE(cv != NULL);
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, 0, 0, 4, 4);
    cc_rgba green = { 0, 1, 0, 0.5f };
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, green);
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, green); /* 0.5 over 0.5 = 0.75 */
    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    const uint8_t *q = pix(img, 1, 1);
    CHECK(q[0] == 0 && q[1] == 255 && q[2] == 0);
    CHECK_EQ_INT(q[3], 191);
    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

static void star(CcPath *p, double cx, double cy, double r)
{
    for (int i = 0; i < 5; i++) {
        double a = -CC_PI / 2 + i * 4 * CC_PI / 5;
        if (i == 0) cc_path_move_to(p, cx + r * cos(a), cy + r * sin(a));
        else cc_path_line_to(p, cx + r * cos(a), cy + r * sin(a));
    }
    cc_path_close(p);
}

static void test_golden_fill_basic(void)
{
    CcCanvas *cv = cc_canvas_new(240, 160);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);
    CcPath p;
    cc_path_init(&p);

    /* Venn diagram: translucent circles. */
    cc_rgba cols[3] = { { 0.9f, 0.1f, 0.1f, 0.5f }, { 0.1f, 0.7f, 0.1f, 0.5f },
                        { 0.1f, 0.2f, 0.9f, 0.5f } };
    double cx[3] = { 45, 75, 60 }, cy[3] = { 45, 45, 72 };
    for (int i = 0; i < 3; i++) {
        cc_path_reset(&p);
        cc_path_circle(&p, cx[i], cy[i], 28);
        cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, cols[i]);
    }

    /* Star: non-zero (filled centre) vs even-odd (hollow centre). */
    cc_rgba dark = { 0.15f, 0.15f, 0.3f, 1 };
    cc_path_reset(&p);
    star(&p, 145, 50, 38);
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, dark);
    cc_path_reset(&p);
    star(&p, 205, 50, 38);
    cc_canvas_fill_path(cv, &p, CC_FILL_EVENODD, dark);

    /* Rotated square through the transform. */
    cc_canvas_save(cv);
    cc_canvas_translate(cv, 45, 130);
    cc_canvas_rotate_deg(cv, 30);
    cc_path_reset(&p);
    cc_path_rect(&p, -18, -18, 36, 36);
    cc_rgba orange = { 1.0f, 0.6f, 0.1f, 1 };
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, orange);
    cc_canvas_restore(cv);

    /* Circle clipped by a fractional rectangle. */
    cc_canvas_save(cv);
    cc_canvas_clip_rect(cv, 100.5, 105.25, 140.75, 160);
    cc_path_reset(&p);
    cc_path_circle(&p, 120, 125, 25);
    cc_rgba teal = { 0.0f, 0.5f, 0.5f, 1 };
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, teal);
    cc_canvas_restore(cv);

    /* Thin slivers: anti-aliasing of near-horizontal and near-vertical edges. */
    cc_rgba black = { 0, 0, 0, 1 };
    cc_path_reset(&p);
    cc_path_move_to(&p, 160, 100);
    cc_path_line_to(&p, 235, 104);
    cc_path_line_to(&p, 160, 102);
    cc_path_close(&p);
    cc_path_move_to(&p, 170, 110);
    cc_path_line_to(&p, 174, 155);
    cc_path_line_to(&p, 172, 110);
    cc_path_close(&p);
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, black);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("fill_basic", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_exact_pixel_values),
          TEST_CASE(test_alpha_over_transparent),
          TEST_CASE(test_golden_fill_basic))
