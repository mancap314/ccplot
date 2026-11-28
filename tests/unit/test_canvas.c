/* SPDX-License-Identifier: MIT */
#include "raster/canvas.h"
#include "test.h"

static void test_clear_and_to_image(void)
{
    CcCanvas *cv = cc_canvas_new(4, 3);
    REQUIRE(cv != NULL);
    cc_rgba c = { 1.0f, 0.5f, 0.0f, 0.5f };
    cc_canvas_clear(cv, c);
    CHECK_NEAR(cv->px[0], 0.5, 1e-6);  /* premultiplied */
    CHECK_NEAR(cv->px[1], 0.25, 1e-6);
    CHECK_NEAR(cv->px[3], 0.5, 1e-6);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    const uint8_t *p = img->pixels + (2 * img->stride) + 3 * 4; /* last pixel */
    CHECK_EQ_INT(p[0], 255);
    CHECK_EQ_INT(p[1], 128);
    CHECK_EQ_INT(p[2], 0);
    CHECK_EQ_INT(p[3], 128);
    cc_image_free(img);
    cc_canvas_free(cv);
}

static void test_transparent_pixels_are_zero(void)
{
    CcCanvas *cv = cc_canvas_new(2, 2);
    REQUIRE(cv != NULL);
    cc_rgba c = { 0.3f, 0.6f, 0.9f, 0.0f };
    cc_canvas_clear(cv, c);
    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    int nonzero = 0;
    for (int i = 0; i < 16; i++) nonzero |= img->pixels[i];
    CHECK_EQ_INT(nonzero, 0);
    cc_image_free(img);
    cc_canvas_free(cv);
}

static void test_transform_stack(void)
{
    CcCanvas *cv = cc_canvas_new(100, 100);
    REQUIRE(cv != NULL);
    cc_canvas_translate(cv, 10, 20);
    CHECK(cc_canvas_save(cv) == 0);
    cc_canvas_scale(cv, 2, 3);
    cc_pt p = cc_affine_apply(cc_canvas_state(cv)->m, (cc_pt){ 1, 1 });
    CHECK_NEAR(p.x, 12, 1e-12);
    CHECK_NEAR(p.y, 23, 1e-12);

    cc_canvas_rotate_deg(cv, 90); /* user +x maps to screen up (before scale) */
    p = cc_affine_apply(cc_canvas_state(cv)->m, (cc_pt){ 1, 0 });
    CHECK_NEAR(p.x, 10, 1e-12);
    CHECK_NEAR(p.y, 17, 1e-12);

    CHECK(cc_canvas_restore(cv) == 0);
    p = cc_affine_apply(cc_canvas_state(cv)->m, (cc_pt){ 1, 1 });
    CHECK_NEAR(p.x, 11, 1e-12);
    CHECK_NEAR(p.y, 21, 1e-12);
    CHECK(cc_canvas_restore(cv) == -1); /* underflow */
    cc_canvas_free(cv);
}

static void test_clip_intersection(void)
{
    CcCanvas *cv = cc_canvas_new(100, 50);
    REQUIRE(cv != NULL);
    cc_rect r = cc_canvas_state(cv)->clip;
    CHECK(r.x0 == 0 && r.y0 == 0 && r.x1 == 100 && r.y1 == 50);

    cc_canvas_save(cv);
    cc_canvas_translate(cv, 10, 0);
    cc_canvas_clip_rect(cv, -20, 5, 30, 80);
    r = cc_canvas_state(cv)->clip;
    CHECK_NEAR(r.x0, 0, 0);
    CHECK_NEAR(r.y0, 5, 0);
    CHECK_NEAR(r.x1, 40, 0);
    CHECK_NEAR(r.y1, 50, 0);
    cc_canvas_clip_rect(cv, 50, 0, 60, 10); /* disjoint -> empty */
    CHECK(cc_rect_empty(cc_canvas_state(cv)->clip));
    cc_canvas_restore(cv);
    CHECK(!cc_rect_empty(cc_canvas_state(cv)->clip));
    cc_canvas_free(cv);
}

static void test_save_overflow(void)
{
    CcCanvas *cv = cc_canvas_new(1, 1);
    REQUIRE(cv != NULL);
    int ok = 0;
    while (cc_canvas_save(cv) == 0) ok++;
    CHECK_EQ_INT(ok, CC_CANVAS_MAX_DEPTH - 1);
    cc_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_clear_and_to_image),
          TEST_CASE(test_transparent_pixels_are_zero),
          TEST_CASE(test_transform_stack),
          TEST_CASE(test_clip_intersection),
          TEST_CASE(test_save_overflow))
