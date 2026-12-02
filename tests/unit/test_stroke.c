/* SPDX-License-Identifier: MIT */
#include "raster/stroke.h"
#include "test.h"
#include "golden.h"

static const cy_rgba WHITE = { 1, 1, 1, 1 };

/* Area covered by stroking `in` (device space), via the rasterizer. */
static double stroke_area(const cy_polyset *in, double width, cy_line_cap cap,
                          cy_line_join join)
{
    cy_polyset out;
    cy_mask m;
    cy_polyset_init(&out);
    cy_mask_init(&m);
    cy_stroke_polyset(in, width, cap, join, 10.0, &out);
    cy_rect clip = { -1000, -1000, 1000, 1000 };
    double sum = 0;
    if (cy_raster_coverage(&out, clip, CY_FILL_NONZERO, &m) == 1)
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) sum += m.cov[(size_t)y * m.stride + x];
    cy_mask_free(&m);
    cy_polyset_free(&out);
    return sum;
}

static void line(cy_polyset *s, double x0, double y0, double x1, double y1)
{
    cy_polyset_begin(s);
    cy_polyset_add(s, (cy_pt){ x0, y0 });
    cy_polyset_add(s, (cy_pt){ x1, y1 });
}

static void test_cap_areas(void)
{
    cy_polyset s;
    cy_polyset_init(&s);
    line(&s, 10.3, 10.6, 50.3, 10.6); /* length 40, off-grid */
    CHECK_NEAR(stroke_area(&s, 4, CY_CAP_BUTT, CY_JOIN_ROUND), 160.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 4, CY_CAP_SQUARE, CY_JOIN_ROUND), 176.0, 1e-3);
    /* round: 160 + pi r^2, minus the circle's flattening deficit */
    CHECK_NEAR(stroke_area(&s, 4, CY_CAP_ROUND, CY_JOIN_ROUND), 160.0 + CY_PI * 4, 0.05);

    /* Diagonal line: area is rotation invariant. */
    cy_polyset_reset(&s);
    line(&s, 5, 5, 5 + 30 * cos(0.6), 5 + 30 * sin(0.6));
    CHECK_NEAR(stroke_area(&s, 3, CY_CAP_BUTT, CY_JOIN_ROUND), 90.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 3, CY_CAP_SQUARE, CY_JOIN_ROUND), 99.0, 1e-3);
    cy_polyset_free(&s);
}

static void test_zero_length_dots(void)
{
    cy_polyset s;
    cy_polyset_init(&s);
    cy_polyset_begin(&s);
    cy_polyset_add(&s, (cy_pt){ 20.5, 20.5 });
    CHECK_NEAR(stroke_area(&s, 6, CY_CAP_ROUND, CY_JOIN_ROUND), CY_PI * 9, 0.05);
    CHECK_NEAR(stroke_area(&s, 6, CY_CAP_SQUARE, CY_JOIN_ROUND), 36.0, 1e-3);
    CHECK_NEAR(stroke_area(&s, 6, CY_CAP_BUTT, CY_JOIN_ROUND), 0.0, 1e-9);
    cy_polyset_free(&s);
}

static void test_scaled_width(void)
{
    /* User width 2 under scale 3 -> device width 6. */
    CyCanvas *cv = cy_canvas_new(100, 40);
    REQUIRE(cv != NULL);
    cy_canvas_scale(cv, 3, 3);
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 5, 6);
    cy_path_line_to(&p, 25, 6);
    cy_stroke_style st = cy_stroke_style_default(2);
    st.cap = CY_CAP_BUTT;
    cy_rgba black = { 0, 0, 0, 1 };
    cy_canvas_stroke_path(cv, &p, &st, black);
    double alpha = 0;
    for (int i = 0; i < 100 * 40; i++) alpha += cv->px[i * 4 + 3];
    CHECK_NEAR(alpha, 60.0 * 6.0, 1e-2);
    cy_path_free(&p);
    cy_canvas_free(cv);
}

