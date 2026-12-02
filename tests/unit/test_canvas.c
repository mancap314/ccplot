/* SPDX-License-Identifier: MIT */
#include "raster/canvas.h"
#include "test.h"

static void test_clear_and_to_image(void)
{
    CyCanvas *cv = cy_canvas_new(4, 3);
    REQUIRE(cv != NULL);
    cy_rgba c = { 1.0f, 0.5f, 0.0f, 0.5f };
    cy_canvas_clear(cv, c);
    CHECK_NEAR(cv->px[0], 0.5, 1e-6);  /* premultiplied */
    CHECK_NEAR(cv->px[1], 0.25, 1e-6);
    CHECK_NEAR(cv->px[3], 0.5, 1e-6);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    const uint8_t *p = img->pixels + (2 * img->stride) + 3 * 4; /* last pixel */
    CHECK_EQ_INT(p[0], 255);
    CHECK_EQ_INT(p[1], 128);
    CHECK_EQ_INT(p[2], 0);
    CHECK_EQ_INT(p[3], 128);
    cy_image_free(img);
    cy_canvas_free(cv);
}

static void test_transparent_pixels_are_zero(void)
{
    CyCanvas *cv = cy_canvas_new(2, 2);
    REQUIRE(cv != NULL);
    cy_rgba c = { 0.3f, 0.6f, 0.9f, 0.0f };
    cy_canvas_clear(cv, c);
    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    int nonzero = 0;
    for (int i = 0; i < 16; i++) nonzero |= img->pixels[i];
    CHECK_EQ_INT(nonzero, 0);
    cy_image_free(img);
    cy_canvas_free(cv);
}

static void test_transform_stack(void)
{
    CyCanvas *cv = cy_canvas_new(100, 100);
    REQUIRE(cv != NULL);
    cy_canvas_translate(cv, 10, 20);
    CHECK(cy_canvas_save(cv) == 0);
    cy_canvas_scale(cv, 2, 3);
    cy_pt p = cy_affine_apply(cy_canvas_state(cv)->m, (cy_pt){ 1, 1 });
    CHECK_NEAR(p.x, 12, 1e-12);
    CHECK_NEAR(p.y, 23, 1e-12);

    cy_canvas_rotate_deg(cv, 90); /* user +x maps to screen up (before scale) */
    p = cy_affine_apply(cy_canvas_state(cv)->m, (cy_pt){ 1, 0 });
    CHECK_NEAR(p.x, 10, 1e-12);
    CHECK_NEAR(p.y, 17, 1e-12);

    CHECK(cy_canvas_restore(cv) == 0);
    p = cy_affine_apply(cy_canvas_state(cv)->m, (cy_pt){ 1, 1 });
    CHECK_NEAR(p.x, 11, 1e-12);
    CHECK_NEAR(p.y, 21, 1e-12);
    CHECK(cy_canvas_restore(cv) == -1); /* underflow */
    cy_canvas_free(cv);
}

static void test_clip_intersection(void)
{
    CyCanvas *cv = cy_canvas_new(100, 50);
    REQUIRE(cv != NULL);
    cy_rect r = cy_canvas_state(cv)->clip;
    CHECK(r.x0 == 0 && r.y0 == 0 && r.x1 == 100 && r.y1 == 50);

    cy_canvas_save(cv);
    cy_canvas_translate(cv, 10, 0);
    cy_canvas_clip_rect(cv, -20, 5, 30, 80);
    r = cy_canvas_state(cv)->clip;
    CHECK_NEAR(r.x0, 0, 0);
    CHECK_NEAR(r.y0, 5, 0);
    CHECK_NEAR(r.x1, 40, 0);
    CHECK_NEAR(r.y1, 50, 0);
    cy_canvas_clip_rect(cv, 50, 0, 60, 10); /* disjoint -> empty */
    CHECK(cy_rect_empty(cy_canvas_state(cv)->clip));
    cy_canvas_restore(cv);
    CHECK(!cy_rect_empty(cy_canvas_state(cv)->clip));
    cy_canvas_free(cv);
}

static void test_save_overflow(void)
{
    CyCanvas *cv = cy_canvas_new(1, 1);
    REQUIRE(cv != NULL);
    int ok = 0;
    while (cy_canvas_save(cv) == 0) ok++;
    CHECK_EQ_INT(ok, CY_CANVAS_MAX_DEPTH - 1);
    cy_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_clear_and_to_image),
          TEST_CASE(test_transparent_pixels_are_zero),
          TEST_CASE(test_transform_stack),
          TEST_CASE(test_clip_intersection),
          TEST_CASE(test_save_overflow))
