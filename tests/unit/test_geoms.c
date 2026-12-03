/*
 * Golden tests of complete plots, one per geom.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "grammar/plot.h"
#include "theme/theme.h"
#include "grammar/build.h"
#include "facet/facet.h"
#include "test.h"
#include "golden.h"

#include <math.h>
#include <string.h>

/* Renders, checks for errors and compares with the golden image. */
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

static void test_geom_point(void)
{
    cyplot_clear_error();
    golden_plot("geom_point_mtcars",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                    ->geom_point(.size = 2)
                    ->render(480, 360));
    /* shapes, fixed fill, alpha and a discrete x */
    golden_plot("geom_point_shapes",
                cyplot(mpg, aes("class", "hwy", .shape = "drv"))
                    ->geom_point(.colour = "steelblue", .alpha = 0.6, .size = 2.5)
                    ->render(480, 360));
}

static void test_geom_line_path(void)
{
    cyplot_clear_error();
    /* lines sorted by x within groups (one per drv), coloured by group */
    golden_plot("geom_line_mpg",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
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
                cyplot(df, aes("x", "y"))
                    ->geom_path(.colour = "firebrick", .linewidth = 1.2)
                    ->geom_line(.linetype = "dashed", .colour = "grey40")
                    ->render(400, 400));
    df_free(df);
}

static void test_geom_col_bar(void)
{
    cyplot_clear_error();
    /* geom_bar: counts per class, stacked by drv */
    golden_plot("geom_bar_mpg",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->render(480, 360));
    /* geom_col: given heights, negative values, continuous x, border */
    DataFrame *df = df_new()
        ->col_s("month", (const char *[]){ "Jan", "Feb", "Mar", "Apr", "May", "Jun" }, 6)
        ->col_d("x", (double[]){ 1, 2, 3, 4, 5, 6 }, 6)
        ->col_d("balance", (double[]){ 12, -4.5, 7, 15.2, -9, 3 }, 6)->$$;
    golden_plot("geom_col_balance",
                cyplot(df, aes("x", "balance"))
                    ->geom_col(.fill = "skyblue3", .colour = "grey20", .width = 0.6)
                    ->render(400, 300));
    df_free(df);
}

static void test_geom_histogram(void)
{
    cyplot_clear_error();
    golden_plot("geom_histogram_hwy",
                cyplot(mpg, aes("hwy"))->geom_histogram(.binwidth = 2)->render(400, 300));
    /* default 30 bins, stacked by fill, white borders */
    golden_plot("geom_histogram_stacked",
                cyplot(mpg, aes("displ", .fill = "drv"))
                    ->geom_histogram(.colour = "white", .linewidth = 0.2)
                    ->render(480, 360));
}

static void test_geom_area(void)
{
    cyplot_clear_error();
    /* stacked areas whose groups have different x positions (stat_align) */
    double x[14] = { 1, 2, 3, 4, 5, 6, 7, 2, 3, 4, 5, 6, 7, 8 };
    double y[14] = { 1, 3, 2, 4, 3, 5, 4, 2, 2.5, 1, 2, 3, 2, 1 };
    const char *g[14] = { "a", "a", "a", "a", "a", "a", "a", "b", "b", "b", "b", "b", "b", "b" };
    DataFrame *df = df_new()->col_d("t", x, 14)->col_d("v", y, 14)->col_s("series", g, 14)->$$;
    golden_plot("geom_area_stacked",
                cyplot(df, aes("t", "v", .fill = "series"))
                    ->geom_area(.colour = "black", .linewidth = 0.3, .alpha = 0.8)
                    ->render(480, 320));
    /* a single area with the default dark fill */
    golden_plot("geom_area_single",
                cyplot(df, aes("t", "v"))->geom_area(.data = df_new()->col_d("t", x, 7)->col_d("v", y, 7))
                    ->render(400, 260));
    df_free(df);
}

static void test_geom_text(void)
{
    cyplot_clear_error();
    /* car names (row names as a column) next to points */
    DataFrame *cars = mtcars->$$;
    const char *names[32];
    for (int i = 0; i < 32; i++) names[i] = cy_df_rowname(cars, i);
    $(cars)->col_s("model", names, 32);
    golden_plot("geom_text_mtcars",
                cyplot(cars, aes("wt", "mpg", .label = "model"))
                    ->geom_point(.colour = "grey50")
                    ->geom_text(.size = 2.5, .hjust = 0, .nudge_x = 0.06)
                    ->render(520, 400));
    /* numeric labels, colour mapping, angle, bold face */
    golden_plot("geom_text_styles",
                cyplot(cars, aes("hp", "qsec", .label = "cyl", .colour = "factor(gear)"))
                    ->geom_text(.angle = 30, .fontface = "bold", .size = 4)
                    ->render(400, 300));
    df_free(cars);
}

static void test_geom_label(void)
{
    cyplot_clear_error();
    DataFrame *cars = mtcars->$$;
    const char *names[32];
    for (int i = 0; i < 32; i++) names[i] = cy_df_rowname(cars, i);
    $(cars)->col_s("model", names, 32);
    /* boxed labels with a fill legend (draw_key_label), drawn row by row */
    golden_plot("geom_label_fill",
                cyplot(cars, aes("wt", "mpg", .label = "model", .fill = "factor(cyl)"))
                    ->geom_label(.size = 2.5, .alpha = 0.6)
                    ->render(560, 400));
    /* justification, rotation, padding, radius, border width; the red
     * points mark the anchors */
    DataFrame *df = df_new()
                        ->col_d("x", (double[]){ 1, 2, 3, 1, 2, 3, 1, 2, 3 }, 9)
                        ->col_d("y", (double[]){ 1, 1, 1, 2, 2, 2, 3, 3, 3 }, 9)
                        ->col_s("txt", (const char *[]){ "hjust 0", "vjust 0", "pad 0.5",
                                                         "gjpqy", "two\nlines", "hjust 1",
                                                         "angle", "30", "no border" }, 9)
                        ->$$;
    golden_plot("geom_label_params",
                cyplot(df, aes("x", "y", .label = "txt"))
                    ->geom_label(.data = df_new()->col_d("x", (double[]){ 1, 2, 3 }, 3)
                                             ->col_d("y", (double[]){ 1, 1, 1 }, 3)
                                             ->col_s("txt", (const char *[]){ "hjust 0", "vjust 0", "pad 0.5" }, 3),
                                 .hjust = 0, .vjust = 0, .label_padding = 0.5, .label_r = 0,
                                 .colour = "navy", .fill = "lightyellow")
                    ->geom_label(.data = df_new()->col_d("x", (double[]){ 1, 2 }, 2)
                                             ->col_d("y", (double[]){ 2, 2 }, 2)
                                             ->col_s("txt", (const char *[]){ "gjpqy", "two\nlines" }, 2),
                                 .linewidth = 1, .size = 6)
                    ->geom_label(.data = df_new()->col_d("x", (double[]){ 3 }, 1)
                                             ->col_d("y", (double[]){ 2 }, 1)
                                             ->col_s("txt", (const char *[]){ "hjust 1" }, 1),
                                 .hjust = 1, .label_r = 0.5)
                    ->geom_label(.data = df_new()->col_d("x", (double[]){ 1, 2 }, 2)
                                             ->col_d("y", (double[]){ 3, 3 }, 2)
                                             ->col_s("txt", (const char *[]){ "angle", "30" }, 2),
                                 .angle = 30, .fill = "grey85")
                    ->geom_label(.data = df_new()->col_d("x", (double[]){ 3 }, 1)
                                             ->col_d("y", (double[]){ 3 }, 1)
                                             ->col_s("txt", (const char *[]){ "no border" }, 1),
                                 .linewidth = 0, .fill = "lightblue")
                    ->geom_point(.colour = "red")
                    ->coord_cartesian(.xlim = { 0.5, 3.5 }, .ylim = { 0.6, 3.4 })
                    ->render(480, 360));
    df_free(df);
    df_free(cars);
}

/* Two bumps and a dip on a 51 x 41 grid: closed loops, open lines cut by
 * the border, and a saddle between the bumps. */
static DataFrame *surface(void)
{
    enum { NX = 51, NY = 41, N = NX * NY };
    static double x[N], y[N], z[N];
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            int k = j * NX + i;
            x[k] = i * 0.2;
            y[k] = j * 0.2;
            double a = (x[k] - 3) * (x[k] - 3) + (y[k] - 4) * (y[k] - 4);
            double b = (x[k] - 7) * (x[k] - 7) + (y[k] - 4.5) * (y[k] - 4.5);
            double c = (x[k] - 9) * (x[k] - 9) + (y[k] - 0.5) * (y[k] - 0.5);
            z[k] = exp(-a / 4) + 0.8 * exp(-b / 3) - 0.6 * exp(-c / 2);
        }
    return df_new()->col_d("x", x, N)->col_d("y", y, N)->col_d("z", z, N)->$$;
}

static void test_geom_contour(void)
{
    cyplot_clear_error();
    DataFrame *df = surface();
    /* default: pretty(range(z), 10) levels in blue */
    golden_plot("geom_contour_default",
                cyplot(df, aes("x", "y", .z = "z"))->geom_contour()->render(480, 360));
    /* over a raster of z; bins, explicit breaks, styles */
    golden_plot("geom_contour_params",
                cyplot(df, aes("x", "y", .z = "z"))
                    ->geom_raster(aes(.fill = "z"))
                    ->geom_contour(.bins = 5, .colour = "white")
                    ->geom_contour(.breaks = cy_c(0.2, 0.7), .colour = "black", .linetype = "dashed",
                                   .linewidth = 0.8)
                    ->render(520, 360));
    df_free(df);
}

static void test_geom_density_2d(void)
{
    cyplot_clear_error();
    /* the ggplot2 example on mtcars: points and density contours */
    golden_plot("geom_density_2d",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->geom_density_2d()->render(480, 360));
    /* one density per group, contour levels shared across facets; h and bins */
    golden_plot("geom_density_2d_groups",
                cyplot(mtcars, aes("hp", "qsec", .colour = "factor(am)"))
                    ->geom_point()
                    ->geom_density_2d(.h = cy_c(80, 3), .bins = 6)
                    ->facet_wrap("~ vs")
                    ->render(560, 320));
}

static void test_geom_bin_2d_hex(void)
{
    cyplot_clear_error();
    /* fill = after_stat(count) by default, legend titled "count" */
    golden_plot("geom_bin_2d",
                cyplot(mpg, aes("displ", "hwy"))->geom_bin_2d()->render(480, 360));
    golden_plot("geom_bin_2d_bins",
                cyplot(mpg, aes("displ", "hwy"))->geom_bin_2d(.bins = 15, .colour = "white")->render(480, 360));
    golden_plot("geom_hex",
                cyplot(mpg, aes("displ", "hwy"))->geom_hex(.bins = 15)->render(480, 360));
    /* a fill constant replaces the count mapping (no legend) */
    golden_plot("geom_hex_fill",
                cyplot(mpg, aes("cty", "hwy"))
                    ->geom_hex(.bins = 10, .fill = "steelblue", .colour = "white", .alpha = 0.8)
                    ->render(400, 300));
}

/* geom_polygon: the example of ggplot2's reference (six polygons, then
 * each with a hole from the subgroup aesthetic). tools/ref/polygon.R draws
 * the same plots with ggplot2. */