static void test_golden_caps(void)
{
    CyCanvas *cv = cy_canvas_new(200, 130);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, WHITE);
    CyPath p;
    cy_path_init(&p);
    cy_rgba ink = { 0.2f, 0.3f, 0.5f, 1 }, red = { 0.9f, 0.1f, 0.1f, 1 };
    cy_line_cap caps[3] = { CY_CAP_BUTT, CY_CAP_ROUND, CY_CAP_SQUARE };
    cy_stroke_style thin = cy_stroke_style_default(1);

    for (int i = 0; i < 3; i++) {
        double y = 22 + 30 * i;
        cy_stroke_style st = cy_stroke_style_default(16);
        st.cap = caps[i];
        cy_path_reset(&p);
        cy_path_move_to(&p, 30, y);
        cy_path_line_to(&p, 110, y);
        cy_canvas_stroke_path(cv, &p, &st, ink);
        cy_canvas_stroke_path(cv, &p, &thin, red); /* the geometric path */
    }

    /* Diagonal strokes with each cap, and hairlines of decreasing width. */
    for (int i = 0; i < 3; i++) {
        cy_stroke_style st = cy_stroke_style_default(7);
        st.cap = caps[i];
        cy_path_reset(&p);
        cy_path_move_to(&p, 135 + 20 * i, 15);
        cy_path_line_to(&p, 150 + 20 * i, 75);
        cy_canvas_stroke_path(cv, &p, &st, ink);
    }
    double widths[5] = { 2.0, 1.0, 0.5, 0.25, 0.1 };
    for (int i = 0; i < 5; i++) {
        cy_stroke_style st = cy_stroke_style_default(widths[i]);
        cy_path_reset(&p);
        cy_path_move_to(&p, 20, 100 + 5 * i);
        cy_path_line_to(&p, 190, 104 + 5 * i);
        cy_canvas_stroke_path(cv, &p, &st, ink);
    }

    /* Zero-length sub-paths drawn as dots (round and square caps). */
    cy_stroke_style dot = cy_stroke_style_default(10);
    cy_path_reset(&p);
    cy_path_move_to(&p, 135, 90);
    cy_path_line_to(&p, 135, 90);
    cy_canvas_stroke_path(cv, &p, &dot, red);
    dot.cap = CY_CAP_SQUARE;
    cy_path_reset(&p);
    cy_path_move_to(&p, 155, 90);
    cy_path_line_to(&p, 155, 90);
    cy_canvas_stroke_path(cv, &p, &dot, red);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("stroke_caps", img->pixels, img->width, img->height, img->stride);
    cy_image_free(img);
    cy_path_free(&p);
    cy_canvas_free(cv);
}

static double stroke_area_ml(const cy_polyset *in, double width, cy_line_cap cap,
                             cy_line_join join, double ml)
{
    cy_polyset out;
    cy_mask m;
    cy_polyset_init(&out);
    cy_mask_init(&m);
    cy_stroke_polyset(in, width, cap, join, ml, &out);
    cy_rect clip = { -1000, -1000, 1000, 1000 };
    double sum = 0;
    if (cy_raster_coverage(&out, clip, CY_FILL_NONZERO, &m) == 1)
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) sum += m.cov[(size_t)y * m.stride + x];
    cy_mask_free(&m);
    cy_polyset_free(&out);
    return sum;
}

