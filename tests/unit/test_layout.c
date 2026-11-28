/*
 * Layout geometry checks on rendered images.
 * SPDX-License-Identifier: MIT
 */
#include "grammar/plot.h"
#include "layout/gtable.h"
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
    cc_gtable g;
    cc_gt_init(&g);
    int a = cc_gt_add_col(&g, 10), n1 = cc_gt_add_null_col(&g, 1), n2 = cc_gt_add_null_col(&g, 3);
    int b = cc_gt_add_col(&g, 20);
    int r = cc_gt_add_null_row(&g, 1);
    cc_box area = { 0, 0, 110, 50 };
    CHECK_EQ_INT(cc_gt_layout(&g, area), 0);
    cc_box c1 = cc_gt_cell(&g, r, n1, r, n1), c2 = cc_gt_cell(&g, r, n2, r, n2);
    CHECK_NEAR(c1.x0, 10, 1e-12);
    CHECK_NEAR(c1.x1 - c1.x0, 20, 1e-12); /* 80 shared 1:3 */
    CHECK_NEAR(c2.x1 - c2.x0, 60, 1e-12);
    cc_box all = cc_gt_cell(&g, r, a, r, b);
    CHECK_NEAR(all.x1, 110, 1e-12);
    cc_box tiny = { 0, 0, 20, 50 };
    CHECK_EQ_INT(cc_gt_layout(&g, tiny), -1); /* fixed tracks do not fit */

    double hn, vn; /* rotate_just: 90 degrees, hjust .5, vjust 1 -> left edge */
    cc_rotate_just(90, 0.5, 1, &hn, &vn);
    CHECK_NEAR(hn, 0, 1e-12);
    CHECK_NEAR(vn, 0.5, 1e-12);
    cc_rotate_just(0, 0.2, 0.7, &hn, &vn);
    CHECK_NEAR(hn, 0.2, 1e-12);
    CHECK_NEAR(vn, 0.7, 1e-12);
}

static void test_title_caption_placement(void)
{
    ccplot_clear_error();
    const double margin = 5.5 * 96 / 72; /* plot.margin, px */
    Plot *p = ccplot(mtcars, aes("wt", "mpg"))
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
    ccplot_free(p);
}

TEST_MAIN(TEST_CASE(test_gtable),
          TEST_CASE(test_title_caption_placement))
