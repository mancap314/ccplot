/*
 * 3D plots (Phase 13): the z position scale, coord_3d()'s projection and
 * drawing.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "grammar/build.h"
#include "grammar/plot.h"
#include "coord/view3d.h"
#include "layout/panel3d.h"
#include "layout/prims3d.h"
#include "raster/canvas.h"
#include "golden.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "persp_reference.inc"
#include "shade_reference.inc"

/* The z scale of `pz` must match the y scale of `py` (same data, same
 * settings): range, view range, breaks and labels. */
static void same_as_y(Plot *pz, Plot *py)
{
    cy_built bz, by;
    char err[200];
    REQUIRE(cy_build(pz->impl_, &bz, err, sizeof err) == 0);
    REQUIRE(cy_build(py->impl_, &by, err, sizeof err) == 0);
    CHECK(bz.has_z);
    CHECK_NEAR(bz.zs.range[0], by.ys[0].range[0], 1e-12);
    CHECK_NEAR(bz.zs.range[1], by.ys[0].range[1], 1e-12);
    CHECK_NEAR(bz.zr[0], by.yr[0][0], 1e-12);
    CHECK_NEAR(bz.zr[1], by.yr[0][1], 1e-12);
    CHECK_EQ_INT(bz.zb.n, by.yb[0].n);
    for (int i = 0; i < bz.zb.n && i < by.yb[0].n; i++) {
        CHECK_NEAR(bz.zb.pos[i], by.yb[0].pos[i], 1e-12);
        CHECK_STR_EQ(bz.zb.label[i], by.yb[0].label[i]);
    }
    cy_built_free(&bz);
    cy_built_free(&by);
    cyplot_free(pz);
    cyplot_free(py);
}

