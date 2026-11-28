/*
 * Golden tests of complete plots, one per geom.
 * SPDX-License-Identifier: MIT
 */
#include "ccplot.h"
#include "test.h"
#include "golden.h"

#include <math.h>
#include <string.h>

/* Renders, checks for errors and compares with the golden image. */
static void golden_plot(const char *name, Image *img)
{
    if (!img) {
        CCT_FAIL_("render failed: %s", ccplot_last_error());
        ccplot_clear_error();
        return;
    }
    CHECK_GOLDEN(name, img->pixels, img->width, img->height, img->stride);
    image_free(img);
}

static void test_geom_point(void)
{
    ccplot_clear_error();
    golden_plot("geom_point_mtcars",
                ccplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                    ->geom_point(.size = 2)
                    ->render(480, 360));
    /* shapes, fixed fill, alpha and a discrete x */
    golden_plot("geom_point_shapes",
                ccplot(mpg, aes("class", "hwy", .shape = "drv"))
                    ->geom_point(.colour = "steelblue", .alpha = 0.6, .size = 2.5)
                    ->render(480, 360));
}

static void test_geom_line_path(void)
{
    ccplot_clear_error();
    /* lines sorted by x within groups (one per drv), coloured by group */
    golden_plot("geom_line_mpg",
                ccplot(mpg, aes("displ", "hwy", .colour = "drv"))
                    ->geom_line(.linewidth = 0.8)
                    ->render(480, 360));
    /* path keeps data order: a spiral, plus a dashed line layer on top */
    double x[60], y[60];
    for (int i = 0; i < 60; i++) {
        double t = i * 0.25;
        x[i] = t * cos(t);
        y[i] = t * sin(t);
    }
    DataFrame *df = df_new()->col_d("x", x, 60)->col_d("y", y, 60)->$$;
    golden_plot("geom_path_spiral",
                ccplot(df, aes("x", "y"))
                    ->geom_path(.colour = "firebrick", .linewidth = 1.2)
                    ->geom_line(.linetype = "dashed", .colour = "grey40")
                    ->render(400, 400));
    df_free(df);
}

static void test_geom_col_bar(void)
{
    ccplot_clear_error();
    /* geom_bar: counts per class, stacked by drv */
    golden_plot("geom_bar_mpg",
                ccplot(mpg, aes("class", .fill = "drv"))->geom_bar()->render(480, 360));
    /* geom_col: given heights, negative values, continuous x, border */
    DataFrame *df = df_new()
        ->col_s("month", (const char *[]){ "Jan", "Feb", "Mar", "Apr", "May", "Jun" }, 6)
        ->col_d("x", (double[]){ 1, 2, 3, 4, 5, 6 }, 6)
        ->col_d("balance", (double[]){ 12, -4.5, 7, 15.2, -9, 3 }, 6)->$$;
    golden_plot("geom_col_balance",
                ccplot(df, aes("x", "balance"))
                    ->geom_col(.fill = "skyblue3", .colour = "grey20", .width = 0.6)
                    ->render(400, 300));
    df_free(df);
}

static void test_geom_histogram(void)
{
    ccplot_clear_error();
    golden_plot("geom_histogram_hwy",
                ccplot(mpg, aes("hwy"))->geom_histogram(.binwidth = 2)->render(400, 300));
    /* default 30 bins, stacked by fill, white borders */
    golden_plot("geom_histogram_stacked",
                ccplot(mpg, aes("displ", .fill = "drv"))
                    ->geom_histogram(.colour = "white", .linewidth = 0.2)
                    ->render(480, 360));
}

TEST_MAIN(TEST_CASE(test_geom_point),
          TEST_CASE(test_geom_histogram),
          TEST_CASE(test_geom_col_bar),
          TEST_CASE(test_geom_line_path))