static void test_join_areas(void)
{
    /* L-shape (0,0)-(20,0)-(20,20), width 4, butt caps. Union of the two
     * segment rectangles = 156; the outer corner adds: bevel triangle 2,
     * mitre square 4, round quarter disc pi. Drawn in both directions. */
    for (int rev = 0; rev < 2; rev++) {
        cy_polyset s;
        cy_polyset_init(&s);
        cy_pt L[3] = { { 0.5, 0.5 }, { 20.5, 0.5 }, { 20.5, 20.5 } };
        cy_polyset_begin(&s);
        for (int i = 0; i < 3; i++) cy_polyset_add(&s, L[rev ? 2 - i : i]);
        CHECK_NEAR(stroke_area_ml(&s, 4, CY_CAP_BUTT, CY_JOIN_BEVEL, 10), 158.0, 1e-3);
        CHECK_NEAR(stroke_area_ml(&s, 4, CY_CAP_BUTT, CY_JOIN_MITER, 10), 160.0, 1e-3);
        CHECK_NEAR(stroke_area_ml(&s, 4, CY_CAP_BUTT, CY_JOIN_ROUND, 10), 156.0 + CY_PI, 0.02);
        /* mitre ratio at 90 degrees is sqrt(2): a limit of 1.2 falls back to bevel */
        CHECK_NEAR(stroke_area_ml(&s, 4, CY_CAP_BUTT, CY_JOIN_MITER, 1.2), 158.0, 1e-3);
        cy_polyset_free(&s);
    }
}

static void test_closed_ring_areas(void)
{
    cy_polyset s;
    cy_polyset_init(&s);
    cy_pt sq[4] = { { 10, 10 }, { 20, 10 }, { 20, 20 }, { 10, 20 } };
    cy_polyset_begin(&s);
    for (int i = 0; i < 4; i++) cy_polyset_add(&s, sq[i]);
    cy_polyset_set_closed(&s, 1);
    /* width 2: mitre ring = 12x12 - 8x8 = 80; round = 140 + pi - 64 */
    CHECK_NEAR(stroke_area_ml(&s, 2, CY_CAP_BUTT, CY_JOIN_MITER, 10), 80.0, 1e-3);
    CHECK_NEAR(stroke_area_ml(&s, 2, CY_CAP_BUTT, CY_JOIN_ROUND, 10), 76.0 + CY_PI, 0.02);
    CHECK_NEAR(stroke_area_ml(&s, 2, CY_CAP_BUTT, CY_JOIN_BEVEL, 10), 78.0, 1e-3);
    cy_polyset_free(&s);
}

/* A translucent self-crossing stroke never paints any pixel twice. */
static void test_no_double_alpha(void)
{
    CyCanvas *cv = cy_canvas_new(80, 80);
    REQUIRE(cv != NULL);
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 10, 10);
    cy_path_line_to(&p, 70, 70);
    cy_path_line_to(&p, 70, 10);
    cy_path_line_to(&p, 10, 70);   /* crosses the first segment */
    cy_path_line_to(&p, 12, 12);   /* sharp hairpin */
    cy_path_move_to(&p, 40, 5);    /* second sub-path crossing the first */
    cy_path_line_to(&p, 40, 75);
    cy_stroke_style st = cy_stroke_style_default(6);
    cy_rgba c = { 0, 0, 0, 0.5f };
    cy_canvas_stroke_path(cv, &p, &st, c);
    float maxa = 0;
    double total = 0;
    for (int i = 0; i < 80 * 80; i++) {
        if (cv->px[i * 4 + 3] > maxa) maxa = cv->px[i * 4 + 3];
        total += cv->px[i * 4 + 3];
    }
    CHECK_NEAR(maxa, 0.5, 1e-5);
    CHECK(total > 100); /* something was drawn */
    cy_path_free(&p);
    cy_canvas_free(cv);
}