static void test_z_scale(void)
{
    cyplot_clear_error();
    {
        /* separate statements: two chains in one call's arguments may
         * interleave (the current plot is a stack) */
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "hp"))->geom_point()
                  ->scale_z_continuous(.transform = "log10", .breaks = cy_c(60, 100, 200, 300))->$$;
        Plot *py = cyplot(mtcars, aes("wt", "hp"))->geom_point()
                  ->scale_y_continuous(.transform = "log10", .breaks = cy_c(60, 100, 200, 300))->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->zlim(10, 30)->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()->scale_y_continuous(.limits = { 10, 30 })->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()
                  ->scale_z_continuous(.labels = cy_s("a", "b", "c", "d"), .breaks = cy_c(16, 18, 20, 22))->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()
                  ->scale_y_continuous(.labels = cy_s("a", "b", "c", "d"), .breaks = cy_c(16, 18, 20, 22))->$$;
        same_as_y(pz, py);
    }

    /* the title: scale name, then labs(.z), then the mapping */
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->$$;
    cy_built b;
    char err[200];
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK_STR_EQ(b.title[CY_A_Z], "qsec");
    cy_built_free(&b);
    $(p)->labs(.z = "seconds");
    CHECK_STR_EQ(p->impl_->aes_label[CY_A_Z], "seconds");
    $(p)->scale_z_continuous(.name = "quarter mile");
    CHECK_STR_EQ(p->impl_->scale_name[2], "quarter mile");
    cyplot_free(p);

    /* no z mapped: no z scale */
    p = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->$$;
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK(!b.has_z);
    cy_built_free(&b);
    cyplot_free(p);

    /* errors name the call and the argument */
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()
            ->scale_z_continuous(.sec_axis = dup_axis())->$$;
    CHECK(strstr(cyplot_last_error(), "scale_z_continuous(.sec_axis)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->scale_z_continuous(.transform = "cube")->$$;
    CHECK(strstr(cyplot_last_error(), "scale_z_continuous(.transform)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

/* coord_3d()'s transform against R's persp() matrices and trans3d()
 * projections (tools/ref/persp.R), for six views. */
static void test_persp_transform(void)
{
    for (int c = 0; c < (int)(sizeof persp_cases / sizeof *persp_cases); c++) {
        const persp_case *pc = &persp_cases[c];
        cy_view3d_params vp = { .theta = pc->theta, .phi = pc->phi, .r = pc->r, .d = pc->d,
                                .scale = pc->scale, .expand = pc->expand };
        cy_view3d v;
        cy_view3d_init(&v, &vp, persp_x, persp_y, persp_z);
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) CHECK_NEAR(v.m[i][j], pc->m[i][j], 1e-12);
        for (int k = 0; k < 4; k++) {
            double px, py, depth;
            cy_view3d_project(&v, persp_pts[k][0], persp_pts[k][1], persp_pts[k][2], &px, &py, &depth);
            CHECK_NEAR(px, pc->proj[k][0], 1e-12);
            CHECK_NEAR(py, pc->proj[k][1], 1e-12);
            CHECK(depth > 0);
        }
    }
}

/* coord_3d(): its settings, persp()'s defaults, an unexpanded box */
static void test_coord_3d(void)
{
    cyplot_clear_error();
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d()->$$;
    REQUIRE(!cyplot_failed(p));
    const cy_view3d_params *v = &p->impl_->view3d;
    CHECK_EQ_INT(p->impl_->c3d, 1);
    CHECK_NEAR(v->theta, 0, 0);
    CHECK_NEAR(v->phi, 15, 0);
    CHECK_NEAR(v->r, sqrt(3), 1e-15);
    CHECK_NEAR(v->d, 1, 0);
    CHECK_EQ_INT(v->scale, 1);
    CHECK(v->shade != v->shade);
    cy_built b;
    char err[200];
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK_NEAR(b.xr[0][0], 1.513, 1e-12); /* wt's range, unexpanded */
    CHECK_NEAR(b.xr[0][1], 5.424, 1e-12);
    CHECK_NEAR(b.zr[0], 14.5, 1e-12);
    CHECK_NEAR(b.zr[1], 22.9, 1e-12);
    cy_built_free(&b);
    /* another coordinate system replaces it */
    $(p)->coord_cartesian();
    CHECK_EQ_INT(p->impl_->c3d, 0);
    $(p)->coord_3d(.theta = 30, .phi = 20, .scale = 0, .shade = 0.5);
    CHECK_NEAR(p->impl_->view3d.theta, 30, 0);
    CHECK_EQ_INT(p->impl_->view3d.scale, 0);
    CHECK_NEAR(p->impl_->view3d.shade, 0.5, 0);
    cyplot_free(p);

    /* errors name the argument */
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->coord_3d(.r = -1)->$$;
    CHECK(strstr(cyplot_last_error(), "coord_3d(.r)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->coord_3d(.theta = INFINITY)->$$;
    CHECK(strstr(cyplot_last_error(), "coord_3d(.theta)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

static void golden_plot(const char *name, Image *img)
{
    if (!img) {
        CYT_FAIL_("render failed: %s", cyplot_last_error());
        cyplot_clear_error();
        return;
    }
    CHECK_GOLDEN(name, img->pixels, img->width, img->height, img->stride);
    image_free(img);
}

/* The 3D panel: the fitted view, the back faces, the box */
static void test_panel_3d(void)
{
    const double xr[2] = { 0, 1 }, yr[2] = { 10, 20 }, zr[2] = { -1, 1 };
    const double views[][2] = { { 0, 15 }, { 30, 30 }, { -60, 20 }, { 135, 45 }, { 200, -20 }, { 90, 80 } };
    cy_box area = { 10, 20, 410, 320 };
    for (int k = 0; k < (int)(sizeof views / sizeof *views); k++) {
        cy_view3d_params vp = { .theta = views[k][0], .phi = views[k][1], .r = sqrt(3), .d = 1, .scale = 1,
                                .expand = 1 };
        cy_frame3d f;
        cy_frame3d_init(&f, &vp, xr, yr, zr, area, 5);
        /* the box fits in the area, inset, touching it on two sides */
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (int c = 0; c < 8; c++) {
            double x, y, z, dx, dy, w;
            cy_frame3d_corner(&f, c, &x, &y, &z);
            cy_frame3d_map(&f, x, y, z, &dx, &dy, &w);
            x0 = fmin(x0, dx), x1 = fmax(x1, dx), y0 = fmin(y0, dy), y1 = fmax(y1, dy);
        }
        CHECK(x0 >= 15 - 1e-9 && x1 <= 405 + 1e-9 && y0 >= 25 - 1e-9 && y1 <= 315 + 1e-9);
        CHECK(fabs(x0 - 15) < 1e-9 || fabs(y0 - 25) < 1e-9);
        CHECK_NEAR((x0 + x1) / 2, 210, 1e-9);
        CHECK_NEAR((y0 + y1) / 2, 170, 1e-9);
        /* three back faces, never two opposite ones; the farthest corner
         * lies on all three */
        int back[6], n = 0;
        cy_frame3d_back_faces(&f, back);
        for (int j = 0; j < 6; j++) n += back[j];
        CHECK_EQ_INT(n, 3);
        for (int a = 0; a < 3; a++) CHECK(!(back[2 * a] && back[2 * a + 1]));
        int far = 0;
        double fd = -1;
        for (int c = 0; c < 8; c++) {
            double x, y, z, dx, dy, w;
            cy_frame3d_corner(&f, c, &x, &y, &z);
            cy_frame3d_map(&f, x, y, z, &dx, &dy, &w);
            if (w > fd) fd = w, far = c;
        }
        for (int a = 0; a < 3; a++) CHECK(back[2 * a + ((far >> a) & 1)]);
    }

    cyplot_clear_error();
    golden_plot("panel3d_default", cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d()->render(400, 340));
    golden_plot("panel3d_theta30",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = 30, .phi = 30)->render(400, 340));
    golden_plot("panel3d_bw_below",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = -60, .phi = -20)->theme_bw()
                    ->render(400, 340));
    golden_plot("panel3d_noscale",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = 135, .phi = 40, .scale = 0)
                    ->theme_minimal()->render(400, 340));
}

/* The 3D axes: which edges, and the theme's axis elements */
static void test_axes_3d(void)
{
    const double xr[2] = { 0, 1 }, yr[2] = { 10, 20 }, zr[2] = { -1, 1 };
    const double views[][2] = { { 0, 15 }, { 30, 30 }, { -60, 20 }, { 135, 45 }, { 200, -20 }, { 300, 60 } };
    cy_box area = { 0, 0, 400, 300 };
    for (int k = 0; k < (int)(sizeof views / sizeof *views); k++) {
        cy_view3d_params vp = { .theta = views[k][0], .phi = views[k][1], .r = sqrt(3), .d = 1, .scale = 1,
                                .expand = 1 };
        cy_frame3d f;
        cy_frame3d_init(&f, &vp, xr, yr, zr, area, 0);
        int back[6], e[3][2];
        cy_frame3d_back_faces(&f, back);
        cy_axes3d_edges(&f, e);
        for (int a = 0; a < 3; a++) CHECK_EQ_INT(e[a][0] ^ e[a][1], 1 << a); /* along its own axis */
        /* x and y on the floor wall (the ceiling from below), on faces
         * that are not walls: the front of the box */
        int zwall = back[4] ? 0 : 1;
        for (int a = 0; a < 2; a++) CHECK_EQ_INT((e[a][0] >> 2) & 1, zwall);
        CHECK(!back[2 + ((e[0][0] >> 1) & 1)]);
        CHECK(!back[(e[1][0] & 1)]);
        CHECK_EQ_INT((views[k][1] < 0) ? zwall : !zwall, 1);
        /* z between a wall and a visible face */
        CHECK(back[e[2][0] & 1] != back[2 + ((e[2][0] >> 1) & 1)]);
    }
    cyplot_clear_error();
    golden_plot("axes3d_styled",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = 40, .phi = 25)
                    ->labs(.x = "weight", .z = "quarter mile")
                    ->theme(.axis_text = element_text(.colour = "steelblue", .size = rel(0.9)),
                            .axis_title = element_text(.face = "bold"),
                            .axis_line = element_line(.colour = "grey30"))
                    ->render(420, 360));
    golden_plot("axes3d_none",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = 40, .phi = 25, .axes = 0)
                    ->render(300, 260));
}

/* Depth-sorted primitives: far to near, ties by layer then emission */
static void test_prims_sort(void)
{
    cy_prims s;
    cy_prims_init(&s);
    cy_rgba k = cy_rgba8(0, 0, 0, 255);
    s.layer = 1;
    cy_prims_point(&s, 0, 0, 2.0, 19, 5, 1, k, k);  /* 0 */
    cy_prims_point(&s, 1, 0, 3.0, 19, 5, 1, k, k);  /* 1: farthest */
    s.layer = 0;
    cy_prims_point(&s, 2, 0, 2.0, 19, 5, 1, k, k);  /* 2: ties 0, earlier layer */
    cy_prims_segment(&s, 3, 0, 4, 0, 1.0, k, 1, NULL, 0); /* 3: nearest */
    s.layer = 1;
    cy_prims_point(&s, 5, 0, 2.0, 19, 5, 1, k, k);  /* 4: ties 0, later */
    cy_prims_sort(&s);
    const double want[5] = { 1, 2, 0, 5, 3 }; /* by x, the first vertex */
    CHECK_EQ_INT(s.n, 5);
    for (int i = 0; i < 5 && i < s.n; i++) CHECK_NEAR(s.xy[2 * s.p[s.order[i]].pt], want[i], 0);
    cy_prims_free(&s);

    /* the painter's algorithm: the near square is drawn last, whatever the
     * emission order */
    CyCanvas *cv = cy_canvas_new(40, 40);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, cy_rgba8(255, 255, 255, 255));
    cy_prims_init(&s);
    const double sq[8] = { 5, 5, 35, 5, 35, 35, 5, 35 };
    cy_rgba blue = cy_rgba8(0, 0, 255, 255), red = cy_rgba8(255, 0, 0, 255), none = cy_rgba8(0, 0, 0, 0);
    cy_prims_polygon(&s, sq, 4, 1.0, blue, none, 0, NULL); /* near */
    cy_prims_polygon(&s, sq, 4, 5.0, red, none, 0, NULL);  /* far, emitted later */
    cy_prims_sort(&s);
    cy_prims_draw(&s, cv);
    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    const unsigned char *px = img->pixels + 20 * img->stride + 20 * 4;
    CHECK_EQ_INT(px[0], 0);
    CHECK_EQ_INT(px[2], 255);
    cy_image_free(img);
    cy_prims_free(&s);
    cy_canvas_free(cv);

    /* deterministic: any thread count, and the vector output */
    Plot *p = cyplot(mpg, aes("displ", "hwy", .z = "cty", .colour = "drv"))->geom_point(.size = 3, .alpha = 0.7)
                  ->coord_3d(.theta = 40, .phi = 20)->$$;
    Image *a = $(p)->threads(1)->render(300, 240);
    Image *b = $(p)->threads(4)->render(300, 240);
    REQUIRE(a && b);
    CHECK(memcmp(a->pixels, b->pixels, (size_t)a->stride * a->height) == 0);
    image_free(a);
    image_free(b);
    char *s1 = $(p)->render_svg(300, 240), *s2 = $(p)->render_svg(300, 240);
    REQUIRE(s1 && s2);
    CHECK(strcmp(s1, s2) == 0);
    cy_string_free(s1);
    cy_string_free(s2);
    cyplot_free(p);

    /* a geom without a 3D form */
    Image *bad = cyplot(mpg, aes("displ", "hwy", .z = "cty"))->geom_col()->coord_3d()->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "coord_3d(): geom_col() has no 3D form") != NULL);
    cyplot_clear_error();
}

