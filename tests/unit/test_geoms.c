/*
 * Golden tests of complete plots, one per geom.
 * SPDX-License-Identifier: MIT
 */
#include "ccplot.h"
#include "test.h"
#include "golden.h"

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

TEST_MAIN(TEST_CASE(test_geom_point))