static void test_geom_polygon(void)
{
    static const char *const ids[6] = { "1.1", "2.1", "1.2", "2.2", "1.3", "2.3" };
    static const double value[6] = { 3, 3.1, 3.1, 3.2, 3.15, 3.5 };
    static const double px[24] = { 2,   1,   1.1, 2.2, 1,   0,   0.3, 1.1, 2.2, 1.1, 1.2, 2.5,
                                    1.1, 0.3, 0.5, 1.2, 2.5, 1.2, 1.3, 2.7, 1.2, 0.5, 0.6, 1.3 };
    static const double py[24] = { -0.5, 0,   1,   0.5, 0,   0.5, 1.5, 1,   0.5, 1,   2.1, 1.7,
                                   1,    1.5, 2.2, 2.1, 1.7, 2.1, 3.2, 2.8, 2.1, 2.2, 3.3, 3.2 };
    const char *id[48];
    double x[48], y[48], v[48], sub[48];
    for (int k = 0; k < 6; k++) {
        double mx = 0, my = 0;
        for (int j = 0; j < 4; j++) mx += px[4 * k + j] / 4, my += py[4 * k + j] / 4;
        for (int j = 0; j < 4; j++) {
            int i = 4 * k + j, h = 24 + i;
            id[i] = id[h] = ids[k];
            v[i] = v[h] = value[k];
            x[i] = px[i], y[i] = py[i], sub[i] = 1;
            /* the hole: the ring shrunk halfway to its mean */
            x[h] = px[i] + 0.5 * (mx - px[i]), y[h] = py[i] + 0.5 * (my - py[i]), sub[h] = 2;
        }
    }
    cyplot_clear_error();
    DataFrame *poly = df_new()->col_s("id", id, 24)->col_d("value", v, 24)->col_d("x", x, 24)->col_d("y", y, 24)->$$;
    DataFrame *holes = df_new()
                           ->col_s("id", id, 48)->col_d("value", v, 48)->col_d("x", x, 48)->col_d("y", y, 48)
                           ->col_d("subid", sub, 48)->$$;
    golden_plot("geom_polygon_ids",
                cyplot(poly, aes("x", "y"))->geom_polygon(.mapping = aes(.fill = "value", .group = "id"))
                    ->render(480, 360));
    golden_plot("geom_polygon_holes",
                cyplot(holes, aes("x", "y"))
                    ->geom_polygon(.mapping = aes(.fill = "value", .group = "id", .subgroup = "subid"),
                                   .colour = "black", .linewidth = 0.4)
                    ->render(480, 360));
    /* munched in polar coordinates; alpha on the fill only */
    golden_plot("geom_polygon_polar",
                cyplot(holes, aes("x", "y", .fill = "id", .group = "id", .subgroup = "subid"))
                    ->geom_polygon(.colour = "grey20", .alpha = 0.6)
                    ->coord_polar()
                    ->render(480, 360));

    /* a pentagram: a plain polygon fills non-zero (the centre too), one
     * subgroup path fills even-odd (a hole) unless .rule = "winding"; an NA
     * row splits a polygon into pieces; annotate("polygon") */
    double sx[15], sy[15], sg[15];
    for (int s = 0; s < 3; s++)
        for (int j = 0; j < 5; j++) {
            double a = 3.14159265358979323846 * (0.5 + 0.8 * j);
            int i = 5 * s + j;
            sx[i] = 2.5 * s + cos(a), sy[i] = sin(a), sg[i] = 1;
        }
    DataFrame *star = df_new()->col_d("x", sx, 15)->col_d("y", sy, 15)->$$;
    golden_plot("geom_polygon_rules",
                cyplot(star, aes("x", "y"))
                    ->geom_polygon(.data = df_new()->col_d("x", sx, 5)->col_d("y", sy, 5), .colour = "black")
                    ->geom_polygon(.data = df_new()->col_d("x", sx + 5, 5)->col_d("y", sy + 5, 5)->col_d("s", sg, 5),
                                   .mapping = aes(.subgroup = "s"), .colour = "black")
                    ->geom_polygon(.data = df_new()->col_d("x", sx + 10, 5)->col_d("y", sy + 10, 5)->col_d("s", sg, 5),
                                   .mapping = aes(.subgroup = "s"), .rule = "winding", .colour = "black")
                    ->annotate("polygon", .xs = cy_c(-1, 6, 6, NAN, 2, 3, 2.5), .ys = cy_c(-1.4, -1.4, -1.2, NAN, 1.2, 1.2, 1.5),
                               .fill = "red", .alpha = 0.4)
                    ->coord_fixed()
                    ->render(480, 240));
    df_free(star);
    df_free(holes);
    df_free(poly);
}

static void test_orientation(void)
{
    cyplot_clear_error();
    /* discrete y, continuous x: horizontal boxes, dodged, keys turned */
    golden_plot("horizontal_boxplot",
                cyplot(mpg, aes("hwy", "class", .fill = "drv"))->geom_boxplot()->render(520, 400));
    /* only y mapped: stat_count counts along x */
    golden_plot("horizontal_bar",
                cyplot(mpg, aes(.y = "class", .fill = "drv"))->geom_bar()->render(480, 360));
    /* histogram and density of y; violins with an explicit orientation */
    golden_plot("horizontal_histogram",
                cyplot(mpg, aes(.y = "hwy"))
                    ->geom_histogram(.bins = 20, .fill = "grey60")
                    ->render(400, 320));
    golden_plot("horizontal_density_violin",
                cyplot(mpg, aes("hwy", "drv"))
                    ->geom_violin(.orientation = "y", .quantiles = cy_c(0.5), .quantile_linetype = "solid")
                    ->geom_point(.alpha = 0.3)
                    ->render(480, 320));
    /* ranges given on x: errorbars, pointranges, crossbars lie down */
    DataFrame *df = df_new()
                        ->col_s("grp", (const char *[]){ "a", "b", "c" }, 3)
                        ->col_d("m", (double[]){ 2, 3.5, 2.8 }, 3)
                        ->col_d("lo", (double[]){ 1.2, 2.9, 1.5 }, 3)
                        ->col_d("hi", (double[]){ 2.6, 4.4, 3.3 }, 3)
                        ->$$;
    golden_plot("horizontal_ranges",
                cyplot(df, aes("m", "grp", .xmin = "lo", .xmax = "hi"))
                    ->geom_crossbar(.width = 0.6, .fill = "grey90")
                    ->geom_errorbar(.width = 0.3, .colour = "red")
                    ->geom_pointrange(.colour = "blue", .shape = 17)
                    ->render(420, 300));
    df_free(df);
    /* smooth with orientation = "y": x fitted on y */
    golden_plot("horizontal_smooth",
                cyplot(mpg, aes("displ", "hwy"))
                    ->geom_point()
                    ->geom_smooth(.orientation = "y", .method = "lm", .formula = "y ~ poly(x, 2)")
                    ->render(420, 320));
    /* an invalid orientation is an error */
    Image *bad = cyplot(mpg, aes("hwy", "class"))->geom_boxplot(.orientation = "z")->render(200, 200);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "orientation must be \"x\" or \"y\"") != NULL);
    cyplot_clear_error();
}

static void test_after_stat_scale(void)
{
    cyplot_clear_error();
    /* a density-scaled histogram under its density curve; y titled "density" */
    golden_plot("after_stat_density",
                cyplot(mpg, aes("hwy"))
                    ->geom_histogram(aes(.y = "after_stat(density)"), .bins = 20, .fill = "grey70")
                    ->geom_density(.colour = "red")
                    ->render(420, 300));
    /* proportions within each group */
    golden_plot("after_stat_prop",
                cyplot(mpg, aes("class", .y = "after_stat(prop)", .fill = "drv", .group = "drv"))
                    ->geom_bar(.position = "dodge")
                    ->render(520, 300));
    /* contour lines coloured by their level */
    DataFrame *df = surface();
    golden_plot("after_stat_level",
                cyplot(df, aes("x", "y", .z = "z"))
                    ->geom_contour(aes(.colour = "after_stat(level)"))
                    ->render(480, 340));
    df_free(df);
    /* fill from the colour scale with alpha (also in the legend keys) */
    golden_plot("after_scale_fill",
                cyplot(mpg, aes("class", "hwy", .colour = "drv",
                                .fill = "after_scale(alpha(colour, 0.4))"))
                    ->geom_boxplot()
                    ->render(560, 360));
}

static void test_scale_transforms(void)
{
    cyplot_clear_error();
    /* log10 on both axes: breaks_log() fills a narrow range with 1-3-10 steps */
    golden_plot("scale_log10",
                cyplot(mtcars, aes("hp", "disp"))->geom_point()->scale_x_log10()->scale_y_log10()->render(420, 320));
    /* stats run on transformed data: a straight lm fit in log-log space */
    golden_plot("scale_log10_smooth",
                cyplot(mpg, aes("displ", "hwy"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->scale_x_log10(.name = "displacement (log)")
                    ->labs(.x = "ignored: the scale name wins")
                    ->render(420, 320));
    /* sqrt counts and a reversed axis */
    golden_plot("scale_sqrt",
                cyplot(mpg, aes("class"))->geom_bar()->scale_y_sqrt()->render(420, 300));
    golden_plot("scale_reverse",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->scale_x_reverse()
                    ->scale_y_continuous(.transform = "reverse")
                    ->render(400, 300));
    /* coord_cartesian() limits are given in data units */
    golden_plot("scale_log10_coord",
                cyplot(mtcars, aes("hp", "mpg"))
                    ->geom_point()
                    ->scale_x_log10()
                    ->coord_cartesian(.xlim = { 60, 200 })
                    ->render(400, 300));
    /* an unknown transform is an error */
    Image *bad = cyplot(mtcars, aes("hp", "mpg"))->geom_point()->scale_x_continuous(.transform = "log2")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "scale_x_continuous(.transform): unknown transform \"log2\"") != NULL);
    cyplot_clear_error();
}

static void test_scale_arguments(void)
{
    cyplot_clear_error();
    /* limits censor points outside (an NA side keeps the data range) */
    golden_plot("scale_limits",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->scale_x_continuous(.limits = { 2, 5 })
                    ->scale_y_continuous(.limits = { CY_NA, 30 })
                    ->render(400, 300));
    /* a bar past the limit is removed after stacking, as in ggplot2 */
    golden_plot("scale_limits_bars",
                cyplot(mpg, aes("class"))->geom_bar()->scale_y_continuous(.limits = { 0, 50 })->render(420, 300));
    /* breaks, labels and expansion */
    golden_plot("scale_breaks_labels",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->scale_x_continuous(.breaks = cy_c(2, 3, 4, 5), .labels = cy_s("two", "three", "four", "five"))
                    ->scale_y_continuous(.breaks = cy_c(15, 25, 35), .expand = expansion(.mult = { 0, 0.1 }))
                    ->render(400, 300));
    /* no breaks on y, ticks without labels on x */
    golden_plot("scale_no_breaks",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->scale_y_continuous(.breaks = CY_NO_BREAKS)
                    ->scale_x_continuous(.labels = CY_NO_LABELS)
                    ->render(400, 300));
    /* discrete limits (order, dropping "4"), labels, expansion */
    golden_plot("scale_discrete",
                cyplot(mpg, aes("drv", "hwy"))
                    ->geom_boxplot()
                    ->scale_x_discrete(.limits = cy_s("r", "f"), .labels = cy_s("rear", "front"),
                                       .expand = expansion(.add = { 1, 1 }))
                    ->render(400, 300));
    golden_plot("scale_discrete_breaks",
                cyplot(mpg, aes("class", "hwy"))
                    ->geom_boxplot()
                    ->scale_x_discrete(.breaks = cy_s("compact", "suv"), .name = "two of seven classes")
                    ->render(420, 300));
    /* breaks and labels of different lengths are an error */
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))
                     ->geom_point()
                     ->scale_x_continuous(.breaks = cy_c(2, 3), .labels = cy_s("a"))
                     ->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "breaks and labels have different lengths") != NULL);
    cyplot_clear_error();
    bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->scale_x_continuous(.labels = cy_s("a", "b"))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "scale_x_continuous(.labels): breaks and labels have different lengths") != NULL);
    cyplot_clear_error();
}

static void test_scale_manual_identity(void)
{
    cyplot_clear_error();
    /* manual colours with a title and renamed labels */
    golden_plot("scale_colour_manual",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                    ->geom_point()
                    ->scale_colour_manual(.values = cy_s("red", "blue", "darkgreen"), .name = "Drive",
                                          .labels = cy_s("4wd", "front", "rear"))
                    ->render(460, 320));
    /* limits (others take na_value), breaks in their own order */
    golden_plot("scale_manual_limits",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point()
                    ->scale_colour_manual(.values = cy_s("red", "blue", "orange"),
                                          .limits = cy_s("compact", "suv", "midsize"),
                                          .breaks = cy_s("suv", "compact"), .na_value = "grey80")
                    ->render(460, 320));
    /* shapes and sizes from numbers, one merged legend */
    golden_plot("scale_shape_size_manual",
                cyplot(mtcars, aes("wt", "mpg", .shape = "factor(cyl)", .size = "factor(cyl)"))
                    ->geom_point()
                    ->scale_shape_manual(.values = cy_s("1", "17", "15"))
                    ->scale_size_manual(.values = cy_s("2", "3", "5"))
                    ->render(420, 300));
    golden_plot("scale_linetype_manual",
                cyplot(mtcars, aes("wt", "mpg", .linetype = "factor(cyl)"))
                    ->geom_line()
                    ->scale_linetype_manual(.values = cy_s("solid", "dashed", "dotted"))
                    ->render(420, 300));
    /* identity: the data are the colours; no legend */
    DataFrame *df = df_new()
                        ->col_s("item", (const char *[]){ "a", "b", "c" }, 3)
                        ->col_d("n", (double[]){ 3, 5, 2 }, 3)
                        ->col_s("col", (const char *[]){ "tomato", "steelblue", "#33AA55" }, 3)
                        ->$$;
    golden_plot("scale_fill_identity",
                cyplot(df, aes("item", "n", .fill = "col"))->geom_col()->scale_fill_identity()->render(360, 280));
    df_free(df);
    /* too few values */
    Image *bad = cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                     ->geom_point()
                     ->scale_colour_manual(.values = cy_s("red", "blue"))
                     ->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "insufficient values: 3 needed but only 2 provided") != NULL);
    cyplot_clear_error();
}