/* A 3D scatter lands where R's trans3d() puts it: the device positions are
 * R's projection scaled uniformly, y flipped, and shifted. */
static void check_scatter(double theta, double phi, const double (*want)[2])
{
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->coord_3d(.theta = theta, .phi = phi)->$$;
    cy_built b;
    char err[200];
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    cy_frame3d f;
    cy_box area = { 0, 0, 500, 400 };
    cy_frame3d_init(&f, &p->impl_->view3d, b.xr[0], b.yr[0], b.zr, area, 20);
    const cy_ldata *d = cy_built_ld(&b, 0, 0);
    REQUIRE(d->n == 32);
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y), *z = cy_ldata_num(d, CY_A_Z);
    double dx[32], dy[32], w;
    for (int i = 0; i < 32; i++) cy_frame3d_map(&f, x[i], y[i], z[i], &dx[i], &dy[i], &w);
    /* rows keep mtcars' order; the scale from the widest pair */
    int lo = 0, hi = 0;
    for (int i = 0; i < 32; i++) {
        if (want[i][0] < want[lo][0]) lo = i;
        if (want[i][0] > want[hi][0]) hi = i;
    }
    double s = (dx[hi] - dx[lo]) / (want[hi][0] - want[lo][0]);
    CHECK(s > 0);
    for (int i = 0; i < 32; i++) {
        CHECK_NEAR(dx[i] - dx[0], s * (want[i][0] - want[0][0]), 1e-9);
        CHECK_NEAR(dy[i] - dy[0], -s * (want[i][1] - want[0][1]), 1e-9);
    }
    cy_built_free(&b);
    cyplot_free(p);
}

