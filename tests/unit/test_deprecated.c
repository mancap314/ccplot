/*
 * Deprecated names (docs/compatibility.md) still work, and draw exactly
 * what their replacements draw, until the next major version.
 * SPDX-License-Identifier: MIT
 */
#define CCPLOT_NO_DEPRECATION_WARNINGS /* this file uses them on purpose */
#include "ccplot.h"
#include "test.h"

#include <string.h>

static int same(Image *a, Image *b)
{
    int ok = a && b && a->width == b->width && a->height == b->height &&
             memcmp(a->pixels, b->pixels, (size_t)a->stride * a->height) == 0;
    image_free(a);
    image_free(b);
    return ok;
}

static void test_deprecated_names_draw_the_same(void)
{
    /* coord_trans() -> coord_transform() (ggplot2 4.0) */
    CHECK(same(ccplot(mtcars, aes("hp", "mpg"))->geom_point()->coord_trans(.x = "log10", .y = "sqrt")->render(300, 220),
               ccplot(mtcars, aes("hp", "mpg"))->geom_point()->coord_transform(.x = "log10", .y = "sqrt")->render(300, 220)));
    /* scale .trans -> .transform (ggplot2 3.5) */
    CHECK(same(ccplot(mtcars, aes("hp", "mpg"))->geom_point()->scale_x_continuous(.trans = "log10")->render(300, 220),
               ccplot(mtcars, aes("hp", "mpg"))->geom_point()->scale_x_continuous(.transform = "log10")->render(300, 220)));
    /* geom_label .label_size -> .linewidth (ggplot2 3.5) */
    CHECK(same(ccplot(mtcars, aes("wt", "mpg", .label = "cyl"))->geom_label(.label_size = 1)->render(300, 220),
               ccplot(mtcars, aes("wt", "mpg", .label = "cyl"))->geom_label(.linewidth = 1)->render(300, 220)));
    /* geom_violin .draw_quantiles -> .quantiles with a solid line (ggplot2 4.0) */
    CHECK(same(ccplot(mpg, aes("drv", "hwy"))->geom_violin(.draw_quantiles = { 0.25, 0.5, 0.75 })->render(300, 220),
               ccplot(mpg, aes("drv", "hwy"))
                   ->geom_violin(.quantiles = cc_c(0.25, 0.5, 0.75), .quantile_linetype = "solid")
                   ->render(300, 220)));
    /* coord_radial .direction = -1 -> .reverse = "theta" (ggplot2 4.0) */
    CHECK(same(ccplot(mpg, aes("class"))->geom_bar()->coord_radial(.direction = -1)->render(300, 220),
               ccplot(mpg, aes("class"))->geom_bar()->coord_radial(.reverse = "theta")->render(300, 220)));
    /* the error names the function that was called */
    ccplot_clear_error();
    Image *bad = ccplot(mtcars, aes("wt", "mpg"))->geom_point()->coord_trans(.x = "logit")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(ccplot_last_error(), "coord_trans(): unknown transformation") != NULL);
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_deprecated_names_draw_the_same))