static void test_golden_joins(void)
{
    CyCanvas *cv = cy_canvas_new(240, 170);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, WHITE);
    CyPath p;
    cy_path_init(&p);
    cy_rgba ink = { 0.2f, 0.3f, 0.5f, 1 }, red = { 0.9f, 0.1f, 0.1f, 1 };
    cy_stroke_style thin = cy_stroke_style_default(1);
    cy_line_join joins[3] = { CY_JOIN_MITER, CY_JOIN_ROUND, CY_JOIN_BEVEL };

    /* Zig-zags with decreasing angles, one row per join type. */
    for (int j = 0; j < 3; j++) {
        cy_stroke_style st = cy_stroke_style_default(9);
        st.join = joins[j];
        st.cap = CY_CAP_BUTT;
        double y = 30 + 45 * j;
        cy_path_reset(&p);
        cy_path_move_to(&p, 12, y + 12);
        double x = 12;
        double dx[5] = { 22, 16, 10, 6, 3 };
        for (int k = 0; k < 5; k++) {
            x += dx[k];
            cy_path_line_to(&p, x, y - 14);
            x += dx[k];
            cy_path_line_to(&p, x, y + 12);
        }
        cy_canvas_stroke_path(cv, &p, &st, ink);
        cy_canvas_stroke_path(cv, &p, &thin, red);
    }

    /* Closed pentagram (self-intersecting) with mitre joins and limit 10. */
    cy_path_reset(&p);
    for (int i = 0; i < 5; i++) {
        double a = -CY_PI / 2 + i * 4 * CY_PI / 5;
        double px = 185 + 38 * cos(a), py = 50 + 38 * sin(a);
        if (i == 0) cy_path_move_to(&p, px, py);
        else cy_path_line_to(&p, px, py);
    }
    cy_path_close(&p);
    cy_stroke_style star = cy_stroke_style_default(5);
    star.join = CY_JOIN_MITER;
    cy_canvas_stroke_path(cv, &p, &star, ink);

    /* Translucent thick curve crossing itself (cubic loop). */
    cy_path_reset(&p);
    cy_path_move_to(&p, 140, 160);
    cy_path_cubic_to(&p, 260, 60, 120, 60, 230, 160);
    cy_stroke_style loop = cy_stroke_style_default(12);
    cy_rgba green = { 0.1f, 0.6f, 0.3f, 0.5f };
    cy_canvas_stroke_path(cv, &p, &loop, green);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("stroke_joins", img->pixels, img->width, img->height, img->stride);
    cy_image_free(img);
    cy_path_free(&p);
    cy_canvas_free(cv);
}

static void test_linetype_parsing(void)
{
    cy_stroke_style st = cy_stroke_style_default(2);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "dashed"), 0);
    CHECK_EQ_INT(st.ndash, 2);
    CHECK_NEAR(st.dashes[0], 8, 0);
    CHECK_NEAR(st.dashes[1], 8, 0);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "4"), 0); /* "4" = dotdash */
    CHECK_EQ_INT(st.ndash, 4);
    CHECK_NEAR(st.dashes[2], 8, 0);
    st.width = 0.5; /* unit is at least 1 */
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "F5"), 0);
    CHECK_NEAR(st.dashes[0], 15, 0);
    CHECK_NEAR(st.dashes[1], 5, 0);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "solid"), 0);
    CHECK_EQ_INT(st.ndash, 0);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "blank"), 1);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "0"), 1);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "4x"), -1);
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "123"), -1);  /* odd length */
    CHECK_EQ_INT(cy_stroke_set_linetype(&st, "40"), -1);   /* zero digit */
    CHECK_EQ_INT(st.ndash, 0);
}

static double contour_length(const cy_polyset *s, int c)
{
    const cy_pt *p = s->pts + s->starts[c];
    int n = cy_polyset_contour_len(s, c);
    double L = 0;
    for (int i = 0; i + 1 < n; i++) L += hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
    return L;
}