static void test_scale_gradients(void)
{
    cyplot_clear_error();
    golden_plot("scale_colour_gradient",
                cyplot(mtcars, aes("wt", "mpg", .colour = "hp"))
                    ->geom_point(.size = 2.5)
                    ->scale_colour_gradient(.low = "yellow", .high = "darkred", .name = "Horsepower")
                    ->render(440, 320));
    DataFrame *df = surface();
    /* red - white - blue around 0 */
    golden_plot("scale_fill_gradient2",
                cyplot(df, aes("x", "y", .fill = "z"))->geom_raster()->scale_fill_gradient2()->render(460, 320));
    /* colours at positions; limits (outside: na_value), breaks and labels */
    golden_plot("scale_fill_gradientn",
                cyplot(df, aes("x", "y", .fill = "z"))
                    ->geom_raster()
                    ->scale_fill_gradientn(.colours = cy_s("navy", "white", "orange", "darkred"),
                                           .values = cy_c(0, 0.4, 0.8, 1), .limits = { -0.4, 1 },
                                           .breaks = cy_c(0, 0.5, 1), .labels = cy_s("zero", "half", "one"),
                                           .na_value = "black")
                    ->render(460, 320));
    df_free(df);
    /* a continuous colour scale shown as keys */
    golden_plot("scale_gradient_legend",
                cyplot(mtcars, aes("wt", "mpg", .colour = "hp"))
                    ->geom_point(.size = 2.5)
                    ->scale_colour_gradient(.guide = "legend")
                    ->render(440, 320));
}

static void test_scale_brewer(void)
{
    cyplot_clear_error();
    golden_plot("scale_fill_brewer",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->scale_fill_brewer(.palette = "Set1")->render(460, 300));
    /* a palette by index within its type */
    golden_plot("scale_colour_brewer_div",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point()
                    ->scale_colour_brewer(.type = "div", .palette = "2")
                    ->render(460, 320));
    DataFrame *df = surface();
    golden_plot("scale_fill_distiller",
                cyplot(df, aes("x", "y", .fill = "z"))->geom_raster()->scale_fill_distiller(.palette = "Spectral")->render(460, 320));
    /* binned: whole bins and a coloursteps legend */
    golden_plot("scale_fill_fermenter",
                cyplot(df, aes("x", "y", .fill = "z"))
                    ->geom_raster()
                    ->scale_fill_fermenter(.palette = "Greens", .direction = 1)
                    ->render(460, 320));
    df_free(df);
    Image *bad = cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()->scale_colour_brewer(.palette = "Nope")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "unknown palette \"Nope\"") != NULL);
    cyplot_clear_error();
}

static void test_scale_viridis(void)
{
    cyplot_clear_error();
    golden_plot("scale_colour_viridis_d",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->scale_colour_viridis_d()->render(460, 320));
    golden_plot("scale_fill_viridis_d_magma",
                cyplot(mpg, aes("class", .fill = "drv"))
                    ->geom_bar()
                    ->scale_fill_viridis_d(.option = "magma", .begin = 0.2, .end = 0.8)
                    ->render(460, 300));
    DataFrame *df = surface();
    golden_plot("scale_fill_viridis_c",
                cyplot(df, aes("x", "y", .fill = "z"))
                    ->geom_raster()
                    ->scale_fill_viridis_c(.option = "plasma", .direction = -1)
                    ->render(460, 320));
    golden_plot("scale_fill_viridis_b",
                cyplot(df, aes("x", "y", .fill = "z"))->geom_raster()->scale_fill_viridis_b()->render(460, 320));
    df_free(df);
    Image *bad = cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()->scale_colour_viridis_d(.option = "Z")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "unknown option \"Z\"") != NULL);
    cyplot_clear_error();
}

static void test_label_fn(void)
{
    cyplot_clear_error();
    golden_plot("scale_label_fn",
                cyplot(mpg, aes("displ", "hwy", .colour = "cty"))
                    ->geom_point()
                    ->scale_x_continuous(.label_fn = label_number(.accuracy = 0.1, .suffix = " L"))
                    ->scale_y_continuous(.label_fn = label_dollar())
                    ->scale_colour_gradient(.label_fn = label_percent(.scale = 1))
                    ->render(460, 320));
}

static void test_date_scales(void)
{
    cyplot_clear_error();
    /* ggplot(economics, aes(date, unemploy)) + geom_line(): decades */
    golden_plot("scale_date_economics",
                cyplot(economics, aes("date", "unemploy"))->geom_line()->render(480, 300));
    /* date_breaks / date_labels, limits from strings */
    golden_plot("scale_date_options",
                cyplot(economics, aes("date", "psavert"))
                    ->geom_line(.colour = "steelblue")
                    ->scale_x_date(.date_breaks = "2 years", .date_labels = "%y", .date_minor_breaks = "1 year",
                                   .limits = cy_s("2000-01-01", "2012-12-31"))
                    ->render(480, 300));
    /* date-times: hours, labelled with the day */
    DataFrame *df = df_new()
                        ->col_datetime("t", (const char *[]){ "2024-03-01 08:00", "2024-03-01 14:30",
                                                              "2024-03-01 21:00", "2024-03-02 05:15",
                                                              "2024-03-02 13:00" }, 5)
                        ->col_d("v", (double[]){ 3, 5, 4, 7, 6 }, 5)
                        ->$$;
    golden_plot("scale_datetime",
                cyplot(df, aes("t", "v"))->geom_line()->geom_point()->render(440, 280));
    df_free(df);
    Image *bad = cyplot(economics, aes("date", "unemploy"))->geom_line()->scale_x_date(.date_breaks = "2 fortnights")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "scale_x_date(.date_breaks): invalid width \"2 fortnights\"") != NULL);
    cyplot_clear_error();
}

static void test_coord_flip(void)
{
    cyplot_clear_error();
    golden_plot("coord_flip_boxplot",
                cyplot(mpg, aes("class", "hwy"))->geom_boxplot()->coord_flip()->render(460, 320));
    /* text stays upright; counts at the bar ends */
    golden_plot("coord_flip_bar_text",
                cyplot(mpg, aes("class"))
                    ->geom_bar(.fill = "grey60")
                    ->geom_text(aes(.label = "after_stat(count)"), .stat = "count", .hjust = -0.2)
                    ->coord_flip()
                    ->render(460, 320));
    /* point shapes stay upright; labs(x) titles the vertical axis; ylim */
    golden_plot("coord_flip_points",
                cyplot(mtcars, aes("wt", "mpg", .shape = "factor(cyl)"))
                    ->geom_point(.size = 3)
                    ->labs(.x = "Weight")
                    ->coord_flip(.ylim = { 10, 30 })
                    ->render(440, 320));
    /* a horizontal layer turned back upright */
    golden_plot("coord_flip_horizontal_layer",
                cyplot(mpg, aes("hwy", "class"))->geom_boxplot()->coord_flip()->render(460, 320));
}

static void test_coord_fixed(void)
{
    cyplot_clear_error();
    /* one unit is as long on both axes: a wide, flat panel, centred */
    golden_plot("coord_fixed_equal",
                cyplot(mtcars, aes("mpg", "qsec"))->geom_point()->coord_equal()->render(480, 360));
    /* ratio, with facets and a legend */
    golden_plot("coord_fixed_facets",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(gear)"))
                    ->geom_point()
                    ->facet_wrap("~ am")
                    ->coord_fixed(.ratio = 1.0 / 5)
                    ->render(560, 360));
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->coord_fixed(.ratio = -1)->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "coord_fixed(.ratio): ratio must be a positive number") != NULL);
    cyplot_clear_error();
}

static void test_coord_trans(void)
{
    cyplot_clear_error();
    /* the fitted line bends; breaks are the untransformed scale's */
    golden_plot("coord_trans_loglog",
                cyplot(mpg, aes("displ", "hwy"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->coord_transform(.x = "log10", .y = "log10")
                    ->render(480, 360));
    golden_plot("coord_trans_bars", cyplot(mpg, aes("class"))->geom_bar()->coord_transform(.y = "sqrt")->render(480, 360));
    /* log(0) is squished onto the panel edge */
    golden_plot("coord_trans_area",
                cyplot(economics, aes("date", "unemploy"))
                    ->geom_area(.fill = "grey70")
                    ->geom_line()
                    ->coord_transform(.y = "log10", .ylim = { 2000, 16000 })
                    ->render(480, 360));
    DataFrame *sg = df_new()
                        ->col_d("x", (double[]){ 2 }, 1)
                        ->col_d("y", (double[]){ 30 }, 1)
                        ->col_d("xend", (double[]){ 5 }, 1)
                        ->col_d("yend", (double[]){ 12 }, 1)
                        ->$$;
    golden_plot("coord_trans_lines",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_abline(.intercept = 37, .slope = -5)
                    ->geom_segment(aes(.x = "x", .y = "y", .xend = "xend", .yend = "yend"), sg, .colour = "red")
                    ->coord_transform(.x = "sqrt", .y = "reverse")
                    ->render(480, 360));
    df_free(sg);
    golden_plot("coord_trans_limits",
                cyplot(mtcars, aes("disp", "mpg"))
                    ->geom_point()
                    ->coord_transform(.x = "log10", .xlim = { 100, 400 }, .expand = 0)
                    ->render(480, 360));
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->coord_transform(.x = "logit")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "coord_transform(): unknown transformation \"logit\"") != NULL);
    cyplot_clear_error();
}

static void test_coord_polar(void)
{
    cyplot_clear_error();
    /* a pie: stacked bars of width 1 around theta = y */
    DataFrame *pie = df_new()
                         ->col_s("x", (const char *[]){ "1", "1", "1", "1" }, 4)
                         ->col_s("part", (const char *[]){ "a", "b", "c", "d" }, 4)
                         ->col_d("n", (double[]){ 10, 20, 30, 40 }, 4)
                         ->$$;
    golden_plot("coord_polar_pie",
                cyplot(pie, aes("x", "n", .fill = "part"))
                    ->geom_col(.width = 1)
                    ->coord_polar(.theta = "y")
                    ->render(480, 360));
    df_free(pie);
    /* bars become wedges; theta labels clipped to the panel */
    golden_plot("coord_polar_bars",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->coord_polar()->render(480, 360));
    /* munched line and ribbon; start and direction */
    golden_plot("coord_polar_smooth",
                cyplot(mtcars, aes("disp", "mpg"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->coord_polar(.start = 3.14159265358979323846 / 4, .direction = -1)
                    ->render(480, 360));
    /* reference lines: a circle and a spoke; facets */
    golden_plot("coord_polar_facets",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_hline(.yintercept = 20, .colour = "red")
                    ->geom_vline(.xintercept = 3, .colour = "blue")
                    ->facet_wrap("~ am")
                    ->coord_polar()
                    ->render(560, 320));
    /* a straight data line is a spiral */
    DataFrame *sp = df_new()->col_d("x", (double[]){ 1, 10 }, 2)->col_d("y", (double[]){ 1, 10 }, 2)->$$;
    golden_plot("coord_polar_spiral",
                cyplot(sp, aes("x", "y"))->geom_line()->geom_point()->coord_polar()->render(360, 360));
    df_free(sp);
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->coord_polar(.theta = "r")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "coord_polar(.theta): theta must be \"x\" or \"y\"") != NULL);
    cyplot_clear_error();
}

