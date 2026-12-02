/*
 * Layout geometry checks on rendered images.
 * SPDX-License-Identifier: MIT
 */
#include "grammar/plot.h"
#include "layout/gtable.h"
#include "layout/legend.h"
#include "grammar/build.h"
#include "test.h"

#include <math.h>

/* True if pixel (x, y) is darker than `thr` (0..255 luma). */
static int dark(const Image *img, int x, int y, int thr)
{
    const uint8_t *p = img->pixels + (size_t)y * img->stride + x * 4;
    return (p[0] * 77 + p[1] * 150 + p[2] * 29) / 256 < thr;
}

/* First row in [y0, y1) with a dark pixel in columns [x0, x1). */
static int first_dark_row(const Image *img, int x0, int x1, int y0, int y1)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (dark(img, x, y, 100)) return y;
    return -1;
}

static int first_dark_col(const Image *img, int x0, int x1, int y0, int y1, int dir)
{
    for (int i = 0; i < x1 - x0; i++) {
        int x = dir > 0 ? x0 + i : x1 - 1 - i;
        for (int y = y0; y < y1; y++)
            if (dark(img, x, y, 100)) return x;
    }
    return -1;
}

static void test_gtable(void)
{
    cy_gtable g;
    cy_gt_init(&g);
    int a = cy_gt_add_col(&g, 10), n1 = cy_gt_add_null_col(&g, 1), n2 = cy_gt_add_null_col(&g, 3);
    int b = cy_gt_add_col(&g, 20);
    int r = cy_gt_add_null_row(&g, 1);
    cy_box area = { 0, 0, 110, 50 };
    CHECK_EQ_INT(cy_gt_layout(&g, area), 0);
    cy_box c1 = cy_gt_cell(&g, r, n1, r, n1), c2 = cy_gt_cell(&g, r, n2, r, n2);
    CHECK_NEAR(c1.x0, 10, 1e-12);
    CHECK_NEAR(c1.x1 - c1.x0, 20, 1e-12); /* 80 shared 1:3 */
    CHECK_NEAR(c2.x1 - c2.x0, 60, 1e-12);
    cy_box all = cy_gt_cell(&g, r, a, r, b);
    CHECK_NEAR(all.x1, 110, 1e-12);
    cy_box tiny = { 0, 0, 20, 50 };
    CHECK_EQ_INT(cy_gt_layout(&g, tiny), -1); /* fixed tracks do not fit */

    double hn, vn; /* rotate_just: 90 degrees, hjust .5, vjust 1 -> left edge */
    cy_rotate_just(90, 0.5, 1, &hn, &vn);
    CHECK_NEAR(hn, 0, 1e-12);
    CHECK_NEAR(vn, 0.5, 1e-12);
    cy_rotate_just(0, 0.2, 0.7, &hn, &vn);
    CHECK_NEAR(hn, 0.2, 1e-12);
    CHECK_NEAR(vn, 0.7, 1e-12);
}

static void test_title_caption_placement(void)
{
    cyplot_clear_error();
    const double margin = 5.5 * 96 / 72; /* plot.margin, px */
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))
                  ->geom_point()
                  ->labs(.title = "FTITLE", .caption = "CAPTION")
                  ->$$;
    Image *img = $(p)->render(400, 300);
    REQUIRE(img != NULL);
    /* the title's cap height starts at the plot margin */
    int top = first_dark_row(img, 0, 400, 0, 40);
    CHECK_NEAR(top, margin, 1.5);
    /* the title starts at the panel's left edge (after the y axis) */
    int title_left = first_dark_col(img, 0, 400, top, top + 8, 1);
    CHECK(title_left > 25);
    /* the caption ends at the panel's right edge (plot margin) */
    int cap_right = first_dark_col(img, 0, 400, 280, 300, -1);
    CHECK_NEAR(cap_right, 400 - margin, 2.0);
    image_free(img);

    /* plot.title.position = "plot": the title starts at the plot margin */
    p->impl_->theme.title_position_plot = 1;
    img = $(p)->render(400, 300);
    REQUIRE(img != NULL);
    int left2 = first_dark_col(img, 0, 400, top, top + 8, 1);
    CHECK_NEAR(left2, margin, 2.0);
    image_free(img);
    cyplot_free(p);
}

/* Panel box from the grey92 background along the middle row/column. */
static void panel_box(const Image *img, int *x0, int *x1, int *y0, int *y1)
{
    int my = img->height / 2, mx = img->width / 2;
    *x0 = *x1 = *y0 = *y1 = -1;
    for (int x = 0; x < img->width; x++) {
        const uint8_t *p = img->pixels + (size_t)my * img->stride + x * 4;
        if (p[0] == 0xEB && p[1] == 0xEB && p[2] == 0xEB) {
            if (*x0 < 0) *x0 = x;
            *x1 = x;
        }
    }
    for (int y = 0; y < img->height; y++) {
        const uint8_t *p = img->pixels + (size_t)y * img->stride + mx * 4;
        if (p[0] == 0xEB && p[1] == 0xEB && p[2] == 0xEB) {
            if (*y0 < 0) *y0 = y;
            *y1 = y;
        }
    }
}

