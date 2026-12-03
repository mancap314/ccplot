/*
 * Error messages name the call and the argument: "geom_x(.arg): ...",
 * as ggplot2's messages name them. Each case triggers one error through
 * the public API and checks the message.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "test.h"

#include <string.h>

/* The error after rendering `p` (a failed chain renders nothing). */
static void expect(Image *img, const char *want)
{
    CHECK(img == NULL);
    if (img) image_free(img);
    const char *e = cyplot_last_error();
    if (!strstr(e, want)) CYT_FAIL_("error \"%s\" does not contain \"%s\"", e, want);
    cyplot_clear_error();
}

#define PLOT cyplot(mpg, aes("displ", "hwy"))

static void test_layer_errors(void)
{
    cyplot_clear_error();
    expect(PLOT->geom_point(.stat = "nonesuch")->render(100, 100), "geom_point(.stat): unknown stat");
    expect(PLOT->geom_point(.position = "beeswarm")->render(100, 100), "geom_point");
    expect(PLOT->geom_point(.position = "beeswarm")->render(100, 100), ".position: unknown position");
    expect(cyplot(mpg, aes("hwy"))->geom_histogram(.bins = 0)->render(100, 100), "stat_bin(.bins)");
    expect(cyplot(mpg, aes("hwy"))->geom_histogram(.binwidth = -1)->render(100, 100), "stat_bin(.binwidth)");
    expect(cyplot(mpg, aes("class", "hwy"))->geom_violin(.scale = "volume")->render(100, 100), "stat_ydensity(.scale)");
    expect(PLOT->geom_smooth(.method = "gam")->render(100, 100), "stat_smooth(.method)");
    expect(PLOT->geom_smooth(.method = "lm", .formula = "y ~ s(x)")->render(100, 100), "stat_smooth(.formula)");
    expect(PLOT->geom_density_2d(.contour_var = "height")->render(100, 100), "(.contour_var)");
    expect(PLOT->geom_segment(.arrow = arrow(.type = "barbed"))->render(100, 100), "geom_segment(.arrow)");
    expect(PLOT->geom_bar(.orientation = "z")->render(100, 100), ".orientation");
    expect(PLOT->annotate("nonesuch", .x = 1, .y = 1)->render(100, 100), "annotate(): unknown geom");
}

static void test_scale_errors(void)
{
    cyplot_clear_error();
    expect(PLOT->geom_point()->scale_x_continuous(.transform = "log2")->render(100, 100),
           "scale_x_continuous(.transform)");
    expect(PLOT->geom_point()->scale_y_continuous(.breaks = cy_c(20, 30), .labels = cy_s("a"))->render(100, 100),
           "scale_y_continuous(.labels)");
    expect(PLOT->geom_point()->scale_x_continuous(.labels = cy_s("a"))->render(100, 100),
           "scale_x_continuous(.labels)");
    expect(PLOT->geom_point()->scale_y_continuous(.sec_axis = sec_axis("~ . +"))->render(100, 100),
           "scale_y_continuous(.sec_axis)");
    expect(cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()
               ->scale_colour_manual(.values = cy_s("red", "nocolour", "blue"))->render(100, 100),
           "scale_colour_manual(.values)");
    expect(cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()
               ->scale_colour_brewer(.palette = "Nonesuch")->render(100, 100),
           "scale_colour_brewer(.palette)");
    expect(cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()
               ->scale_colour_viridis_d(.option = "Z")->render(100, 100),
           "scale_colour_viridis_d(.option)");
}

static void test_other_errors(void)
{
    cyplot_clear_error();
    expect(PLOT->geom_point()->facet_wrap("~ drv", .scales = "loose")->render(100, 100), "facet_wrap(.scales)");
    expect(PLOT->geom_point()->facet_wrap("drv ~ cyl")->render(100, 100), "facet_wrap(.facets)");
    expect(PLOT->geom_point()->facet_grid("drv")->render(100, 100), "facet_grid(.rows)");
    expect(PLOT->geom_point()->facet_wrap("~ nonesuch")->render(100, 100), "facet_wrap(): no layer has the variable");
    expect(PLOT->geom_point()->facet_wrap("~ drv", .labeller = labeller(.fn = "label_parsed"))->render(100, 100),
           "facet_wrap(.labeller)");
    expect(PLOT->geom_point()->coord_fixed(.ratio = -1)->render(100, 100), "coord_fixed(.ratio)");
    expect(PLOT->geom_point()->coord_polar(.theta = "z")->render(100, 100), "coord_polar(.theta)");
    expect(PLOT->geom_point()->coord_radial(.inner_radius = 2)->render(100, 100), "coord_radial(.inner_radius)");
    expect(PLOT->geom_point()->theme_bw(.base_size = -1)->render(100, 100), "theme_bw(.base_size)");
    expect(PLOT->geom_point()->theme_grey(.ink = "nocolour")->render(100, 100), "theme_grey(.ink)");
    expect(PLOT->geom_point()->theme(.legend_position = "middle")->render(100, 100), "legend_position");
    expect(PLOT->geom_point()->theme(.plot_tag_position = "middle")->render(100, 100), "plot_tag_position");
}

TEST_MAIN(TEST_CASE(test_layer_errors),
          TEST_CASE(test_scale_errors),
          TEST_CASE(test_other_errors))