static void test_coord_radial(void)
{
    const double pi = 3.14159265358979323846;
    cyplot_clear_error();
    /* expanded scales, theta axis with ticks, r axis outside */
    golden_plot("coord_radial_bars",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->coord_radial()->render(480, 360));
    /* a partial arc with a hole: the r axis inside along the start edge */
    golden_plot("coord_radial_arc",
                cyplot(mtcars, aes("disp", "mpg"))
                    ->geom_point()
                    ->coord_radial(.start = -0.4 * pi, .end = 0.4 * pi, .inner_radius = 0.3)
                    ->render(480, 360));
    golden_plot("coord_radial_smooth",
                cyplot(mtcars, aes("disp", "mpg"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->coord_radial(.expand = 0)
                    ->render(480, 360));
    /* reversed theta and r, theta = "y" */
    golden_plot("coord_radial_reverse",
                cyplot(mtcars, aes("mpg", "disp"))
                    ->geom_point()
                    ->coord_radial(.theta = "y", .start = 0, .end = 1.5 * pi, .reverse = "thetar")
                    ->render(480, 360));
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->coord_radial(.reverse = "both")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "coord_radial(.reverse): reverse must be") != NULL);
    cyplot_clear_error();
}

static void test_aes_expressions(void)
{
    cyplot_clear_error();
    /* arithmetic positions; a comparison maps to a FALSE / TRUE legend */
    golden_plot("aes_expr_arith",
                cyplot(mpg, aes("displ * 2", "hwy/cty", .colour = "hwy > 25"))->geom_point()->render(480, 360));
    /* functions: binned x, transformed y */
    golden_plot("aes_expr_cut_width",
                cyplot(mpg, aes("cut_width(displ, 1)", "log(hwy)"))->geom_boxplot()->render(480, 360));
    /* string literals: constant discrete mappings titled by the aesthetic;
     * after_stat() expressions */
    golden_plot("aes_expr_literal",
                cyplot(mpg, aes("displ", "hwy"))
                    ->geom_point(aes(.colour = "'points'"))
                    ->geom_smooth(aes(.colour = "\"lm fit\""), .method = "lm")
                    ->render(480, 360));
    golden_plot("aes_expr_after_stat",
                cyplot(mpg, aes("hwy"))
                    ->geom_histogram(aes(.y = "after_stat(count / max(count))", .fill = "after_stat(count > 20)"),
                                     .binwidth = 2)
                    ->render(480, 360));
    /* a facet on an expression; a layer whose data lacks cyl repeats */
    DataFrame *ref = df_new()->col_d("m", (double[]){ 25 }, 1)->$$;
    golden_plot("aes_expr_facet",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_hline(aes(.yintercept = "m"), ref, .colour = "red")
                    ->facet_wrap("~ cyl > 4")
                    ->render(480, 300));
    df_free(ref);
}

static void test_annotate(void)
{
    cyplot_clear_error();
    golden_plot("annotate_all",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->annotate("rect", .xmin = 3, .xmax = 4.2, .ymin = -INFINITY, .ymax = INFINITY, .alpha = 0.2,
                               .fill = "blue")
                    ->annotate("segment", .x = 2.5, .xend = 4, .y = 15, .yend = 25, .colour = "red")
                    ->annotate("text", .xs = cy_c(2, 5), .ys = cy_c(30, 15), .labels = cy_s("start", "end"),
                               .fontface = "bold")
                    ->annotate("label", .x = 4, .y = 32, .label = "a label")
                    ->annotate("point", .x = 5.4, .y = 10.4, .size = 5, .colour = "orange", .shape = 1)
                    ->annotate("text", .x = INFINITY, .y = INFINITY, .label = "corner", .hjust = 1.1, .vjust = 1.5)
                    ->render(480, 360));
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->annotate("blob", .x = 1)->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "annotate(): unknown geom \"blob\"") != NULL);
    cyplot_clear_error();
    bad = cyplot(mtcars, aes("wt", "mpg"))->annotate("point", .xs = cy_c(1, 2), .ys = cy_c(1, 2, 3))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "annotate(): unequal parameter lengths") != NULL);
    cyplot_clear_error();
    bad = cyplot(mtcars, aes("wt", "mpg"))->annotate("point")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "annotate(): no position given") != NULL);
    cyplot_clear_error();
}

static void test_legend_guides(void)
{
    cyplot_clear_error();
    /* a horizontal legend wraps into rows of 5, filled by column */
    golden_plot("guides_bottom_default",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point()
                    ->theme(.legend_position = "bottom")
                    ->render(480, 360));
    golden_plot("guides_ncol_reverse",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point()
                    ->guides(.colour = guide_legend(.ncol = 2, .reverse = 1, .title = "Class"))
                    ->render(480, 360));
    golden_plot("guides_nrow_byrow",
                cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point()
                    ->guides(.colour = guide_legend(.nrow = 3))->theme(.legend_byrow = 1)
                    ->theme(.legend_position = "bottom")
                    ->render(480, 360));
    /* legend keys for a continuous colour; order; guide_none() */
    golden_plot("guides_order_legend",
                cyplot(mpg, aes("displ", "hwy", .colour = "cty", .size = "cyl", .shape = "drv"))
                    ->geom_point()
                    ->guides(.colour = guide_legend(.order = 2), .shape = guide_legend(.order = 1),
                             .size = guide_none())
                    ->render(480, 360));
    golden_plot("guides_colourbar_reverse",
                cyplot(mpg, aes("displ", "hwy", .colour = "cty"))
                    ->geom_point()
                    ->guides(.colour = guide_colourbar(.reverse = 1, .title = "City"))
                    ->render(480, 360));
    Image *bad = cyplot(mpg, aes("displ", "hwy", .size = "cty"))
                     ->geom_point()
                     ->guides(.size = guide_colourbar())
                     ->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "guides(): size: guide_colourbar() is for colour and fill") != NULL);
    cyplot_clear_error();
    bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()->guides(.colour = guide_legend(.nrow = 0))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "nrow and ncol must be at least 1") != NULL);
    cyplot_clear_error();
}

static void test_title_alignment(void)
{
    cyplot_clear_error();
#define TITLED_                                                                                        \
    cyplot(mpg, aes("displ", "hwy", .colour = "drv"))                                                  \
        ->geom_point()                                                                                 \
        ->labs(.title = "Centred title", .subtitle = "Subtitle on the right", .caption = "Caption on the left") \
        ->theme(.plot_title = element_text(.hjust = 0.5), .plot_subtitle = element_text(.hjust = 1),  \
                .plot_caption = element_text(.hjust = 0))
    golden_plot("titles_plot_position",
                TITLED_->theme(.plot_title_position = "plot", .plot_caption_position = "plot")->render(480, 360));
    golden_plot("titles_panel_position", TITLED_->theme(.legend_position = "left")->render(480, 360));
    golden_plot("titles_plot_left_legend",
                TITLED_->theme(.legend_position = "left", .plot_title_position = "plot",
                               .plot_caption_position = "plot")
                    ->render(480, 360));
#undef TITLED_
    Image *bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()->theme(.plot_caption_position = "left")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "plot_caption_position must be \"panel\" or \"plot\"") != NULL);
    cyplot_clear_error();
}

static void test_ggplot2_4_styles(void)
{
    cyplot_clear_error();
    /* boxplot parts (ggplot2 4.0): staples, a red median, dashed whiskers, a thick box */
    golden_plot("boxplot_parts",
                cyplot(mpg, aes("class", "hwy"))
                    ->geom_boxplot(.staplewidth = 0.5, .median_colour = "red", .whisker_linetype = "dashed",
                                   .box_linewidth = 1)
                    ->render(480, 360));
    /* violin quantiles of the data, styled */
    golden_plot("violin_quantile_style",
                cyplot(mpg, aes("drv", "hwy"))
                    ->geom_violin(.quantile_linetype = "dashed", .quantile_colour = "blue",
                                  .quantiles = cy_c(0.1, 0.9))
                    ->render(480, 360));
    /* label border and text colours */
    DataFrame *d = df_new()
                       ->col_d("wt", (double[]){ 2.62, 2.875, 2.32, 3.215, 3.44, 3.46, 3.57, 3.19 }, 8)
                       ->col_d("mpg", (double[]){ 21, 21, 22.8, 21.4, 18.7, 18.1, 14.3, 24.4 }, 8)
                       ->col_s("lab", (const char *[]){ "Mazda RX4", "Mazda RX4 Wag", "Datsun 710", "Hornet 4 Drive",
                                                         "Hornet Sportabout", "Valiant", "Duster 360", "Merc 240D" },
                               8)
                       ->$$;
    golden_plot("label_colours",
                cyplot(d, aes("wt", "mpg", .label = "lab"))
                    ->geom_label(.border_colour = "blue", .text_colour = "red", .fill = "lightyellow")
                    ->render(480, 360));
    df_free(d);
}

static void test_theme_ink_paper(void)
{
    cyplot_clear_error();
    /* ggplot2 4.0: theme colours and geom defaults mixed from ink and paper */
    golden_plot("theme_ink_paper",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->theme_grey(.ink = "white", .paper = "grey20")
                    ->render(480, 360));
    golden_plot("theme_ink_geoms",
                cyplot(mpg, aes("class", "hwy"))
                    ->geom_boxplot()
                    ->geom_bar(aes(.y = "after_stat(count) / 2"), .alpha = 0.3)
                    ->geom_smooth(aes(.group = "1"), .method = "lm")
                    ->facet_wrap("~ year")
                    ->theme_bw(.ink = "navy", .paper = "ivory", .accent = "darkorange")
                    ->render(560, 360));
    Image *bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()->theme_grey(.paper = "nocolour")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "(.paper): unknown colour \"nocolour\"") != NULL);
    cyplot_clear_error();
}

static void test_geom_reference_lines(void)
{
    cyplot_clear_error();
    /* parameter intercepts (an explicit 0 is honoured), a mapped vline
     * layer, abline default and with parameters */
    DataFrame *cuts = df_new()->col_d("w", (double[]){ 2.5, 4.5 }, 2)->$$;
    golden_plot("geom_reflines",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_hline(.yintercept = 20, .colour = "firebrick", .linetype = "dashed")
                    ->geom_vline(aes(.xintercept = "w"), cuts, .colour = "steelblue", .linewidth = 1)
                    ->geom_abline(.intercept = 37.285, .slope = -5.344, .colour = "darkgreen")
                    ->geom_hline(.yintercept = 0) /* outside the data: extends the axis */
                    ->render(480, 360));
    df_free(cuts);
}

static void test_labels(void)
{
    cyplot_clear_error();
    golden_plot("labs_all",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->labs(.title = "Fuel economy declines with weight",
                           .subtitle = "Motor Trend 1974 road tests",
                           .caption = "Source: mtcars", .x = "Weight (1000 lbs)")
                    ->ylab("Miles per gallon")
                    ->render(480, 360));
    /* "" removes titles; ggtitle sets title and subtitle */
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->xlab("")->ylab("")->$$;
    $(p)->ggtitle("Only a title");
    CHECK_STR_EQ(p->impl_->title, "Only a title");
    golden_plot("labs_none", $(p)->render(320, 240));
    cyplot_free(p);
}

static void test_coord_cartesian(void)
{
    cyplot_clear_error();
    /* zoom: points outside are clipped, not dropped; the histogram's counts
     * are unchanged by the zoom (stats see all data) */
    golden_plot("coord_zoom",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point(.size = 3)
                    ->geom_line(.colour = "grey50")
                    ->coord_cartesian(.xlim = { 2, 4 }, .ylim = { 15, 25 })
                    ->render(400, 300));
    golden_plot("coord_noexpand",
                cyplot(mpg, aes("hwy"))
                    ->geom_histogram(.binwidth = 2, .fill = "grey60", .colour = "white")
                    ->coord_cartesian(.expand = 0)
                    ->render(400, 300));
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->coord_cartesian(.ylim = { 30, 10 })->$$;
    CHECK_NEAR(p->impl_->ylim[0], 10, 0);   /* reversed pair accepted */
    CHECK(p->impl_->xlim[0] != p->impl_->xlim[0]); /* xlim left out: NA */
    CHECK_EQ_INT(p->impl_->expand, 1);
    cyplot_free(p);
}