static void test_axis_geometry(void)
{
    cyplot_clear_error();
    const double px = 96.0 / 72; /* px per point */
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->geom_point(.alpha = 0)->$$;
    Image *img = $(p)->render(400, 300);
    REQUIRE(img != NULL);
    int x0, x1, y0, y1;
    panel_box(img, &x0, &x1, &y0, &y1);
    CHECK(x0 > 0 && y1 > 0);
    /* a tick (grey20) hangs below the panel at the break nearest the
     * middle; 2.75 pt long */
    int tick_rows = 0, tick_x = -1;
    for (int x = x0; x < x1 && tick_x < 0; x++)
        if (dark(img, x, y1 + 2, 120)) tick_x = x;
    REQUIRE(tick_x > 0);
    for (int y = y1 + 1; y < y1 + 10; y++) tick_rows += dark(img, tick_x, y, 120);
    CHECK_NEAR(tick_rows, 2.75 * px, 1.0);
    /* x labels: their top 2.2 pt below the ticks (digits reach M's height) */
    int lab_top = first_dark_row(img, x0, x1, y1 + 2 + (int)ceil(2.75 * px), img->height);
    CHECK_NEAR(lab_top, y1 + 1 + (2.75 + 2.2) * px, 1.5);
    /* y labels: right-aligned 2.2 pt before the ticks */
    int lab_right = first_dark_col(img, 0, x0 - (int)(2.75 * px) - 1, y0, y1, -1);
    CHECK_NEAR(lab_right, x0 - 1 - (2.75 + 2.2) * px, 1.5);
    /* x title centred on the panel */
    int t0 = first_dark_col(img, x0, x1, img->height - 20, img->height, 1);
    int t1 = first_dark_col(img, x0, x1, img->height - 20, img->height, -1);
    CHECK_NEAR(0.5 * (t0 + t1), 0.5 * (x0 + x1), 2.0);
    image_free(img);

    /* blank ticks take no space: labels move up by the tick length */
    p->impl_->theme.el[CY_EL_AXIS_TICKS] = cy_el_blank();
    img = $(p)->render(400, 300);
    REQUIRE(img != NULL);
    int bx0, bx1, by0, by1;
    panel_box(img, &bx0, &bx1, &by0, &by1);
    int top2 = first_dark_row(img, bx0, bx1, by1 + 1, img->height);
    CHECK_NEAR(top2, by1 + 1 + 2.2 * px, 1.5);
    image_free(img);
    cyplot_free(p);
}

static int legends_of(Plot *p, cy_legend *out)
{
    cy_built b;
    char err[200];
    if (cy_build(p->impl_, &b, err, sizeof err)) return -1;
    int n = cy_legends_build(p->impl_, &b, out, CY_LEGEND_MAX);
    cy_built_free(&b);
    return n;
}

static void test_legend_merging(void)
{
    static cy_legend lg[CY_LEGEND_MAX];
    /* same variable for colour and shape: one legend showing both */
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)", .shape = "factor(cyl)"))
                  ->geom_point()->$$;
    CHECK_EQ_INT(legends_of(p, lg), 1);
    CHECK_STR_EQ(lg[0].title, "factor(cyl)");
    CHECK(lg[0].has[0] && lg[0].has[4]); /* colour and shape */
    CHECK_EQ_INT(lg[0].nkeys, 3);
    CHECK_NEAR(lg[0].shape[1], 17, 0);
    cyplot_free(p);

    /* different titles: two legends; a shared labs() title merges again */
    p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)", .shape = "factor(gear)"))
            ->geom_point()->$$;
    CHECK_EQ_INT(legends_of(p, lg), 2);
    cyplot_free(p);
    p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)", .shape = "factor(cyl)"))
            ->geom_point()->labs(.colour = "Cylinders")->$$;
    CHECK_EQ_INT(legends_of(p, lg), 2); /* titles now differ */
    $(p)->labs(.shape = "Cylinders");
    CHECK_EQ_INT(legends_of(p, lg), 1);
    CHECK_STR_EQ(lg[0].title, "Cylinders");
    cyplot_free(p);

    /* show.legend = FALSE removes a layer's legend */
    p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))->geom_point(.show_legend = 0)->$$;
    CHECK_EQ_INT(legends_of(p, lg), 0);
    cyplot_free(p);
}

TEST_MAIN(TEST_CASE(test_gtable),
          TEST_CASE(test_legend_merging),
          TEST_CASE(test_axis_geometry),
          TEST_CASE(test_title_caption_placement))
