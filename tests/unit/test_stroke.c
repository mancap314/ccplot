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

static double stroke_area_ml(const cc_polyset *in, double width, cc_line_cap cap,
                             cc_line_join join, double ml)
{
    cc_polyset out;
    cc_mask m;
    cc_polyset_init(&out);
    cc_mask_init(&m);
    cc_stroke_polyset(in, width, cap, join, ml, &out);
    cc_rect clip = { -1000, -1000, 1000, 1000 };
    double sum = 0;
    if (cc_raster_coverage(&out, clip, CC_FILL_NONZERO, &m) == 1)
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) sum += m.cov[(size_t)y * m.stride + x];
    cc_mask_free(&m);
    cc_polyset_free(&out);
    return sum;
}

static void test_join_areas(void)
{
    /* L-shape (0,0)-(20,0)-(20,20), width 4, butt caps. Union of the two
     * segment rectangles = 156; the outer corner adds: bevel triangle 2,
     * mitre square 4, round quarter disc pi. Drawn in both directions. */
    for (int rev = 0; rev < 2; rev++) {
        cc_polyset s;
        cc_polyset_init(&s);
        cc_pt L[3] = { { 0.5, 0.5 }, { 20.5, 0.5 }, { 20.5, 20.5 } };
        cc_polyset_begin(&s);
        for (int i = 0; i < 3; i++) cc_polyset_add(&s, L[rev ? 2 - i : i]);
        CHECK_NEAR(stroke_area_ml(&s, 4, CC_CAP_BUTT, CC_JOIN_BEVEL, 10), 158.0, 1e-3);
        CHECK_NEAR(stroke_area_ml(&s, 4, CC_CAP_BUTT, CC_JOIN_MITER, 10), 160.0, 1e-3);
        CHECK_NEAR(stroke_area_ml(&s, 4, CC_CAP_BUTT, CC_JOIN_ROUND, 10), 156.0 + CC_PI, 0.02);
        /* mitre ratio at 90 degrees is sqrt(2): a limit of 1.2 falls back to bevel */
        CHECK_NEAR(stroke_area_ml(&s, 4, CC_CAP_BUTT, CC_JOIN_MITER, 1.2), 158.0, 1e-3);
        cc_polyset_free(&s);
    }
}

static void test_closed_ring_areas(void)
{
    cc_polyset s;
    cc_polyset_init(&s);
    cc_pt sq[4] = { { 10, 10 }, { 20, 10 }, { 20, 20 }, { 10, 20 } };
    cc_polyset_begin(&s);
    for (int i = 0; i < 4; i++) cc_polyset_add(&s, sq[i]);
    cc_polyset_set_closed(&s, 1);
    /* width 2: mitre ring = 12x12 - 8x8 = 80; round = 140 + pi - 64 */
    CHECK_NEAR(stroke_area_ml(&s, 2, CC_CAP_BUTT, CC_JOIN_MITER, 10), 80.0, 1e-3);
    CHECK_NEAR(stroke_area_ml(&s, 2, CC_CAP_BUTT, CC_JOIN_ROUND, 10), 76.0 + CC_PI, 0.02);
    CHECK_NEAR(stroke_area_ml(&s, 2, CC_CAP_BUTT, CC_JOIN_BEVEL, 10), 78.0, 1e-3);
    cc_polyset_free(&s);
}

/* A translucent self-crossing stroke never paints any pixel twice. */
static void test_no_double_alpha(void)
{
    CcCanvas *cv = cc_canvas_new(80, 80);
    REQUIRE(cv != NULL);
    CcPath p;
    cc_path_init(&p);
    cc_path_move_to(&p, 10, 10);
    cc_path_line_to(&p, 70, 70);
    cc_path_line_to(&p, 70, 10);
    cc_path_line_to(&p, 10, 70);   /* crosses the first segment */
    cc_path_line_to(&p, 12, 12);   /* sharp hairpin */
    cc_path_move_to(&p, 40, 5);    /* second sub-path crossing the first */
    cc_path_line_to(&p, 40, 75);
    cc_stroke_style st = cc_stroke_style_default(6);
    cc_rgba c = { 0, 0, 0, 0.5f };
    cc_canvas_stroke_path(cv, &p, &st, c);
    float maxa = 0;
    double total = 0;
    for (int i = 0; i < 80 * 80; i++) {
        if (cv->px[i * 4 + 3] > maxa) maxa = cv->px[i * 4 + 3];
        total += cv->px[i * 4 + 3];
    }
    CHECK_NEAR(maxa, 0.5, 1e-5);
    CHECK(total > 100); /* something was drawn */
    cc_path_free(&p);
    cc_canvas_free(cv);
}

static void test_golden_joins(void)
{
    CcCanvas *cv = cc_canvas_new(240, 170);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);
    CcPath p;
    cc_path_init(&p);
    cc_rgba ink = { 0.2f, 0.3f, 0.5f, 1 }, red = { 0.9f, 0.1f, 0.1f, 1 };
    cc_stroke_style thin = cc_stroke_style_default(1);
    cc_line_join joins[3] = { CC_JOIN_MITER, CC_JOIN_ROUND, CC_JOIN_BEVEL };

    /* Zig-zags with decreasing angles, one row per join type. */
    for (int j = 0; j < 3; j++) {
        cc_stroke_style st = cc_stroke_style_default(9);
        st.join = joins[j];
        st.cap = CC_CAP_BUTT;
        double y = 30 + 45 * j;
        cc_path_reset(&p);
        cc_path_move_to(&p, 12, y + 12);
        double x = 12;
        double dx[5] = { 22, 16, 10, 6, 3 };
        for (int k = 0; k < 5; k++) {
            x += dx[k];
            cc_path_line_to(&p, x, y - 14);
            x += dx[k];
            cc_path_line_to(&p, x, y + 12);
        }
        cc_canvas_stroke_path(cv, &p, &st, ink);
        cc_canvas_stroke_path(cv, &p, &thin, red);
    }

    /* Closed pentagram (self-intersecting) with mitre joins and limit 10. */
    cc_path_reset(&p);
    for (int i = 0; i < 5; i++) {
        double a = -CC_PI / 2 + i * 4 * CC_PI / 5;
        double px = 185 + 38 * cos(a), py = 50 + 38 * sin(a);
        if (i == 0) cc_path_move_to(&p, px, py);
        else cc_path_line_to(&p, px, py);
    }
    cc_path_close(&p);
    cc_stroke_style star = cc_stroke_style_default(5);
    star.join = CC_JOIN_MITER;
    cc_canvas_stroke_path(cv, &p, &star, ink);

    /* Translucent thick curve crossing itself (cubic loop). */
    cc_path_reset(&p);
    cc_path_move_to(&p, 140, 160);
    cc_path_cubic_to(&p, 260, 60, 120, 60, 230, 160);
    cc_stroke_style loop = cc_stroke_style_default(12);
    cc_rgba green = { 0.1f, 0.6f, 0.3f, 0.5f };
    cc_canvas_stroke_path(cv, &p, &loop, green);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("stroke_joins", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_cap_areas),
          TEST_CASE(test_join_areas),
          TEST_CASE(test_closed_ring_areas),
          TEST_CASE(test_no_double_alpha),
          TEST_CASE(test_golden_joins),
          TEST_CASE(test_zero_length_dots),
          TEST_CASE(test_scaled_width),
          TEST_CASE(test_golden_caps))