static void test_guide_axis(void)
{
    cyplot_clear_error();
    golden_plot("guide_axis_angle45",
                cyplot(mpg, aes("manufacturer"))->geom_bar()
                    ->guides(.x = guide_axis(.angle = 45))->render(480, 360));
    golden_plot("guide_axis_angle90",
                cyplot(mpg, aes("manufacturer"))->geom_bar()
                    ->guides(.x = guide_axis(.angle = 90))->render(480, 360));
    golden_plot("guide_axis_dodge",
                cyplot(mpg, aes("manufacturer"))->geom_bar()
                    ->guides(.x = guide_axis(.n_dodge = 2))->render(480, 300));
    golden_plot("guide_axis_overlap",
                cyplot(mpg, aes("manufacturer"))->geom_bar()
                    ->guides(.x = guide_axis(.check_overlap = 1))->render(360, 260));
}

static void test_colourbar(void)
{
    cyplot_clear_error();
    golden_plot("legend_colourbar",
                cyplot(mtcars, aes("wt", "mpg", .colour = "hp"))->geom_point(.size = 2.5)->render(480, 360));
    /* continuous size: keys at the breaks, growing with the points */
    golden_plot("legend_size",
                cyplot(mtcars, aes("wt", "mpg", .size = "hp"))->geom_point(.alpha = 0.6)->render(480, 360));
}

static void test_legend_merge_golden(void)
{
    cyplot_clear_error();
    golden_plot("legend_merged",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)", .shape = "factor(cyl)"))
                    ->geom_point(.size = 2.5)->labs(.colour = "Cylinders", .shape = "Cylinders")
                    ->render(480, 360));
}

static void test_legend_positions(void)
{
    cyplot_clear_error();
    const char *names[6] = { "legend_right", "legend_left", "legend_top", "legend_bottom",
                             "legend_none", "legend_inside" };
    for (int pos = 0; pos < 6; pos++) {
        Plot *p = cyplot(mpg, aes("displ", "hwy", .colour = "drv", .size = "cyl"))
                      ->geom_point(.alpha = 0.7)->$$;
        p->impl_->theme.legend_position = (cy_legend_pos)pos;
        p->impl_->theme.legend_inside[0] = 0.98; /* top-right corner inside */
        p->impl_->theme.legend_inside[1] = 0.98;
        golden_plot(names[pos], $(p)->render(520, 380));
        cyplot_free(p);
    }
    /* a horizontal colour bar at the bottom */
    Plot *q = cyplot(mtcars, aes("wt", "mpg", .colour = "hp"))->geom_point(.size = 2)->$$;
    q->impl_->theme.legend_position = CY_LEGEND_BOTTOM;
    golden_plot("legend_bottom_colourbar", $(q)->render(420, 340));
    cyplot_free(q);
}

static void test_theme_grey_sizes(void)
{
    cyplot_clear_error();
    /* base_size scales every text and margin; base_line_size the lines */
    golden_plot("theme_grey_16",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))->geom_point()
                    ->labs(.title = "theme_grey(16)")->theme_grey(16)->render(520, 400));
    golden_plot("theme_gray_8_lines",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->theme_gray(.base_size = 8, .base_line_size = 1)->render(360, 260));
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->theme_grey(-3)->$$;
    CHECK(cyplot_failed(p));
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_theme_overrides(void)
{
    cyplot_clear_error();
    golden_plot("theme_overrides",
                cyplot(mpg, aes("class", "hwy", .colour = "drv"))
                    ->geom_point()
                    ->labs(.title = "Highway mileage by class")
                    ->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1, .vjust = 1),
                            .panel_grid_minor = element_blank(),
                            .panel_grid_major_x = element_blank(),
                            .plot_title = element_text(.size = rel(1.4), .face = "bold", .colour = "navy"),
                            .panel_background = element_rect(.fill = "white", .colour = "grey50"),
                            .panel_grid_major_y = element_line(.colour = "grey85", .linetype = "dashed"),
                            .legend_position = "bottom", .plot_title_position = "plot")
                    ->render(480, 380));
    /* theme() merges: a later call only changes what it sets */
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->theme(.axis_text = element_text(.colour = "red"))
                  ->theme(.axis_text = element_text(.size = 14))->$$;
    cy_text_el at = cy_theme_text(&p->impl_->theme, CY_EL_AXIS_TEXT_X);
    char b[10];
    cy_color_to_hex(at.colour, b);
    CHECK_STR_EQ(b, "#FF0000");
    CHECK_NEAR(at.size, 14, 0);
    CHECK_NEAR(cy_theme_line(&p->impl_->theme, CY_EL_PANEL_GRID).linewidth, 0.5, 0); /* untouched */
    /* errors: wrong element kind, unknown position */
    $(p)->theme(.panel_grid = element_text(.size = 3));
    CHECK(cyplot_failed(p));
    CHECK(strstr(cyplot_last_error(), "panel.grid needs element_line()") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    p = cyplot(mtcars, aes("wt", "mpg"))->theme(.legend_position = "middle")->$$;
    CHECK(strstr(cyplot_last_error(), "unknown legend_position") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    /* legend_position_inside implies "inside" */
    p = cyplot(mtcars, aes("wt", "mpg"))->theme(.legend_position_inside = { 0.1, 0.9 })->$$;
    CHECK_EQ_INT(p->impl_->theme.legend_position, CY_LEGEND_INSIDE);
    cyplot_free(p);
}

/* The same plot with a legend, under a given complete theme. */
static Plot *theme_demo(void)
{
    return cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
        ->geom_point()
        ->labs(.title = "Engine size and highway mileage");
}

static void test_themes_bw_minimal_classic(void)
{
    cyplot_clear_error();
    golden_plot("theme_bw", theme_demo()->theme_bw()->render(480, 360));
    golden_plot("theme_minimal", theme_demo()->theme_minimal()->render(480, 360));
    golden_plot("theme_classic", theme_demo()->theme_classic()->render(480, 360));
}

static void test_themes_light_dark_void(void)
{
    cyplot_clear_error();
    golden_plot("theme_light", theme_demo()->theme_light()->render(480, 360));
    golden_plot("theme_dark", theme_demo()->theme_dark()->render(480, 360));
    golden_plot("theme_void", theme_demo()->theme_void()->render(480, 360));
}

static void test_facet_wrap(void)
{
    cyplot_clear_error();
    /* the classic: 7 classes -> 3 x 3 (n2mfrow), axes only at the edges */
    golden_plot("facet_wrap_class",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ class")->render(600, 480));
    /* ncol, a layer without the facet variable (repeats in every panel), legend */
    golden_plot("facet_wrap_cyl",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                    ->geom_point()
                    ->geom_hline(.yintercept = 25, .linetype = "dashed")
                    ->facet_wrap("~ cyl", .ncol = 2)
                    ->render(560, 440));
    /* stats per panel: histograms */
    golden_plot("facet_wrap_hist",
                cyplot(iris, aes("Sepal.Length"))->geom_histogram(.binwidth = 0.25)
                    ->facet_wrap("~ Species", .ncol = 1)->render(420, 480));
    /* errors */
    Plot *p = cyplot(mpg, aes("displ", "hwy"))->facet_wrap("drv ~ cyl")->$$;
    CHECK(strstr(cyplot_last_error(), "one-sided formula") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    p = cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ nope")->$$;
    CHECK($(p)->render(100, 100) == NULL);
    CHECK(strstr(cyplot_last_error(), "no layer has the variable \"nope\"") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_facet_grid(void)
{
    cyplot_clear_error();
    /* rows ~ cols: every combination, including empty panels */
    golden_plot("facet_grid_drv_cyl",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_grid("drv ~ cyl")->render(600, 460));
    /* one-sided grids */
    golden_plot("facet_grid_cols",
                cyplot(mpg, aes("cty", "hwy", .colour = "class"))->geom_point()
                    ->facet_grid(". ~ year")->render(560, 320));
    golden_plot("facet_grid_rows",
                cyplot(mpg, aes("class"))->geom_bar()->facet_grid("drv ~ .")
                    ->guides(.x = guide_axis(.angle = 45))->render(420, 480));
    Plot *p = cyplot(mpg, aes("displ", "hwy"))->facet_grid("drv")->$$;
    CHECK(strstr(cyplot_last_error(), "needs '~'") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_facet_strips(void)
{
    cyplot_clear_error();
    /* two variables: two stacked strips per panel (label_value, multi_line) */
    golden_plot("facet_strips_two_vars",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ year + drv")->render(600, 420));
    /* strips under other themes and with theme() overrides */
    golden_plot("facet_strips_bw",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_grid("drv ~ year")->theme_bw()
                    ->render(480, 400));
    golden_plot("facet_strips_dark",
                cyplot(mpg, aes("displ", "hwy"))->geom_point(.colour = "white")
                    ->facet_wrap("~ drv")->theme_dark()->render(480, 260));
    golden_plot("facet_strips_custom",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ drv")
                    ->theme_minimal()
                    ->theme(.strip_text = element_text(.face = "bold", .size = rel(1.1), .hjust = 0),
                            .strip_background = element_rect(.fill = "grey90", .colour = "NA"))
                    ->render(480, 260));
}

/* The strip labels of one strip set (see cy_labeller_apply), joined by
 * " / " for comparison with what ggplot2 4.0.4 draws. */
static void check_labels(const CyLabeller *pub, int margin, const char *const *names, const char *const *vals,
                         int nv, const char *expect)
{
    cy_labeller l;
    char err[200], out[4][CY_LABEL_MAX], got[512] = "";
    if (cy_labeller_compile(&l, pub, err, sizeof err)) {
        CYT_FAIL_("labeller: %s", err);
        return;
    }
    int n = cy_labeller_apply(&l, margin, names, vals, nv, out);
    for (int k = 0; k < n; k++) {
        if (k) strcat(got, " / ");
        strcat(got, out[k]);
    }
    CHECK_STR_EQ(got, expect);
    cy_labeller_free(&l);
}

/* Facet labellers: the strings ggplot2 4.0.4 draws (tools/ref/labeller.R),
 * then goldens. */
static void test_facet_labellers(void)
{
    const char *nm[2] = { "cyl", "drv" }, *v64[2] = { "6", "4" }, *v6f[2] = { "6", "f" };
    CyLabeller none = { 0 };
    check_labels(&none, 2, nm, v64, 2, "6 / 4");
    check_labels(&label_value(), 2, nm, v64, 2, "6 / 4");
    check_labels(&label_both(), 2, nm, v64, 2, "cyl: 6 / drv: 4");
    check_labels(&label_value(.multi_line = 0), 2, nm, v64, 2, "6, 4");
    check_labels(&labeller(.multi_line = 0), 2, nm, v64, 2, "6, 4");
    check_labels(&label_both(.multi_line = 0), 2, nm, v64, 2, "cyl, drv: 6, 4");
    check_labels(&label_both(.sep = " = "), 2, nm, v64, 1, "cyl = 6");
    check_labels(&label_context(), 2, nm, v64, 2, "cyl: 6 / drv: 4");
    check_labels(&label_context(), 2, nm, v64, 1, "6");
    check_labels(&labeller(.vars = { { "drv", &as_labeller(cy_s("f", "Front")) }, { "cyl", &label_both() } }), 2,
                 nm, v6f, 2, "cyl: 6 / Front");
    check_labels(&labeller(.vars = { { "drv", &as_labeller(cy_s("f", "Front")) }, { "cyl", &label_both() } }), 2,
                 nm, v64, 2, "cyl: 6 / 4");
    check_labels(&labeller(.vars = { { "drv", &as_labeller(cy_s("f", "Front")) }, { "cyl", &label_both() } },
                           .multi_line = 0),
                 2, nm, v6f, 2, "cyl: 6, Front");
    check_labels(&labeller(.fn = "label_both", .multi_line = 0), 2, nm, v6f, 2, "cyl: 6, drv: f");
    check_labels(&labeller(.cols = &label_both()), 2, nm, v64, 2, "cyl: 6 / drv: 4");
    check_labels(&labeller(.rows = &label_both()), 2, nm, v64, 2, "cyl: 6 / drv: 4");
    check_labels(&labeller(.rows = &label_both()), 1, nm, v64, 1, "6");
    check_labels(&labeller(.rows = &label_both()), 0, nm + 1, v64 + 1, 1, "drv: 4");
    /* a top-level lookup labels missing values "NA"; inside labeller() they
     * keep their value */
    const char *c4[1] = { "4" }, *c6[1] = { "6" };
    check_labels(&as_labeller(cy_s("4", "four cylinders")), 2, nm, c4, 1, "four cylinders");
    check_labels(&as_labeller(cy_s("4", "four cylinders")), 2, nm, c6, 1, "NA");
    check_labels(&labeller(.vars = { { "cyl", &as_labeller(cy_s("4", "Four")) } }), 2, nm, c6, 1, "6");
    /* strwrap(): lines shorter than the width */
    const char *g[1] = { "g" }, *long1[1] = { "a fairly long facet label text" },
               *long2[1] = { "supercalifragilistic word here" };
    check_labels(&label_wrap_gen(10), 2, g, long1, 1, "a fairly\nlong\nfacet\nlabel\ntext");
    check_labels(&label_wrap_gen(12), 2, g, long1, 1, "a fairly\nlong facet\nlabel text");
    check_labels(&label_wrap_gen(10), 2, g, long2, 1, "supercalifragilistic\nword here");

    cyplot_clear_error();
    golden_plot("facet_label_both",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->facet_wrap("~ year + drv", .labeller = label_both())->render(600, 420));
    golden_plot("facet_label_one_line",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->facet_wrap("~ year + drv",
                                 .labeller = labeller(.vars = { { "drv", &as_labeller(cy_s("4", "4wd", "f", "front",
                                                                                         "r", "rear")) } },
                                                      .multi_line = 0))
                    ->render(600, 420));
    golden_plot("facet_label_grid",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->facet_grid("drv ~ cyl", .labeller = labeller(.rows = &label_both(),
                                                                    .vars = { { "cyl", &as_labeller(cy_s("4", "four",
                                                                                                         "8", "eight")) } }))
                    ->render(600, 420));
    DataFrame *d = df_new()
                       ->col_d("x", (double[]){ 1, 2, 3 }, 3)->col_d("y", (double[]){ 1, 2, 3 }, 3)
                       ->col_s("g", (const char *[]){ "a fairly long facet label text", "short",
                                                      "supercalifragilistic word here" }, 3)->$$;
    golden_plot("facet_label_wrap",
                cyplot(d, aes("x", "y"))->geom_point()->facet_wrap("~ g", .labeller = label_wrap_gen(10))
                    ->render(480, 300));
    golden_plot("facet_label_wrap_grid",
                cyplot(d, aes("x", "y"))->geom_point()->facet_grid("g ~ .", .labeller = label_wrap_gen(12))
                    ->render(400, 400));
    df_free(d);

    /* errors name the call and the argument */
    Image *bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()
                     ->facet_wrap("~ drv", .labeller = as_labeller(cy_s("4", "4wd", "f")))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "facet_wrap(.labeller)") != NULL);
    cyplot_clear_error();
    bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()
              ->facet_grid("drv ~ .", .labeller = labeller(.fn = "label_parsed"))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "label_parsed") != NULL);
    cyplot_clear_error();
}

/* labs(.tag): the placements of ggplot2's table_add_tag(); tools/ref/tag.R
 * draws the same plots with ggplot2. */
static void test_plot_tags(void)
{
    cyplot_clear_error();
    golden_plot("tag_default",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "A", .title = "Fuel economy")
                    ->render(400, 300));
    golden_plot("tag_bottomright",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "Fig. 1", .caption = "mtcars")
                    ->theme(.plot_tag_position = "bottomright")->render(400, 300));
    golden_plot("tag_top_styled",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))->geom_point()->labs(.tag = "b)")
                    ->theme(.plot_tag_position = "top", .plot_tag = element_text(.face = "bold", .size = rel(2), .colour = "firebrick"))
                    ->render(400, 300));
    golden_plot("tag_left",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "C")
                    ->theme(.plot_tag_position = "left")->render(400, 300));
    golden_plot("tag_plot_location",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "D", .title = "Title")
                    ->theme(.plot_tag_position = "topright", .plot_tag_location = "plot")->render(400, 300));
    golden_plot("tag_panel_location",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "E")->facet_wrap("~ am")
                    ->theme(.plot_tag_position = "bottomleft", .plot_tag_location = "panel")->render(400, 300));
    golden_plot("tag_xy",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "F")
                    ->theme(.plot_tag_position_xy = { 0.9, 0.9 })->render(400, 300));

    /* errors name the argument */
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "A")
                     ->theme(.plot_tag_position = "middle")->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "plot_tag_position") != NULL);
    cyplot_clear_error();
    bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.tag = "A")
              ->theme(.plot_tag_location = "margin", .plot_tag_position_xy = { 0.5, 0.5 })->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "plot_tag_position_xy") != NULL);
    cyplot_clear_error();
}

