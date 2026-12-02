/* SPDX-License-Identifier: MIT */
#include "raster/raster.h"
#include "test.h"

static cy_rect big_clip(void)
{
    cy_rect r = { 0, 0, 1000, 1000 };
    return r;
}

static double mask_sum(const cy_mask *m)
{
    double s = 0;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++) s += m->cov[(size_t)y * m->stride + x];
    return s;
}

static float mask_at(const cy_mask *m, int px, int py)
{
    int x = px - m->x0, y = py - m->y0;
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return 0.0f;
    return m->cov[(size_t)y * m->stride + x];
}

static void poly(cy_polyset *s, const cy_pt *p, int n)
{
    cy_polyset_begin(s);
    for (int i = 0; i < n; i++) cy_polyset_add(s, p[i]);
    cy_polyset_set_closed(s, 1);
}

static void test_fractional_rect(void)
{
    cy_polyset s;
    cy_mask m;
    cy_polyset_init(&s);
    cy_mask_init(&m);
    cy_pt r[4] = { { 2.25, 1.5 }, { 5.75, 1.5 }, { 5.75, 3.5 }, { 2.25, 3.5 } };
    poly(&s, r, 4);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 3.5 * 2.0, 1e-4);
    CHECK_NEAR(mask_at(&m, 3, 2), 1.0, 1e-5);
    CHECK_NEAR(mask_at(&m, 2, 1), 0.75 * 0.5, 1e-5);
    CHECK_NEAR(mask_at(&m, 5, 3), 0.75 * 0.5, 1e-5);
    CHECK_NEAR(mask_at(&m, 6, 2), 0.0, 1e-6);
    cy_mask_free(&m);
    cy_polyset_free(&s);
}

static void test_triangle_area_both_orientations(void)
{
    cy_pt t[3] = { { 1.3, 2.7 }, { 17.9, 5.1 }, { 6.2, 14.4 } };
    double area = 0.5 * fabs((t[1].x - t[0].x) * (t[2].y - t[0].y) -
                             (t[2].x - t[0].x) * (t[1].y - t[0].y));
    for (int rev = 0; rev < 2; rev++) {
        cy_polyset s;
        cy_mask m;
        cy_polyset_init(&s);
        cy_mask_init(&m);
        cy_pt q[3] = { t[0], rev ? t[2] : t[1], rev ? t[1] : t[2] };
        poly(&s, q, 3);
        REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_NONZERO, &m) == 1);
        CHECK_NEAR(mask_sum(&m), area, 1e-3);
        float maxc = 0;
        for (int i = 0; i < m.h * m.stride; i++) if (m.cov[i] > maxc) maxc = m.cov[i];
        CHECK(maxc <= 1.0f);
        cy_mask_free(&m);
        cy_polyset_free(&s);
    }
}

static void test_fill_rules(void)
{
    /* Two overlapping squares wound the same way: 4x4 each, overlap 2x4. */
    cy_pt a[4] = { { 0, 0 }, { 4, 0 }, { 4, 4 }, { 0, 4 } };
    cy_pt b[4] = { { 2, 0 }, { 6, 0 }, { 6, 4 }, { 2, 4 } };
    cy_polyset s;
    cy_mask m;
    cy_polyset_init(&s);
    cy_mask_init(&m);
    poly(&s, a, 4);
    poly(&s, b, 4);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 24.0, 1e-4); /* union */
    CHECK_NEAR(mask_at(&m, 3, 1), 1.0, 1e-6);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_EVENODD, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 16.0, 1e-4); /* symmetric difference */
    CHECK_NEAR(mask_at(&m, 3, 1), 0.0, 1e-6);

    /* Square with a hole wound the opposite way: a hole under both rules. */
    cy_polyset_reset(&s);
    cy_pt outer[4] = { { 0, 0 }, { 6, 0 }, { 6, 6 }, { 0, 6 } };
    cy_pt hole[4] = { { 2, 2 }, { 2, 4 }, { 4, 4 }, { 4, 2 } };
    poly(&s, outer, 4);
    poly(&s, hole, 4);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 32.0, 1e-4);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_EVENODD, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 32.0, 1e-4);
    cy_mask_free(&m);
    cy_polyset_free(&s);
}

