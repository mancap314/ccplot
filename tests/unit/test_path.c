/* SPDX-License-Identifier: MIT */
#include "raster/path.h"
#include "test.h"

static void test_basic_verbs(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 1, 2);
    cy_path_line_to(&p, 3, 4);
    cy_path_cubic_to(&p, 5, 6, 7, 8, 9, 10);
    cy_path_close(&p);
    REQUIRE(!p.oom);
    CHECK_EQ_INT(p.verbs[0], CY_VERB_MOVE);
    CHECK_EQ_INT(p.verbs[1], CY_VERB_LINE);
    CHECK_EQ_INT(p.verbs[2], CY_VERB_CUBIC);
    CHECK_EQ_INT(p.verbs[3], CY_VERB_CLOSE);
    CHECK_EQ_INT(p.npts >= 5, 1);
    CHECK_NEAR(p.pts[4].x, 9, 0);
    /* After close the current point is the sub-path start. */
    CHECK_NEAR(p.cur.x, 1, 0);
    CHECK_NEAR(p.cur.y, 2, 0);
    cy_path_free(&p);
}

static void test_consecutive_moves_collapse(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 0, 0);
    cy_path_move_to(&p, 5, 5);
    cy_path_line_to(&p, 6, 6);
    CHECK_EQ_INT(p.nverbs, 2);
    CHECK_NEAR(p.pts[0].x, 5, 0);
    cy_path_free(&p);
}

static void test_line_without_current_point(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_line_to(&p, 4, 4);
    CHECK_EQ_INT(p.verbs[0], CY_VERB_MOVE);
    CHECK_EQ_INT(p.verbs[1], CY_VERB_LINE);
    cy_path_free(&p);
}

static void test_quad_is_degree_elevated(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 0, 0);
    cy_path_quad_to(&p, 3, 3, 6, 0);
    REQUIRE(p.nverbs == 2 && p.verbs[1] == CY_VERB_CUBIC);
    CHECK_NEAR(p.pts[1].x, 2, 1e-12);
    CHECK_NEAR(p.pts[1].y, 2, 1e-12);
    CHECK_NEAR(p.pts[2].x, 4, 1e-12);
    CHECK_NEAR(p.pts[2].y, 2, 1e-12);
    cy_path_free(&p);
}

/* Every cubic of a circle has its midpoint on the circle (within 3e-4 r). */
static void test_circle_accuracy(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_circle(&p, 10, 20, 5);
    int cubics = 0;
    int k = 1; /* pts index after the move */
    for (int i = 1; i < p.nverbs; i++) {
        if (p.verbs[i] != CY_VERB_CUBIC) continue;
        cubics++;
        cy_pt a = p.pts[k - 1], b = p.pts[k], c = p.pts[k + 1], d = p.pts[k + 2];
        double mx = 0.125 * (a.x + 3 * b.x + 3 * c.x + d.x);
        double my = 0.125 * (a.y + 3 * b.y + 3 * c.y + d.y);
        CHECK_NEAR(hypot(mx - 10, my - 20), 5, 5 * 3e-4);
        k += 3;
    }
    CHECK_EQ_INT(cubics, 4);
    CHECK_EQ_INT(p.verbs[p.nverbs - 2], CY_VERB_CLOSE);
    cy_path_free(&p);
}

static void test_arc_connects_and_negative_sweep(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, 0, 0);
    cy_path_line_to(&p, 10, 0);
    cy_path_arc(&p, 10, 10, 10, -CY_PI / 2, -CY_PI); /* quarter, clockwise */
    /* move, line, connecting line to the arc start (zero length here), cubic */
    CHECK_EQ_INT(p.verbs[2], CY_VERB_LINE);
    CHECK_EQ_INT(p.verbs[3], CY_VERB_CUBIC);
    CHECK_NEAR(p.cur.x, 0, 1e-12);
    CHECK_NEAR(p.cur.y, 10, 1e-12);
    cy_path_free(&p);
}

static void test_rect_and_polygon(void)
{
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, 1, 1, 2, 3);
    cy_pt tri[3] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
    cy_path_polygon(&p, tri, 3);
    int closes = 0, moves = 0;
    for (int i = 0; i < p.nverbs; i++) {
        closes += p.verbs[i] == CY_VERB_CLOSE;
        moves += p.verbs[i] == CY_VERB_MOVE;
    }
    CHECK_EQ_INT(closes, 2);
    CHECK_EQ_INT(moves, 3); /* two sub-paths + the trailing implicit move */
    cy_path_reset(&p);
    CHECK_EQ_INT(p.nverbs, 0);
    cy_path_free(&p);
}