/* arrow(): heads on segments, paths, lines and steps, in the legend keys,
 * munched in coord_polar(); tools/ref/arrow.R draws the same with ggplot2. */
static void test_arrows(void)
{
    cyplot_clear_error();
    DataFrame *seg = df_new()
                         ->col_d("x", (double[]){ 1, 1, 1, 1, 1 }, 5)
                         ->col_d("y", (double[]){ 1, 2, 3, 4, 5 }, 5)
                         ->col_d("xend", (double[]){ 3, 3, 3, 3, 3 }, 5)
                         ->col_d("yend", (double[]){ 1.5, 2.5, 3.5, 4.5, 5.5 }, 5)->$$;
    golden_plot("arrow_segment",
                cyplot(seg, aes("x", "y", .xend = "xend", .yend = "yend"))
                    ->geom_segment(.data = df_new()->col_d("x", (double[]){ 1 }, 1)->col_d("y", (double[]){ 1 }, 1)
                                               ->col_d("xend", (double[]){ 3 }, 1)->col_d("yend", (double[]){ 1.5 }, 1),
                                   .arrow = arrow())
                    ->geom_segment(.data = df_new()->col_d("x", (double[]){ 1 }, 1)->col_d("y", (double[]){ 2 }, 1)
                                               ->col_d("xend", (double[]){ 3 }, 1)->col_d("yend", (double[]){ 2.5 }, 1),
                                   .arrow = arrow(.type = "closed"), .arrow_fill = "orange", .linewidth = 1)
                    ->geom_segment(.data = df_new()->col_d("x", (double[]){ 1 }, 1)->col_d("y", (double[]){ 3 }, 1)
                                               ->col_d("xend", (double[]){ 3 }, 1)->col_d("yend", (double[]){ 3.5 }, 1),
                                   .arrow = arrow(.ends = "both", .angle = 15, .length = 0.5, .units = "cm"),
                                   .colour = "steelblue")
                    ->geom_segment(.data = df_new()->col_d("x", (double[]){ 1 }, 1)->col_d("y", (double[]){ 4 }, 1)
                                               ->col_d("xend", (double[]){ 3 }, 1)->col_d("yend", (double[]){ 4.5 }, 1),
                                   .arrow = arrow(.ends = "first", .type = "closed"), .colour = "firebrick",
                                   .alpha = 0.5)
                    ->geom_segment(.data = df_new()->col_d("x", (double[]){ 1 }, 1)->col_d("y", (double[]){ 5 }, 1)
                                               ->col_d("xend", (double[]){ 3 }, 1)->col_d("yend", (double[]){ 5.5 }, 1),
                                   .arrow = arrow(), .linetype = "dashed", .linewidth = 1.5)
                    ->render(400, 300));
    double tx[40], ty[40], tc[40];
    const char *grp[40];
    for (int i = 0; i < 40; i++) {
        double t = i / 39.0;
        tx[i] = t * cos(6 * t), ty[i] = t * sin(6 * t), tc[i] = t;
        grp[i] = i < 20 ? "a" : "b";
    }
    DataFrame *spiral = df_new()->col_d("x", tx, 40)->col_d("y", ty, 40)->col_d("t", tc, 40)->col_s("g", grp, 40)->$$;
    golden_plot("arrow_path_legend",
                cyplot(spiral, aes("x", "y", .colour = "g"))
                    ->geom_path(.arrow = arrow(.length = 0.15, .type = "closed"))->render(400, 300));
    /* a colour gradient draws one segment per row: heads only at the ends */
    golden_plot("arrow_path_varying",
                cyplot(spiral, aes("x", "y", .colour = "t"))
                    ->geom_path(.arrow = arrow(.ends = "both"), .linewidth = 1)->render(400, 300));
    golden_plot("arrow_polar",
                cyplot(seg, aes("x", "y", .xend = "xend", .yend = "yend"))
                    ->geom_segment(.arrow = arrow(.length = 0.1))->coord_polar()->render(300, 300));
    golden_plot("arrow_annotate_step",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                    ->geom_step(.data = df_new()->col_d("wt", (double[]){ 2, 3, 4, 5 }, 4)
                                             ->col_d("mpg", (double[]){ 30, 25, 20, 15 }, 4),
                                .arrow = arrow(.ends = "both", .type = "closed"), .colour = "grey40")
                    ->annotate("segment", .x = 4, .y = 30, .xend = 3.5, .yend = 22, .colour = "red",
                               .arrow = arrow(.length = 0.2))
                    ->render(400, 300));

    /* errors name the call and the argument */
    Image *bad = cyplot(seg, aes("x", "y", .xend = "xend", .yend = "yend"))
                     ->geom_segment(.arrow = arrow(.ends = "middle"))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "geom_segment(.arrow)") != NULL);
    cyplot_clear_error();
    df_free(spiral);
    df_free(seg);
}

/* The secondary breaks of a plot: labels joined by " ", and their
 * positions in npc of the view range, against ggplot2 4.0.4's
 * panel_params (y.sec / x.sec break_positions()). */
static void check_sec(Plot *p, int axis, const char *labels, const double *npc, int n)
{
    cy_built b;
    char err[200], got[400] = "";
    if (cy_build(p->impl_, &b, err, sizeof err)) {
        CYT_FAIL_("build: %s", err);
        cyplot_free(p);
        return;
    }
    const cy_breaks *br = axis ? (b.yb2 ? &b.yb2[0] : NULL) : (b.xb2 ? &b.xb2[0] : NULL);
    const double *rg = axis ? b.yr[0] : b.xr[0];
    REQUIRE(br != NULL);
    for (int i = 0; i < br->n; i++) {
        if (i) strcat(got, " ");
        strcat(got, br->label[i]);
    }
    CHECK_STR_EQ(got, labels);
    CHECK_EQ_INT(br->n, n);
    for (int i = 0; i < br->n && i < n; i++) CHECK_NEAR((br->pos[i] - rg[0]) / (rg[1] - rg[0]), npc[i], 1e-9);
    cy_built_free(&b);
    cyplot_free(p);
}

/* sec_axis() / dup_axis(): breaks against ggplot2, then goldens drawn by
 * tools/ref/sec_axis.R with ggplot2 too. */
static void test_sec_axis(void)
{
    cyplot_clear_error();
    check_sec(cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                  ->scale_y_continuous(.sec_axis = sec_axis("~ . * 1.8 + 32"))->$$,
              1, "50 60 70 80 90", (double[]){ 0.030, 0.245, 0.460, 0.675, 0.890 }, 5);
    check_sec(cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                  ->scale_y_continuous(.sec_axis = sec_axis("~ 235.21 / .", .name = "L/100km"))->$$,
              1, "10 15 20 25", (double[]){ 0.553, 0.250, 0.098, 0.007 }, 4);
    check_sec(cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                  ->scale_x_continuous(.sec_axis = sec_axis("~ . * 453.6", .name = "grams", .breaks = cy_c(1000, 2000)))->$$,
              0, "1000 2000", (double[]){ 0.206, 0.719 }, 2);
    check_sec(cyplot(mtcars, aes("wt", "mpg"))->geom_point()->scale_y_log10(.sec_axis = sec_axis("~ . * 2"))->$$,
              1, "20 30 50", (double[]){ 0.015, 0.327, 0.720 }, 3);
    check_sec(cyplot(mtcars, aes("wt", "mpg"))->geom_point()->scale_y_continuous(.sec_axis = dup_axis())->$$,
              1, "10 15 20 25 30 35", (double[]){ 0.030, 0.223, 0.417, 0.610, 0.804, 0.997 }, 6);

    golden_plot("sec_axis_temperature",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                    ->scale_y_continuous(.sec_axis = sec_axis("~ . * 1.8 + 32", .name = "F"))->render(400, 300));
    golden_plot("sec_axis_dup",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.y = "Miles per gallon")
                    ->scale_x_continuous(.sec_axis = dup_axis(.name = "weight again"))
                    ->scale_y_continuous(.sec_axis = dup_axis())->render(400, 300));
    golden_plot("sec_axis_inverse",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                    ->scale_x_continuous(.sec_axis = sec_axis("~ . * 453.6", .name = "grams", .breaks = cy_c(1000, 2000)))
                    ->scale_y_continuous(.sec_axis = sec_axis("~ 235.21 / .", .name = "L/100km"))->render(400, 300));
    golden_plot("sec_axis_facet_wrap",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->facet_wrap("~ cyl")
                    ->scale_y_continuous(.sec_axis = dup_axis())->render(480, 300));
    golden_plot("sec_axis_facet_grid",
                cyplot(mtcars, aes("wt", "mpg"))->geom_point()->facet_grid("am ~ cyl")
                    ->scale_x_continuous(.sec_axis = sec_axis("~ . * 453.6", .name = "grams"))
                    ->scale_y_continuous(.sec_axis = dup_axis())->render(480, 360));

    /* errors name the call and the argument */
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()
                     ->scale_y_continuous(.sec_axis = sec_axis("~ . *"))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "scale_y_continuous(.sec_axis)") != NULL);
    cyplot_clear_error();
    bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()
              ->scale_y_continuous(.sec_axis = sec_axis("~ (. - 20)^2"))->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "monotonic") != NULL);
    cyplot_clear_error();
}