static void test_scatter_3d(void)
{
    cyplot_clear_error();
    check_scatter(30, 20, mtcars_proj_30_20);
    check_scatter(-120, 35, mtcars_proj_120_35);
    /* legends for colour, size, shape and alpha, as in 2D */
    golden_plot("scatter3d_legends",
                cyplot(mtcars, aes("wt", "mpg", .z = "qsec", .colour = "factor(cyl)", .size = "hp",
                                   .shape = "factor(am)"))
                    ->geom_point(.alpha = 0.8)
                    ->coord_3d(.theta = 35, .phi = 20)
                    ->labs(.title = "Cars in 3D", .colour = "cylinders", .shape = "manual")
                    ->render(560, 420));
    golden_plot("scatter3d_mpg_bw",
                cyplot(mpg, aes("displ", "cty", .z = "hwy", .colour = "class"))
                    ->geom_point(.size = 2, .alpha = 0.6)
                    ->coord_3d(.theta = -50, .phi = 25)
                    ->theme_bw()
                    ->render(560, 420));
}

/* 3D lines: one segment per step, interleaved with points by depth */
static void test_lines_3d(void)
{
    cyplot_clear_error();
    /* a helix around the z axis, and points on its axis: the near half of
     * each turn passes in front of the points, the far half behind */
    double hx[121], hy[121], hz[121];
    for (int i = 0; i <= 120; i++) {
        double t = i / 120.0 * 6 * 3.14159265358979323846;
        hx[i] = cos(t), hy[i] = sin(t), hz[i] = t;
    }
    DataFrame *helix = df_new()->col_d("x", hx, 121)->col_d("y", hy, 121)->col_d("z", hz, 121)->$$;
    double cx[7] = { 0, 0, 0, 0, 0, 0, 0 }, cz[7] = { 1.5, 4.5, 7.5, 10.5, 13.5, 16.5, 18.5 };
    DataFrame *axis = df_new()->col_d("x", cx, 7)->col_d("y", cx, 7)->col_d("z", cz, 7)->$$;
    golden_plot("lines3d_helix",
                cyplot(helix, aes("x", "y", .z = "z"))
                    ->geom_path(.colour = "steelblue", .linewidth = 2)
                    ->geom_point(.data = axis, .size = 6, .colour = "firebrick")
                    ->coord_3d(.theta = 20, .phi = 20)
                    ->render(400, 420));
    /* grouped lines (geom_line orders by x), a colour legend */
    golden_plot("lines3d_groups",
                cyplot(mpg, aes("displ", "hwy", .z = "cty", .colour = "drv"))
                    ->geom_line(.linewidth = 0.8)
                    ->coord_3d(.theta = 30, .phi = 25)
                    ->render(480, 380));
    /* dashed, with an NA breaking the path */
    double nx[5] = { 0, 1, 2, 3, 4 }, ny[5] = { 0, 1, 0, 1, 0 }, nz[5] = { 0, 1, NAN, 3, 4 };
    golden_plot("lines3d_dashed_na",
                cyplot(df_new()->col_d("x", nx, 5)->col_d("y", ny, 5)->col_d("z", nz, 5), aes("x", "y", .z = "z"))
                    ->geom_path(.linetype = "dashed")
                    ->coord_3d(.theta = 45, .phi = 30)
                    ->theme_minimal()
                    ->render(320, 280));
    df_free(axis);
    df_free(helix);

    /* depth decides, not layer order: seen from the front (phi = 0), a
     * segment and a point at the same screen spot, one at y = -1 (near),
     * the other at y = 1 (far) */
    int red[2];
    for (int k = 0; k < 2; k++) {
        double sy = k ? 1 : -1, py0 = -sy;
        DataFrame *seg = df_new()->col_d("x", (double[]){ -1, 1 }, 2)->col_d("y", (double[]){ sy, sy }, 2)
                             ->col_d("z", (double[]){ 0, 0 }, 2)->$$;
        DataFrame *pt = df_new()->col_d("x", (double[]){ 0 }, 1)->col_d("y", (double[]){ py0 }, 1)
                            ->col_d("z", (double[]){ 0 }, 1)->$$;
        Image *img = cyplot(seg, aes("x", "y", .z = "z"))
                         ->geom_path(.linewidth = 4, .colour = "blue")
                         ->geom_point(.data = pt, .size = 8, .colour = "red")
                         ->scale_x_continuous(.limits = { -1, 1 })->scale_y_continuous(.limits = { -1, 1 })
                         ->zlim(-1, 1)
                         ->coord_3d(.phi = 0, .box = 0, .axes = 0)->theme_void()->render(200, 200);
        REQUIRE(img != NULL);
        red[k] = 0;
        for (int y = 0; y < img->height; y++)
            for (int x = 0; x < img->width; x++) {
                const unsigned char *q = img->pixels + y * img->stride + 4 * x;
                red[k] += q[0] > 200 && q[2] < 60;
            }
        image_free(img);
        df_free(pt);
        df_free(seg);
    }
    CHECK(red[0] > 0 && red[1] > 0);
    CHECK(red[1] > red[0] + 50); /* the point in front shows more of itself */
}