static void test_flatten_rect_with_transform(void)
{
    CyPath p;
    cy_polyset s;
    cy_path_init(&p);
    cy_polyset_init(&s);
    cy_path_rect(&p, 1, 1, 2, 3);
    cy_path_flatten(&p, cy_affine_scale(2, 2), CY_FLATTEN_TOL, &s);
    REQUIRE(s.ncont == 1);
    CHECK_EQ_INT(cy_polyset_contour_len(&s, 0), 4); /* no repeated start point */
    CHECK_EQ_INT(s.closed[0], 1);
    CHECK_NEAR(s.pts[2].x, 6, 0);
    CHECK_NEAR(s.pts[2].y, 8, 0);
    cy_polyset_free(&s);
    cy_path_free(&p);
}

/* Max deviation of the flattened circle (vertices and segment midpoints)
 * from the true circle stays within the tolerance. */
static void test_flatten_circle_tolerance(void)
{
    CyPath p;
    cy_polyset s;
    cy_path_init(&p);
    cy_polyset_init(&s);
    const double r = 100, tol = 0.05;
    cy_path_circle(&p, 0, 0, r);
    cy_path_flatten(&p, cy_affine_identity(), tol, &s);
    REQUIRE(s.ncont == 1);
    int n = cy_polyset_contour_len(&s, 0);
    CHECK(n > 40 && n < 400);
    double maxdev = 0;
    for (int i = 0; i < n; i++) {
        cy_pt a = s.pts[i], b = s.pts[(i + 1) % n];
        double dv = fabs(hypot(a.x, a.y) - r);
        double dm = fabs(hypot(0.5 * (a.x + b.x), 0.5 * (a.y + b.y)) - r);
        if (dv > maxdev) maxdev = dv;
        if (dm > maxdev) maxdev = dm;
    }
    /* flattening tolerance + the 4-cubic circle approximation error (2.7e-4 r) */
    CHECK(maxdev <= tol + 2.8e-4 * r);
    cy_polyset_free(&s);
    cy_path_free(&p);
}

static void test_flatten_degenerate_contours(void)
{
    CyPath p;
    cy_polyset s;
    cy_path_init(&p);
    cy_polyset_init(&s);

    cy_path_move_to(&p, 5, 5); /* bare move: no contour */
    cy_path_flatten(&p, cy_affine_identity(), 0, &s);
    CHECK_EQ_INT(s.ncont, 0);

    cy_path_reset(&p);
    cy_polyset_reset(&s);
    cy_path_move_to(&p, 5, 5);
    cy_path_line_to(&p, 5, 5); /* zero length: one 1-point contour (a dot) */
    cy_path_move_to(&p, 0, 0);
    cy_path_line_to(&p, 1, 0);
    cy_path_line_to(&p, 2, 0);
    cy_path_flatten(&p, cy_affine_identity(), 0, &s);
    REQUIRE(s.ncont == 2);
    CHECK_EQ_INT(cy_polyset_contour_len(&s, 0), 1);
    CHECK_EQ_INT(cy_polyset_contour_len(&s, 1), 3);
    CHECK_EQ_INT(s.closed[1], 0);

    /* Closed shape followed by nothing: the implicit move adds no contour. */
    cy_path_reset(&p);
    cy_polyset_reset(&s);
    cy_path_circle(&p, 0, 0, 1);
    cy_path_rect(&p, 0, 0, 1, 1);
    cy_path_flatten(&p, cy_affine_identity(), 0, &s);
    CHECK_EQ_INT(s.ncont, 2);
    cy_polyset_free(&s);
    cy_path_free(&p);
}

TEST_MAIN(TEST_CASE(test_basic_verbs),
          TEST_CASE(test_flatten_rect_with_transform),
          TEST_CASE(test_flatten_circle_tolerance),
          TEST_CASE(test_flatten_degenerate_contours),
          TEST_CASE(test_consecutive_moves_collapse),
          TEST_CASE(test_line_without_current_point),
          TEST_CASE(test_quad_is_degree_elevated),
          TEST_CASE(test_circle_accuracy),
          TEST_CASE(test_arc_connects_and_negative_sweep),
          TEST_CASE(test_rect_and_polygon))
