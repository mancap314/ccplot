/*
 * Golden matrix: every complete theme on a feature-rich plot, and every
 * legend position combined with a theme.
 * SPDX-License-Identifier: MIT
 */
#include "ccplot.h"
#include "test.h"
#include "golden.h"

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

/* Title, subtitle, caption, a colour and a size legend, a reference line. */
static Plot *rich(void)
{
    return ccplot(mpg, aes("displ", "hwy", .colour = "drv", .size = "cyl"))
        ->geom_point(.alpha = 0.7)
        ->geom_hline(.yintercept = 30, .linetype = "dashed")
        ->labs(.title = "Engine size and highway mileage", .subtitle = "234 cars, 1999 and 2008",
               .caption = "Data: mpg", .x = "Displacement (L)", .y = "Highway MPG",
               .colour = "Drive", .size = "Cylinders");
}

static void test_all_themes(void)
{
    ccplot_clear_error();
    golden_plot("matrix_theme_grey", rich()->theme_grey()->render(560, 420));
    golden_plot("matrix_theme_bw", rich()->theme_bw()->render(560, 420));
    golden_plot("matrix_theme_minimal", rich()->theme_minimal()->render(560, 420));
    golden_plot("matrix_theme_classic", rich()->theme_classic()->render(560, 420));
    golden_plot("matrix_theme_light", rich()->theme_light()->render(560, 420));
    golden_plot("matrix_theme_dark", rich()->theme_dark()->render(560, 420));
    golden_plot("matrix_theme_void", rich()->theme_void()->render(560, 420));
}

static void test_positions_with_theme(void)
{
    ccplot_clear_error();
    golden_plot("matrix_bw_top", rich()->theme_bw()->theme(.legend_position = "top")->render(560, 420));
    golden_plot("matrix_bw_bottom",
                rich()->theme_bw()->theme(.legend_position = "bottom")->render(560, 420));
    golden_plot("matrix_bw_left", rich()->theme_bw()->theme(.legend_position = "left")->render(560, 420));
    golden_plot("matrix_bw_inside",
                rich()->theme_bw()->theme(.legend_position_inside = { 0.98, 0.98 })->render(560, 420));
    golden_plot("matrix_minimal_none",
                rich()->theme_minimal(14)->theme(.legend_position = "none")->render(560, 420));
}

TEST_MAIN(TEST_CASE(test_all_themes),
          TEST_CASE(test_positions_with_theme))