/* A grid surface z = f(x, y), one row per node, with an optional NA. */
static DataFrame *surface_df(int nx, int ny, int hole)
{
    int n = nx * ny;
    double *x = malloc((size_t)n * sizeof *x), *y = malloc((size_t)n * sizeof *y), *z = malloc((size_t)n * sizeof *z);
    for (int j = 0, k = 0; j < ny; j++)
        for (int i = 0; i < nx; i++, k++) {
            x[k] = -3 + 6.0 * i / (nx - 1);
            y[k] = -3 + 6.0 * j / (ny - 1);
            double r = sqrt(x[k] * x[k] + y[k] * y[k]);
            z[k] = r > 0 ? sin(2 * r) / r : 2;
        }
    if (hole) z[(ny / 2) * nx + nx / 2] = NAN;
    DataFrame *df = df_new()->col_d("x", x, n)->col_d("y", y, n)->col_d("z", z, n)->$$;
    free(x), free(y), free(z);
    return df;
}

static void test_surface(void)
{
    cyplot_clear_error();
    DataFrame *s = surface_df(31, 31, 0), *h = surface_df(21, 21, 1);
    golden_plot("surface3d_fill",
                cyplot(s, aes("x", "y", .z = "z", .fill = "z"))
                    ->geom_surface(.colour = "grey20", .linewidth = 0.1)
                    ->scale_fill_viridis_c()
                    ->coord_3d(.theta = 30, .phi = 30)
                    ->render(520, 420));
    golden_plot("surface3d_wireframe",
                cyplot(s, aes("x", "y", .z = "z"))
                    ->geom_surface(.fill = "NA", .colour = "steelblue")
                    ->coord_3d(.theta = -40, .phi = 25)
                    ->theme_minimal()
                    ->render(420, 380));
    /* a missing node leaves a hole of four cells; the default style is
     * persp()'s: white with dark edges */
    golden_plot("surface3d_hole", cyplot(h, aes("x", "y", .z = "z"))->geom_surface()
                                      ->coord_3d(.theta = 120, .phi = 35)->render(420, 380));
    /* without coord_3d(): the cells as a flat map */
    golden_plot("surface_flat", cyplot(h, aes("x", "y", .z = "z", .fill = "z"))->geom_surface(.colour = "NA")
                                    ->render(400, 340));
    df_free(h);
    df_free(s);
}