static void test_dash_geometry(void)
{
    cy_polyset s, d;
    cy_polyset_init(&s);
    cy_polyset_init(&d);
    /* polyline of total length 100 with a vertex at 37 */
    cy_polyset_begin(&s);
    cy_polyset_add(&s, (cy_pt){ 0, 0 });
    cy_polyset_add(&s, (cy_pt){ 37, 0 });
    cy_polyset_add(&s, (cy_pt){ 37, 63 });
    double pat[2] = { 10, 5 };
    cy_dash_polyset(&s, pat, 2, 0, &d);
    CHECK_EQ_INT(d.ncont, 7); /* dashes start at 0, 15, ..., 90 */
    double on = 0;
    for (int c = 0; c < d.ncont; c++) on += contour_length(&d, c);
    CHECK_NEAR(on, 70, 1e-9);
    /* the dash covering 30..40 bends round the vertex at 37 */
    CHECK_EQ_INT(cy_polyset_contour_len(&d, 2), 3);

    /* offset 12: starts 3 units into the gap */
    cy_polyset_reset(&d);
    cy_dash_polyset(&s, pat, 2, 12, &d);
    CHECK_NEAR(d.pts[d.starts[0]].x, 3, 1e-9);

    /* closed square of perimeter 40 with [10,10]: 2 dashes of 10 */
    cy_polyset_reset(&s);
    cy_polyset_reset(&d);
    cy_pt sq[4] = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
    cy_polyset_begin(&s);
    for (int i = 0; i < 4; i++) cy_polyset_add(&s, sq[i]);
    cy_polyset_set_closed(&s, 1);
    double pat2[2] = { 10, 10 };
    cy_dash_polyset(&s, pat2, 2, 0, &d);
    CHECK_EQ_INT(d.ncont, 2);
    CHECK_EQ_INT(d.closed[0], 0);
    cy_polyset_free(&s);
    cy_polyset_free(&d);
}

static void test_golden_dashes(void)
{
    CyCanvas *cv = cy_canvas_new(260, 190);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, WHITE);
    CyPath p;
    cy_path_init(&p);
    cy_rgba ink = { 0.1f, 0.1f, 0.1f, 1 };
    const char *ltys[6] = { "solid", "dashed", "dotted", "dotdash", "longdash", "twodash" };
    double widths[4] = { 0.5, 1, 2, 4 };
    /* every R line type at four widths, butt caps (ggplot's line default) */
    for (int i = 0; i < 6; i++) {
        for (int w = 0; w < 4; w++) {
            cy_stroke_style st = cy_stroke_style_default(widths[w]);
            st.cap = CY_CAP_BUTT;
            REQUIRE(cy_stroke_set_linetype(&st, ltys[i]) == 0);
            double y = 10 + 22 * i + 4.5 * w;
            cy_path_reset(&p);
            cy_path_move_to(&p, 8, y);
            cy_path_line_to(&p, 160, y);
            cy_canvas_stroke_path(cv, &p, &st, ink);
        }
    }
    /* dashed circle and a dotted zig-zag with round caps (dots) */
    cy_rgba blue = { 0.1f, 0.3f, 0.8f, 1 };
    cy_stroke_style st = cy_stroke_style_default(2);
    REQUIRE(cy_stroke_set_linetype(&st, "dashed") == 0);
    cy_path_reset(&p);
    cy_path_circle(&p, 210, 50, 35);
    cy_canvas_stroke_path(cv, &p, &st, blue);

    cy_stroke_style dots = cy_stroke_style_default(3);
    REQUIRE(cy_stroke_set_linetype(&dots, "13") == 0);
    dots.dashes[0] = 0.001; /* near-zero dash + round cap = dot */
    cy_path_reset(&p);
    cy_path_move_to(&p, 175, 170);
    cy_path_line_to(&p, 195, 115);
    cy_path_line_to(&p, 215, 170);
    cy_path_line_to(&p, 235, 115);
    cy_path_line_to(&p, 252, 170);
    cy_canvas_stroke_path(cv, &p, &dots, blue);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("stroke_dashes", img->pixels, img->width, img->height, img->stride);
    cy_image_free(img);
    cy_path_free(&p);
    cy_canvas_free(cv);
}

TEST_MAIN(TEST_CASE(test_cap_areas),
          TEST_CASE(test_linetype_parsing),
          TEST_CASE(test_dash_geometry),
          TEST_CASE(test_golden_dashes),
          TEST_CASE(test_join_areas),
          TEST_CASE(test_closed_ring_areas),
          TEST_CASE(test_no_double_alpha),
          TEST_CASE(test_golden_joins),
          TEST_CASE(test_zero_length_dots),
          TEST_CASE(test_scaled_width),
          TEST_CASE(test_golden_caps))