static void test_clipping(void)
{
    cy_polyset s;
    cy_mask m;
    cy_polyset_init(&s);
    cy_mask_init(&m);

    /* Rect crossing the left edge, clipped to x >= 0. */
    cy_pt r[4] = { { -10.3, 0 }, { 4.6, 0 }, { 4.6, 2 }, { -10.3, 2 } };
    poly(&s, r, 4);
    cy_rect clip = { 0, 0, 10, 10 };
    REQUIRE(cy_raster_coverage(&s, clip, CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 4.6 * 2, 1e-4);

    /* Slanted edge crossing x = 0: visible part is a right triangle, area 8. */
    cy_polyset_reset(&s);
    cy_pt t[3] = { { -4, 0 }, { 4, 0 }, { -4, 8 } };
    poly(&s, t, 3);
    REQUIRE(cy_raster_coverage(&s, clip, CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 8.0, 1e-3);

    /* Fractional clip rectangle. */
    cy_polyset_reset(&s);
    cy_pt sq[4] = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
    poly(&s, sq, 4);
    cy_rect fc = { 1.25, 2.5, 3.75, 7.0 };
    REQUIRE(cy_raster_coverage(&s, fc, CY_FILL_NONZERO, &m) == 1);
    CHECK_NEAR(mask_sum(&m), 2.5 * 4.5, 1e-4);

    /* Shape entirely outside the clip. */
    cy_rect far = { 100, 100, 200, 200 };
    CHECK_EQ_INT(cy_raster_coverage(&s, far, CY_FILL_NONZERO, &m), 0);
    cy_mask_free(&m);
    cy_polyset_free(&s);
}

static void test_circle_area_and_robustness(void)
{
    CyPath p;
    cy_polyset s;
    cy_mask m;
    cy_path_init(&p);
    cy_polyset_init(&s);
    cy_mask_init(&m);
    cy_path_circle(&p, 50.3, 40.7, 20);
    cy_path_flatten(&p, cy_affine_identity(), CY_FLATTEN_TOL, &s);
    REQUIRE(cy_raster_coverage(&s, big_clip(), CY_FILL_NONZERO, &m) == 1);
    /* Exact area of the flattened polygon (shoelace): the chords lie inside
     * the circle, so it is slightly below pi r^2. */
    double area = 0;
    int n = cy_polyset_contour_len(&s, 0);
    for (int i = 0; i < n; i++) {
        cy_pt a = s.pts[i], b = s.pts[(i + 1) % n];
        area += a.x * b.y - b.x * a.y;
    }
    area = fabs(area) / 2;
    CHECK_NEAR(mask_sum(&m), area, 1e-3);
    CHECK_NEAR(area, CY_PI * 400, 0.05 * 2 * CY_PI * 20); /* within tol x perimeter */

    /* Huge coordinates clip without blowing up; NaN is ignored. */
    cy_polyset_reset(&s);
    cy_pt huge[3] = { { -1e9, -1e9 }, { 1e9, 5 }, { 5, 1e9 } };
    poly(&s, huge, 3);
    cy_rect clip = { 0, 0, 64, 64 };
    CHECK(cy_raster_coverage(&s, clip, CY_FILL_NONZERO, &m) >= 0);
    cy_polyset_reset(&s);
    cy_pt bad[3] = { { 0, 0 }, { NAN, 5 }, { 5, 5 } };
    poly(&s, bad, 3);
    CHECK_EQ_INT(cy_raster_coverage(&s, clip, CY_FILL_NONZERO, &m), 0);

    cy_mask_free(&m);
    cy_polyset_free(&s);
    cy_path_free(&p);
}

TEST_MAIN(TEST_CASE(test_fractional_rect),
          TEST_CASE(test_triangle_area_both_orientations),
          TEST_CASE(test_fill_rules),
          TEST_CASE(test_clipping),
          TEST_CASE(test_circle_area_and_robustness))