/* Shading against the colours R's persp() drew 104 facets with
 * (tools/ref/shade.R): within one level in 255 (R's rounding) */
static void test_shading(void)
{
    for (int k = 0; k < (int)(sizeof shade_cases / sizeof *shade_cases); k++) {
        const shade_case *sc = &shade_cases[k];
        cy_view3d_params vp = { .theta = sc->theta, .phi = sc->phi, .r = sqrt(3), .d = 1, .scale = sc->scale,
                                .expand = sc->expand, .ltheta = sc->ltheta, .lphi = sc->lphi, .shade = sc->shade };
        const double xr[2] = { 0, sc->xmax }, yr[2] = { 0, 1 }, zr[2] = { -sc->zl, sc->zl };
        cy_frame3d f;
        cy_frame3d_init(&f, &vp, xr, yr, zr, (cy_box){ 0, 0, 100, 100 }, 0);
        double x[4] = { 0, sc->xmax, sc->xmax, 0 }, y[4] = { 0, 0, 1, 1 }, z[4];
        for (int i = 0; i < 4; i++) z[i] = sc->a * x[i] + sc->b * y[i];
        double sh = cy_frame3d_shade(&f, x, y, z, 4);
        for (int c = 0; c < 3; c++) CHECK_NEAR(sc->base[c] * sh, sc->drawn[c], 1.0);
    }
    /* no shade: 1 */
    cy_view3d_params vp = { .theta = 30, .phi = 30, .r = sqrt(3), .d = 1, .scale = 1, .expand = 1, .shade = NAN };
    cy_frame3d f;
    const double r01[2] = { 0, 1 };
    cy_frame3d_init(&f, &vp, r01, r01, r01, (cy_box){ 0, 0, 100, 100 }, 0);
    double x[4] = { 0, 1, 1, 0 }, y[4] = { 0, 0, 1, 1 }, z[4] = { 0, 1, 0, 1 };
    CHECK_NEAR(cy_frame3d_shade(&f, x, y, z, 4), 1, 0);

    cyplot_clear_error();
    DataFrame *s = surface_df(41, 41, 0);
    golden_plot("surface3d_shaded",
                cyplot(s, aes("x", "y", .z = "z"))
                    ->geom_surface(.fill = "lightblue", .colour = "NA")
                    ->coord_3d(.theta = 30, .phi = 30, .shade = 0.75, .ltheta = -120)
                    ->render(460, 400));
    golden_plot("surface3d_shaded_fill",
                cyplot(s, aes("x", "y", .z = "z", .fill = "z"))
                    ->geom_surface(.colour = "grey40", .linewidth = 0.05)
                    ->scale_fill_distiller(.palette = "Spectral")
                    ->coord_3d(.theta = 135, .phi = 40, .shade = 0.5)
                    ->theme_minimal()
                    ->render(520, 420));
    df_free(s);
}