static void test_facet_free_scales(void)
{
    cyplot_clear_error();
    golden_plot("facet_free",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->facet_wrap("~ drv", .scales = "free")->render(560, 260));
    golden_plot("facet_free_y",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()
                    ->facet_wrap("~ cyl", .scales = "free_y")->render(480, 400));
    /* discrete x, free per column: each column keeps only its own classes */
    golden_plot("facet_grid_free_x",
                cyplot(mpg, aes("class"))->geom_bar()
                    ->facet_grid(". ~ drv", .scales = "free_x")
                    ->guides(.x = guide_axis(.angle = 90))->render(560, 360));
    /* slots: free wrap -> one per panel; grid free_x -> one per column */
    Plot *p = cyplot(mpg, aes("displ", "hwy"))->geom_point()->facet_wrap("~ drv", .scales = "free_x")->$$;
    cy_built b;
    char err[200];
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK_EQ_INT(b.npanels, 3);
    CHECK_EQ_INT(b.nxs, 3);
    CHECK_EQ_INT(b.nys, 1);
    CHECK(b.xr[0][1] < b.xr[2][1]); /* 4wd vs rwd displacement ranges differ */
    cy_built_free(&b);
    cyplot_free(p);
    p = cyplot(mpg, aes("class"))->geom_bar()->facet_grid("year ~ drv", .scales = "free_x")->$$;
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK_EQ_INT(b.npanels, 6);
    CHECK_EQ_INT(b.nxs, 3);           /* one per column */
    CHECK_EQ_INT(b.xs[2].nlevels, 3); /* rwd: 2seater, subcompact, suv */
    cy_built_free(&b);
    cyplot_free(p);
    p = cyplot(mpg, aes("displ", "hwy"))->facet_wrap("~ drv", .scales = "loose")->$$;
    CHECK(strstr(cyplot_last_error(), "unknown scales") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_position_dodge(void)
{
    cyplot_clear_error();
    /* geom_bar(position = "dodge"): groups side by side within 0.9 */
    golden_plot("position_dodge_bar",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar(.position = "dodge")->render(560, 360));
    /* preserve = "single": every bar has the width of one of three */
    golden_plot("position_dodge_single",
                cyplot(mpg, aes("class", .fill = "drv"))
                    ->geom_bar(.position = position_dodge(.preserve = "single"))
                    ->render(560, 360));
    /* dodge2: bars split the width, then 10% padding between them */
    golden_plot("position_dodge2_bar",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar(.position = "dodge2")->render(560, 360));
    /* points need a width */
    golden_plot("position_dodge_points",
                cyplot(mtcars, aes("factor(cyl)", "mpg", .colour = "factor(am)"))
                    ->geom_point(.position = position_dodge(0.5), .size = 2)
                    ->render(420, 320));
    /* labels dodged like their columns */
    DataFrame *df = df_new()
        ->col_s("item", (const char *[]){ "A", "A", "B", "B", "C", "C" }, 6)
        ->col_s("year", (const char *[]){ "2025", "2026", "2025", "2026", "2025", "2026" }, 6)
        ->col_d("sales", (double[]){ 12, 15, 9, 11, 14, 8 }, 6)->$$;
    golden_plot("position_dodge_labels",
                cyplot(df, aes("item", "sales", .fill = "year", .label = "sales"))
                    ->geom_col(.position = "dodge")
                    ->geom_text(.position = position_dodge(0.9), .vjust = -0.5)
                    ->render(420, 320));
    df_free(df);
    /* errors */
    Plot *p = cyplot(mpg, aes("class"))->geom_bar(.position = "dodge(padding=1)")->$$;
    CHECK(strstr(cyplot_last_error(), "geom_bar(): position_dodge() has no argument \"padding\"") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_geom_boxplot(void)
{
    cyplot_clear_error();
    /* ggplot(mpg, aes(class, hwy)) + geom_boxplot() */
    golden_plot("geom_boxplot_mpg",
                cyplot(mpg, aes("class", "hwy"))->geom_boxplot()->render(560, 360));
    /* fill by drv: dodge2 places the boxes side by side */
    golden_plot("geom_boxplot_dodge",
                cyplot(mpg, aes("class", "hwy", .fill = "drv"))->geom_boxplot()->render(560, 360));
    /* the same with preserve = "single": equal widths, centred */
    golden_plot("geom_boxplot_single_width",
                cyplot(mpg, aes("class", "hwy", .fill = "drv"))
                    ->geom_boxplot(.position = position_dodge2(.preserve = "single"))
                    ->render(560, 360));
    /* notches, widths by sqrt(n), outlier styling, a fill constant */
    golden_plot("geom_boxplot_notch",
                cyplot(mpg, aes("drv", "hwy"))
                    ->geom_boxplot(.notch = 1, .varwidth = 1, .fill = "grey90", .outlier_colour = "red",
                                   .outlier_shape = 1, .outlier_size = 2)
                    ->render(420, 320));
    /* no x: one box at 0 on a continuous axis */
    golden_plot("geom_boxplot_y_only",
                cyplot(mtcars, aes(.y = "mpg"))->geom_boxplot()->render(300, 300));
    /* precomputed statistics with stat = "identity" */
    DataFrame *df = df_new()
        ->col_s("g", (const char *[]){ "a", "b" }, 2)
        ->col_d("lo", (double[]){ 1, 2 }, 2)->col_d("q1", (double[]){ 2, 3 }, 2)
        ->col_d("med", (double[]){ 3, 5 }, 2)->col_d("q3", (double[]){ 4, 6 }, 2)
        ->col_d("hi", (double[]){ 6, 9 }, 2)->$$;
    golden_plot("geom_boxplot_identity",
                cyplot(df, aes("g", .ymin = "lo", .lower = "q1", .middle = "med", .upper = "q3", .ymax = "hi"))
                    ->geom_boxplot(.stat = "identity", .fill = "lightblue", .alpha = 0.5, .linewidth = 1)
                    ->render(300, 300));
    df_free(df);
    /* outliers = FALSE hides them and stops them from extending the axis */
    golden_plot("geom_boxplot_no_outliers",
                cyplot(mpg, aes("class", "hwy", .colour = "drv"))->geom_boxplot(.outliers = 0)->render(560, 360));
}

static void test_geom_density(void)
{
    cyplot_clear_error();
    /* ggplot(mpg, aes(hwy)) + geom_density() */
    golden_plot("geom_density_hwy", cyplot(mpg, aes("hwy"))->geom_density()->render(420, 300));
    /* one density per group, filled with alpha */
    golden_plot("geom_density_fill",
                cyplot(mpg, aes("hwy", .fill = "drv"))->geom_density(.alpha = 0.5)->render(480, 320));
    /* stacked densities */
    golden_plot("geom_density_stack",
                cyplot(mpg, aes("hwy", .fill = "drv"))
                    ->geom_density(.position = "stack", .colour = "white")
                    ->render(480, 320));
    /* kernel, adjust, bounds and trim, layered */
    golden_plot("geom_density_options",
                cyplot(mtcars, aes("mpg"))
                    ->geom_density(.kernel = "epanechnikov", .adjust = 0.5, .colour = "firebrick")
                    ->geom_density(.bounds = { 10.4, 33.9 }, .colour = "steelblue", .linewidth = 1)
                    ->geom_density(.trim = 1, .bw = 4, .linetype = "dashed")
                    ->render(420, 300));
    /* errors */
    CHECK(cyplot(mpg, aes("class"))->geom_density()->render(100, 100) == NULL);
    CHECK(strstr(cyplot_last_error(), "stat_density() requires a continuous x aesthetic") != NULL);
    cyplot_clear_error();
}

static void test_geom_violin(void)
{
    cyplot_clear_error();
    /* ggplot(mpg, aes(drv, hwy)) + geom_violin() */
    golden_plot("geom_violin_mpg", cyplot(mpg, aes("drv", "hwy"))->geom_violin()->render(420, 320));
    /* fill by a second variable: dodged; quantile lines */
    golden_plot("geom_violin_quantiles",
                cyplot(mtcars, aes("factor(cyl)", "mpg", .fill = "factor(am)"))
                    ->geom_violin(.quantiles = cy_c(0.25, 0.5, 0.75), .quantile_linetype = "solid", .alpha = 0.7)
                    ->render(480, 320));
    /* scale = "count", untrimmed tails, a boxplot on top */
    golden_plot("geom_violin_count",
                cyplot(mpg, aes("class", "hwy"))
                    ->geom_violin(.scale = "count", .trim = 0, .fill = "grey85")
                    ->geom_boxplot(.width = 0.1, .outliers = 0)
                    ->render(560, 340));
}

static void test_geom_ribbon(void)
{
    cyplot_clear_error();
    double x[40], y[40], lo[40], hi[40];
    for (int i = 0; i < 40; i++) {
        x[i] = 1960 + i;
        y[i] = 580 + 1.5 * sin(i / 4.0) - 0.04 * i;
        lo[i] = y[i] - 0.8;
        hi[i] = y[i] + 0.8;
    }
    DataFrame *df = df_new()->col_d("year", x, 40)->col_d("level", y, 40)->col_d("lo", lo, 40)
                        ->col_d("hi", hi, 40)->$$;
    /* a band under a line (ggplot2's huron example) */
    golden_plot("geom_ribbon_band",
                cyplot(df, aes("year"))
                    ->geom_ribbon(aes(.ymin = "lo", .ymax = "hi"), .fill = "grey70")
                    ->geom_line(aes(.y = "level"))
                    ->render(480, 300));
    df_free(df);
    /* one layer per outline type (top to bottom: both, upper, lower,
     * full); an NA splits the top ribbon in two */
    const char *types[4] = { "both", "upper", "lower", "full" };
    const char *fills[4] = { "salmon", "plum", "turquoise", "yellowgreen" };
    DataFrame *parts[4];
    Plot *p = cyplot(NULL, aes("x", .ymin = "lo", .ymax = "hi"))->$$;
    for (int t = 0; t < 4; t++) {
        double gx[6], g0[6], g1[6];
        for (int k = 0; k < 6; k++) {
            gx[k] = k;
            g0[k] = 4 * (3 - t) + (k == 3 && t == 0 ? NAN : 0.3 * k);
            g1[k] = g0[k] + 2 + 0.2 * (k % 2);
        }
        parts[t] = df_new()->col_d("x", gx, 6)->col_d("lo", g0, 6)->col_d("hi", g1, 6)->$$;
        $(p)->geom_ribbon(.data = parts[t], .outline_type = types[t], .colour = "black",
                          .fill = fills[t], .linewidth = 0.8);
    }
    golden_plot("geom_ribbon_outlines", $(p)->render(360, 320));
    cyplot_free(p);
    for (int t = 0; t < 4; t++) df_free(parts[t]);
    /* errors */
    CHECK(cyplot(mtcars, aes("wt"))->geom_ribbon()->render(100, 100) == NULL);
    CHECK(strstr(cyplot_last_error(), "either ymin or ymax must be given") != NULL);
    cyplot_clear_error();
}

static void test_geom_smooth(void)
{
    cyplot_clear_error();
    /* ggplot(mpg, aes(displ, hwy)) + geom_point() + geom_smooth(method = "lm") */
    golden_plot("geom_smooth_lm",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->geom_smooth(.method = "lm")->render(480, 340));
    /* one fit per colour group; the legend key shows the band */
    golden_plot("geom_smooth_groups",
                cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                    ->geom_point()
                    ->geom_smooth(.method = "lm")
                    ->render(480, 340));
    /* polynomial formula, 99% band, fullrange; a second fit without band */
    golden_plot("geom_smooth_poly",
                cyplot(mpg, aes("displ", "hwy"))
                    ->geom_point(.colour = "grey50")
                    ->geom_smooth(.method = "lm", .formula = "y ~ poly(x, 2)", .level = 0.99,
                                  .fill = "orange", .colour = "darkorange")
                    ->geom_smooth(.method = "lm", .se = 0, .fullrange = 1, .linetype = "dashed",
                                  .colour = "black", .linewidth = 0.5)
                    ->render(480, 340));
    /* geom_smooth() with no method: loess below 1000 points, as ggplot2 */
    golden_plot("geom_smooth_loess",
                cyplot(mpg, aes("displ", "hwy"))->geom_point()->geom_smooth()->render(480, 340));
    /* loess per group, without bands; a wider span on mtcars */
    golden_plot("geom_smooth_loess_groups",
                cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                    ->geom_point()
                    ->geom_smooth(.se = 0)
                    ->render(480, 340));
    golden_plot("geom_smooth_loess_span",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_smooth(.method = "loess", .span = 1.2, .level = 0.9)
                    ->render(400, 300));
}

static void test_geom_ranges(void)
{
    cyplot_clear_error();
    /* the data of ggplot2's geom_linerange() examples */
    DataFrame *df = df_new()
        ->col_s("trt", (const char *[]){ "1", "1", "2", "2" }, 4)
        ->col_d("resp", (double[]){ 1, 5, 3, 4 }, 4)
        ->col_s("group", (const char *[]){ "1", "2", "1", "2" }, 4)
        ->col_d("upper", (double[]){ 1.1, 5.3, 3.3, 4.2 }, 4)
        ->col_d("lower", (double[]){ 0.8, 4.6, 2.4, 3.6 }, 4)->$$;
    golden_plot("geom_linerange",
                cyplot(df, aes("trt", "resp", .colour = "group", .ymin = "lower", .ymax = "upper"))
                    ->geom_linerange()->render(320, 260));
    golden_plot("geom_pointrange",
                cyplot(df, aes("trt", "resp", .colour = "group", .ymin = "lower", .ymax = "upper"))
                    ->geom_pointrange()->render(320, 260));
    golden_plot("geom_crossbar",
                cyplot(df, aes("trt", "resp", .colour = "group", .ymin = "lower", .ymax = "upper"))
                    ->geom_crossbar(.width = 0.2)->render(320, 260));
    golden_plot("geom_errorbar",
                cyplot(df, aes("trt", "resp", .colour = "group", .ymin = "lower", .ymax = "upper"))
                    ->geom_errorbar(.width = 0.2)->render(320, 260));
    /* dodged error bars with points (bars and points dodge alike) */
    golden_plot("geom_errorbar_dodge",
                cyplot(df, aes("trt", "resp", .fill = "group", .ymin = "lower", .ymax = "upper"))
                    ->geom_col(.position = "dodge")
                    ->geom_errorbar(.position = position_dodge(0.9), .width = 0.25)
                    ->render(320, 260));
    df_free(df);
}

static void test_geom_segment_rect(void)
{
    cyplot_clear_error();
    /* segments from point to point; xend / yend default to x / y */
    DataFrame *df = df_new()
        ->col_d("x1", (double[]){ 2.62, 3.57 }, 2)->col_d("x2", (double[]){ 3.0, 4.2 }, 2)
        ->col_d("y1", (double[]){ 21.0, 15.0 }, 2)->col_d("y2", (double[]){ 15.0, 21.0 }, 2)
        ->col_s("cat", (const char *[]){ "curve", "segment" }, 2)->$$;
    golden_plot("geom_segment",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_segment(aes(.x = "x1", .y = "y1", .xend = "x2", .yend = "y2", .colour = "cat"), df,
                                   .linewidth = 1)
                    ->geom_segment(aes(.x = "x1", .y = "y2", .xend = "x2"), df, .linetype = "dashed")
                    ->render(420, 300));
    df_free(df);
    /* rectangles: shaded periods behind a line */
    DataFrame *periods = df_new()
        ->col_d("start", (double[]){ 1965, 1980 }, 2)->col_d("end", (double[]){ 1970, 1990 }, 2)
        ->col_d("lo", (double[]){ -1, -1 }, 2)->col_d("hi", (double[]){ 1, 1 }, 2)
        ->col_s("party", (const char *[]){ "A", "B" }, 2)->$$;
    double yr[30], val[30];
    for (int i = 0; i < 30; i++) yr[i] = 1962 + i, val[i] = sin(i / 3.0) * 0.8;
    DataFrame *series = df_new()->col_d("year", yr, 30)->col_d("value", val, 30)->$$;
    golden_plot("geom_rect",
                cyplot(series, aes("year", "value"))
                    ->geom_rect(aes(.xmin = "start", .xmax = "end", .ymin = "lo", .ymax = "hi", .fill = "party"),
                                periods, .inherit_aes = 0, .alpha = 0.3)
                    ->geom_line()
                    ->render(420, 280));
    df_free(periods);
    df_free(series);
}

static void test_geom_step_freqpoly(void)
{
    cyplot_clear_error();
    /* the three step directions over the same points */
    double sx[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, sy[8] = { 2, 5, 3, 6, 4, 7, 5, 8 };
    DataFrame *df = df_new()->col_d("x", sx, 8)->col_d("y", sy, 8)->$$;
    golden_plot("geom_step",
                cyplot(df, aes("x", "y"))
                    ->geom_point()
                    ->geom_step(.colour = "firebrick")
                    ->geom_step(.direction = "vh", .colour = "steelblue", .linetype = "dashed")
                    ->geom_step(.direction = "mid", .colour = "darkgreen", .linewidth = 1)
                    ->render(420, 300));
    df_free(df);
    /* ggplot(mpg, aes(hwy, colour = drv)) + geom_freqpoly(binwidth = 2) */
    golden_plot("geom_freqpoly",
                cyplot(mpg, aes("hwy", .colour = "drv"))->geom_freqpoly(.binwidth = 2)->render(480, 320));
}

static void test_position_fill_jitter_nudge(void)
{
    cyplot_clear_error();
    /* geom_bar(position = "fill"): proportions */
    golden_plot("position_fill",
                cyplot(mpg, aes("class", .fill = "drv"))->geom_bar(.position = "fill")->render(520, 340));
    /* labels in the middle of stacked segments */
    DataFrame *df = df_new()
        ->col_s("item", (const char *[]){ "A", "A", "B", "B" }, 4)
        ->col_s("part", (const char *[]){ "x", "y", "x", "y" }, 4)
        ->col_d("n", (double[]){ 3, 5, 6, 2 }, 4)->$$;
    golden_plot("position_stack_vjust",
                cyplot(df, aes("item", "n", .fill = "part", .label = "n"))
                    ->geom_col()
                    ->geom_text(.position = position_stack(.vjust = 0.5), .size = 5)
                    ->render(320, 280));
    df_free(df);
    /* geom_jitter(width = 0.25, height = 0), seeded like R */
    golden_plot("geom_jitter",
                cyplot(mpg, aes("factor(cyl)", "hwy"))->geom_jitter(.width = 0.25, .height = 0)->render(420, 300));
    /* position_nudge on labels */
    golden_plot("position_nudge",
                cyplot(mtcars, aes("wt", "mpg", .label = "cyl"))
                    ->geom_point()
                    ->geom_text(.position = position_nudge(.y = 1), .colour = "blue")
                    ->render(400, 300));
    /* errors */
    CHECK(cyplot(mpg, aes("cty", "hwy"))->geom_jitter(.width = 1, .position = "identity")->render(10, 10) == NULL);
    CHECK(strstr(cyplot_last_error(), "specify either .position or .width/.height") != NULL);
    cyplot_clear_error();
}

static void test_geom_tile_raster_rug(void)
{
    cyplot_clear_error();
    double gx[120], gy[120], gz[120];
    for (int i = 0; i < 120; i++) {
        gx[i] = i % 12;
        gy[i] = i / 12;
        gz[i] = sin(gx[i] / 2.5) * cos(gy[i] / 3.0);
    }
    DataFrame *df = df_new()->col_d("x", gx, 120)->col_d("y", gy, 120)->col_d("z", gz, 120)->$$;
    golden_plot("geom_tile_heatmap",
                cyplot(df, aes("x", "y", .fill = "z"))->geom_tile(.colour = "white")->render(420, 300));
    golden_plot("geom_raster",
                cyplot(df, aes("x", "y", .fill = "z"))->geom_raster()->render(420, 300));
    df_free(df);
    golden_plot("geom_rug",
                cyplot(mtcars, aes("wt", "mpg"))
                    ->geom_point()
                    ->geom_rug(.sides = "trbl", .alpha = 0.6)
                    ->render(400, 300));
}

TEST_MAIN(TEST_CASE(test_geom_point),
          TEST_CASE(test_geom_tile_raster_rug),
          TEST_CASE(test_position_fill_jitter_nudge),
          TEST_CASE(test_geom_step_freqpoly),
          TEST_CASE(test_geom_segment_rect),
          TEST_CASE(test_geom_ranges),
          TEST_CASE(test_geom_smooth),
          TEST_CASE(test_geom_ribbon),
          TEST_CASE(test_geom_violin),
          TEST_CASE(test_geom_density),
          TEST_CASE(test_geom_boxplot),
          TEST_CASE(test_position_dodge),
          TEST_CASE(test_facet_free_scales),
          TEST_CASE(test_facet_strips),
          TEST_CASE(test_facet_grid),
          TEST_CASE(test_facet_wrap),
          TEST_CASE(test_themes_light_dark_void),
          TEST_CASE(test_themes_bw_minimal_classic),
          TEST_CASE(test_theme_overrides),
          TEST_CASE(test_theme_grey_sizes),
          TEST_CASE(test_legend_positions),
          TEST_CASE(test_legend_merge_golden),
          TEST_CASE(test_colourbar),
          TEST_CASE(test_guide_axis),
          TEST_CASE(test_coord_cartesian),
          TEST_CASE(test_labels),
          TEST_CASE(test_geom_reference_lines),
          TEST_CASE(test_geom_text),
          TEST_CASE(test_geom_label),
          TEST_CASE(test_geom_contour),
          TEST_CASE(test_geom_density_2d),
          TEST_CASE(test_geom_bin_2d_hex),
          TEST_CASE(test_geom_polygon),
          TEST_CASE(test_facet_labellers),
          TEST_CASE(test_plot_tags),
          TEST_CASE(test_arrows),
          TEST_CASE(test_sec_axis),
          TEST_CASE(test_orientation),
          TEST_CASE(test_after_stat_scale),
          TEST_CASE(test_scale_transforms),
          TEST_CASE(test_scale_arguments),
          TEST_CASE(test_scale_manual_identity),
          TEST_CASE(test_scale_gradients),
          TEST_CASE(test_scale_brewer),
          TEST_CASE(test_scale_viridis),
          TEST_CASE(test_label_fn),
          TEST_CASE(test_date_scales),
          TEST_CASE(test_coord_flip),
          TEST_CASE(test_coord_fixed),
          TEST_CASE(test_coord_trans),
          TEST_CASE(test_coord_polar),
          TEST_CASE(test_coord_radial),
          TEST_CASE(test_aes_expressions),
          TEST_CASE(test_annotate),
          TEST_CASE(test_legend_guides),
          TEST_CASE(test_title_alignment),
          TEST_CASE(test_ggplot2_4_styles),
          TEST_CASE(test_theme_ink_paper),
          TEST_CASE(test_geom_area),
          TEST_CASE(test_geom_histogram),
          TEST_CASE(test_geom_col_bar),
          TEST_CASE(test_geom_line_path))
