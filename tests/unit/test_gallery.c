/*
 * Gallery goldens: canonical ggplot2 examples, re-created with cyplot.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "test.h"
#include "golden.h"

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

/* ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point() */
static void test_scatter(void)
{
    golden_plot("gallery_scatter",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(600, 450));
}

/* ggplot(mtcars, aes(wt, mpg, colour = factor(cyl))) + geom_line() + geom_point() */
static void test_line(void)
{
    golden_plot("gallery_line",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                    ->geom_line()
                    ->geom_point()
                    ->labs(.title = "Weight vs. mileage by cylinders")
                    ->render(600, 450));
}

/* ggplot(mpg, aes(class)) + geom_bar() */
static void test_bar(void)
{
    golden_plot("gallery_bar", cyplot(mpg, aes("class"))->geom_bar()->render(600, 450));
}

/* ggplot(iris, aes(Sepal.Length, fill = Species)) + geom_histogram(binwidth = 0.2) */
static void test_histogram(void)
{
    golden_plot("gallery_histogram",
                cyplot(iris, aes("Sepal.Length", .fill = "Species"))
                    ->geom_histogram(.binwidth = 0.2)
                    ->render(600, 450));
}

/* Same scatter at twice the resolution: everything scales together. */
static void test_high_dpi(void)
{
    golden_plot("gallery_scatter_192dpi",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render_dpi(1200, 900, 192));
}

TEST_MAIN(TEST_CASE(test_scatter),
          TEST_CASE(test_line),
          TEST_CASE(test_bar),
          TEST_CASE(test_histogram),
          TEST_CASE(test_high_dpi))