/* coord_3d with facets (a view per panel; free scales per slot), legends,
 * titles, tags and complete themes */
static void test_facets_3d(void)
{
    cyplot_clear_error();
    golden_plot("facets3d_wrap",
                cyplot(mpg, aes("displ", "cty", .z = "hwy", .colour = "class"))->geom_point()
                    ->facet_wrap("~ drv")->coord_3d(.theta = 30, .phi = 20)
                    ->labs(.title = "Fuel economy in 3D", .subtitle = "by drive", .caption = "mpg", .tag = "A")
                    ->theme(.legend_position = "bottom")->render(900, 420));
    golden_plot("facets3d_grid_free_dark",
                cyplot(mpg, aes("displ", "cty", .z = "hwy"))->geom_point(.colour = "white")
                    ->facet_grid("year ~ drv", .scales = "free")->coord_3d(.theta = -30, .phi = 25)->theme_dark()
                    ->render(900, 600));
    /* a fill legend from z on a surface, with theme_classic */
    DataFrame *s = surface_df(25, 25, 0);
    golden_plot("facets3d_surface_classic",
                cyplot(s, aes("x", "y", .z = "z", .fill = "z"))->geom_surface(.colour = "NA")
                    ->scale_fill_gradient(.low = "navy", .high = "gold")->coord_3d(.theta = 60, .phi = 30)
                    ->labs(.fill = "height")->theme_classic()->render(460, 360));
    df_free(s);
}

