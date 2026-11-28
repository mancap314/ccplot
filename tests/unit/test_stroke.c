/* SPDX-License-Identifier: MIT */
#include "raster/stroke.h"
#include "test.h"
#include "golden.h"

static const cc_rgba WHITE = { 1, 1, 1, 1 };

/* Area covered by stroking `in` (device space), via the rasterizer. */
static double stroke_area(const cc_polyset *in, double width, cc_line_cap cap,
                          cc_line_join join)
{
    cc_polyset out;
    cc_mask m;
    cc_polyset_init(&out);
    cc_mask_init(&m);
    cc_stroke_polyset(in, width, cap, join, 10.0, &out);
    cc_rect clip = { -1000, -1000, 1000, 1000 };
    double sum = 0;
    if (cc_raster_coverage(&out, clip, CC_FILL_NONZERO, &m) == 1)
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) sum += m.cov[(size_t)y * m.stride + x];
    cc_mask_free(&m);
    cc_polyset_free(&out);
    return sum;
}

static void line(cc_polyset *s, double x0, double y0, double x1, double y1)
{
    cc_polyset_begin(s);
    cc_polyset_add(s, (cc_pt){ x0, y0 });
    cc_polyset_add(s, (cc_pt){ x1, y1 });
}

static void test_cap_areas(void)
{
    cc_polyset s;
    cc_polyset_init(&s);
    line(&s, 10.3, 10.6, 50.3, 10.6); /* length 40, off-grid */
    CHECK_NEAR(stroke_area(&s, 4, CC_CAP_BUTT, CC_JOIN_ROUND), 160.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 4, CC_CAP_SQUARE, CC_JOIN_ROUND), 176.0, 1e-3);
    /* round: 160 + pi r^2, minus the circle's flattening deficit */
    CHECK_NEAR(stroke_area(&s, 4, CC_CAP_ROUND, CC_JOIN_ROUND), 160.0 + CC_PI * 4, 0.05);

    /* Diagonal line: area is rotation invariant. */
    cc_polyset_reset(&s);
    line(&s, 5, 5, 5 + 30 * cos(0.6), 5 + 30 * sin(0.6));
    CHECK_NEAR(stroke_area(&s, 3, CC_CAP_BUTT, CC_JOIN_ROUND), 90.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 3, CC_CAP_SQUARE, CC_JOIN_ROUND), 99.0, 1e-3);
    cc_polyset_free(&s);
}

static void test_zero_length_dots(void)
{
    cc_polyset s;
    cc_polyset_init(&s);
    cc_polyset_begin(&s);
    cc_polyset_add(&s, (cc_pt){ 20.5, 20.5 });
    CHECK_NEAR(stroke_area(&s, 6, CC_CAP_ROUND, CC_JOIN_ROUND), CC_PI * 9, 0.05);
    CHECK_NEAR(stroke_area(&s, 6, CC_CAP_SQUARE, CC_JOIN_ROUND), 36.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 6, CC_CAP_BUTT, CC_JOIN_ROUND), 0.0, 1e-9);
    cc_polyset_free(&s);
}

static void test_scaled_width(void)
{
    /* User width 2 under scale 3 -> device width 6. */
    CcCanvas *cv = cc_canvas_new(100, 40);
    REQUIRE(cv != NULL);
    cc_canvas_scale(cv, 3, 3);
    CcPath p;
    cc_path_init(&p);
    cc_path_move_to(&p, 5, 6);
    cc_path_line_to(&p, 25, 6);
    cc_stroke_style st = cc_stroke_style_default(2);
    st.cap = CC_CAP_BUTT;
    cc_rgba black = { 0, 0, 0, 1 };
    cc_canvas_stroke_path(cv, &p, &st, black);
    double alpha = 0;
    for (int i = 0; i < 100 * 40; i++) alpha += cv->px[i * 4 + 3];
    CHECK_NEAR(alpha, 60.0 * 6.0, 1e-2);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

static void test_golden_caps(void)
{
    CcCanvas *cv = cc_canvas_new(200, 130);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);
    CcPath p;
    cc_path_init(&p);
    cc_rgba ink = { 0.2f, 0.3f, 0.5f, 1 }, red = { 0.9f, 0.1f, 0.1f, 1 };
    cc_line_cap caps[3] = { CC_CAP_BUTT, CC_CAP_ROUND, CC_CAP_SQUARE };
    cc_stroke_style thin = cc_stroke_style_default(1);

    for (int i = 0; i < 3; i++) {
        double y = 22 + 30 * i;
        cc_stroke_style st = cc_stroke_style_default(16);
        st.cap = caps[i];
        cc_path_reset(&p);
        cc_path_move_to(&p, 30, y);
        cc_path_line_to(&p, 110, y);
        cc_canvas_stroke_path(cv, &p, &st, ink);
        cc_canvas_stroke_path(cv, &p, &thin, red); /* the geometric path */
    }

    /* Diagonal strokes with each cap, and hairlines of decreasing width. */
    for (int i = 0; i < 3; i++) {
        cc_stroke_style st = cc_stroke_style_default(7);
        st.cap = caps[i];
        cc_path_reset(&p);
        cc_path_move_to(&p, 135 + 20 * i, 15);
        cc_path_line_to(&p, 150 + 20 * i, 75);
        cc_canvas_stroke_path(cv, &p, &st, ink);
    }
    double widths[5] = { 2.0, 1.0, 0.5, 0.25, 0.1 };
    for (int i = 0; i < 5; i++) {
        cc_stroke_style st = cc_stroke_style_default(widths[i]);
        cc_path_reset(&p);
        cc_path_move_to(&p, 20, 100 + 5 * i);
        cc_path_line_to(&p, 190, 104 + 5 * i);
        cc_canvas_stroke_path(cv, &p, &st, ink);
    }

    /* Zero-length sub-paths drawn as dots (round and square caps). */
    cc_stroke_style dot = cc_stroke_style_default(10);
    cc_path_reset(&p);
    cc_path_move_to(&p, 135, 90);
    cc_path_line_to(&p, 135, 90);
    cc_canvas_stroke_path(cv, &p, &dot, red);
    dot.cap = CC_CAP_SQUARE;
    cc_path_reset(&p);
    cc_path_move_to(&p, 155, 90);
    cc_path_line_to(&p, 155, 90);
    cc_canvas_stroke_path(cv, &p, &dot, red);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("stroke_caps", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_cap_areas),
          TEST_CASE(test_zero_length_dots),
          TEST_CASE(test_scaled_width),
          TEST_CASE(test_golden_caps))