/* More views (tools/ref/surface3d.R draws the same with persp()): weak and
 * strong perspective, a distant eye, from below, and data proportions */
static void test_views_3d(void)
{
    cyplot_clear_error();
    DataFrame *s = surface_df(25, 25, 0);
    golden_plot("views3d_weak_d", cyplot(s, aes("x", "y", .z = "z"))->geom_surface()
                                      ->coord_3d(.theta = 30, .phi = 30, .d = 3)->render(380, 340));
    golden_plot("views3d_strong_d", cyplot(s, aes("x", "y", .z = "z"))->geom_surface()
                                        ->coord_3d(.theta = 30, .phi = 30, .d = 0.5)->render(380, 340));
    golden_plot("views3d_far_eye", cyplot(s, aes("x", "y", .z = "z"))->geom_surface(.fill = "grey80", .colour = "NA")
                                       ->coord_3d(.theta = -45, .phi = 35, .r = 10, .shade = 0.6)->render(380, 340));
    golden_plot("views3d_below", cyplot(s, aes("x", "y", .z = "z"))->geom_surface(.fill = "lightgreen", .colour = "NA")
                                     ->coord_3d(.theta = 200, .phi = -25, .shade = 0.6, .lphi = -30)->render(380, 340));
    golden_plot("views3d_proportions",
                cyplot(s, aes("x", "y", .z = "z"))->geom_surface(.fill = "wheat", .colour = "NA")
                    ->coord_3d(.theta = 30, .phi = 20, .scale = 0, .expand = 0.5, .shade = 0.75)->render(380, 340));
    df_free(s);
}

TEST_MAIN(TEST_CASE(test_views_3d), TEST_CASE(test_facets_3d), TEST_CASE(test_z_scale), TEST_CASE(test_persp_transform), TEST_CASE(test_coord_3d),
          TEST_CASE(test_panel_3d), TEST_CASE(test_axes_3d), TEST_CASE(test_prims_sort),
          TEST_CASE(test_scatter_3d), TEST_CASE(test_lines_3d), TEST_CASE(test_surface), TEST_CASE(test_shading))
