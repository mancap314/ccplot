/*
 * cyplot gallery: renders every example below to <outdir>/<name>.png and,
 * given this source file, writes <outdir>/README.md with each image next to
 * the exact code that produced it (copied from the function bodies below,
 * so the page can never drift from the code).
 * SPDX-License-Identifier: MIT
 *
 *   ./gallery <outdir> [path/to/gallery.c]
 *
 * Each example is a function whose body ends in `return img;`; that line is
 * left out of the page.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cyplot.h"

static Image *scatter(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->render(640, 440);
    return img;
}

static Image *bubbles(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg", .size = "hp", .colour = "factor(cyl)"))
                     ->geom_point(.alpha = 0.7)
                     ->labs(.x = "Weight (1000 lbs)", .y = "Miles per gallon",
                            .colour = "Cylinders", .size = "Horsepower")
                     ->render(640, 440);
    return img;
}

static Image *colourbar(void)
{
    Image *img = cyplot(iris, aes("Sepal.Length", "Petal.Length", .colour = "Petal.Width"))
                     ->geom_point(.size = 2.5)
                     ->theme_classic()
                     ->render(640, 440);
    return img;
}

static Image *lines(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                     ->geom_line(.linewidth = 0.8)
                     ->geom_point(.size = 2)
                     ->labs(.title = "Weight vs. mileage", .subtitle = "by number of cylinders",
                            .colour = "cyl")
                     ->render(640, 440);
    return img;
}

static Image *text_labels(void)
{
    Image *img = cyplot(mtcars, aes("hp", "qsec", .label = "cyl", .colour = "factor(gear)"))
                     ->geom_text(.size = 4.5, .fontface = "bold")
                     ->labs(.colour = "gears")
                     ->render(640, 440);
    return img;
}

static Image *stacked_bars(void)
{
    Image *img = cyplot(mpg, aes("class", .fill = "drv"))
                     ->geom_bar()
                     ->theme_minimal()
                     ->theme(.legend_position = "bottom")
                     ->render(640, 440);
    return img;
}

static Image *columns(void)
{
    DataFrame *df = df_new()
        ->col_s("quarter", (const char *[]){ "Q1", "Q2", "Q3", "Q4", "Q5", "Q6" }, 6)
        ->col_d("balance", (double[]){ 12, -4.5, 7, 15.2, -9, 3 }, 6)
        ->col_s("result", (const char *[]){ "gain", "loss", "gain", "gain", "loss", "gain" }, 6)
        ->$$;
    Image *img = cyplot(df, aes("quarter", "balance", .fill = "result"))
                     ->geom_col(.width = 0.7)
                     ->geom_hline(.yintercept = 0)
                     ->theme_light()
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *histogram(void)
{
    Image *img = cyplot(iris, aes("Sepal.Length", .fill = "Species"))
                     ->geom_histogram(.binwidth = 0.2, .colour = "white", .linewidth = 0.3)
                     ->render(640, 440);
    return img;
}

static Image *areas(void)
{
    double t[16], v[16];
    const char *series[16];
    for (int i = 0; i < 16; i++) {
        t[i] = i % 8;
        v[i] = i < 8 ? 2 + 1.5 * sin(t[i] / 2) : 1 + t[i] / 4;
        series[i] = i < 8 ? "north" : "south";
    }
    DataFrame *df = df_new()->col_d("t", t, 16)->col_d("v", v, 16)->col_s("series", series, 16)->$$;
    Image *img = cyplot(df, aes("t", "v", .fill = "series"))
                     ->geom_area(.colour = "black", .linewidth = 0.3, .alpha = 0.8)
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *reference_lines(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg"))
                     ->geom_point()
                     ->geom_hline(.yintercept = 20, .colour = "firebrick", .linetype = "dashed")
                     ->geom_vline(.xintercept = 3.5, .colour = "steelblue")
                     ->geom_abline(.intercept = 37.285, .slope = -5.344, .colour = "darkgreen")
                     ->render(640, 440);
    return img;
}

static Image *wrap(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy"))
                     ->geom_point(.colour = "grey30")
                     ->facet_wrap("~ class", .nrow = 2)
                     ->theme_bw()
                     ->render(640, 440);
    return img;
}

static Image *grid(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->facet_grid("drv ~ cyl")
                     ->render(640, 440);
    return img;
}

static Image *free_scales(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy"))
                     ->geom_point()
                     ->facet_wrap("~ drv", .scales = "free")
                     ->render(640, 440);
    return img;
}

static Image *rotated_labels(void)
{
    Image *img = cyplot(mpg, aes("manufacturer"))
                     ->geom_bar(.fill = "steelblue")
                     ->guides(.x = guide_axis(.angle = 45))
                     ->render(640, 440);
    return img;
}

static Image *zoom(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg"))
                     ->geom_point(.size = 3)
                     ->geom_line(.colour = "grey50")
                     ->coord_cartesian(.xlim = { 2, 4 }, .ylim = { 15, 25 })
                     ->render(640, 440);
    return img;
}

static Image *dark(void)
{
    Image *img = cyplot(mpg, aes("cty", "hwy", .colour = "displ"))
                     ->geom_point(.size = 2)
                     ->theme_dark()
                     ->render(640, 440);
    return img;
}

static Image *custom_theme(void)
{
    Image *img = cyplot(mpg, aes("class", "hwy", .colour = "drv"))
                     ->geom_point()
                     ->labs(.title = "Highway mileage by class")
                     ->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1, .vjust = 1),
                             .panel_grid_minor = element_blank(),
                             .panel_grid_major_x = element_blank(),
                             .plot_title = element_text(.size = rel(1.4), .face = "bold", .colour = "navy"),
                             .panel_background = element_rect(.fill = "white", .colour = "grey50"),
                             .panel_grid_major_y = element_line(.colour = "grey85", .linetype = "dashed"),
                             .legend_position = "bottom", .plot_title_position = "plot")
                     ->render(640, 440);
    return img;
}

static Image *violin_box(void)
{
    Image *img = cyplot(mpg, aes("class", "hwy"))
                     ->geom_violin(.fill = "grey90", .scale = "width")
                     ->geom_boxplot(.width = 0.15, .outliers = 0)
                     ->render(640, 440);
    return img;
}

static Image *densities(void)
{
    Image *img = cyplot(mpg, aes("hwy", .fill = "drv"))
                     ->geom_density(.alpha = 0.5)
                     ->labs(.x = "Highway mileage", .fill = "Drive")
                     ->render(640, 440);
    return img;
}

static Image *smooth(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy"))
                     ->geom_point(.alpha = 0.5)
                     ->geom_smooth()
                     ->render(640, 440);
    return img;
}

static Image *error_bars(void)
{
    DataFrame *df = df_new()
                        ->col_s("treatment", (const char *[]){ "control", "low", "medium", "high" }, 4)
                        ->col_d("mean", (double[]){ 4.1, 5.3, 6.8, 7.2 }, 4)
                        ->col_d("se", (double[]){ 0.4, 0.5, 0.6, 0.9 }, 4)
                        ->$$;
    Image *img = cyplot(df, aes("factor(treatment, levels = c('control', 'low', 'medium', 'high'))", "mean"))
                     ->geom_col(.fill = "steelblue", .width = 0.6)
                     ->geom_errorbar(aes(.ymin = "mean - se", .ymax = "mean + se"), .width = 0.2)
                     ->labs(.x = "Treatment", .y = "Response (mean and SE)")
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *heatmap(void)
{
    double x[900], y[900], z[900];
    for (int i = 0; i < 30; i++)
        for (int j = 0; j < 30; j++) {
            x[i * 30 + j] = i, y[i * 30 + j] = j;
            z[i * 30 + j] = sin(i / 4.0) * cos(j / 5.0) + i / 40.0;
        }
    DataFrame *df = df_new()->col_d("x", x, 900)->col_d("y", y, 900)->col_d("z", z, 900)->$$;
    Image *img = cyplot(df, aes("x", "y", .fill = "z"))
                     ->geom_raster()
                     ->scale_fill_viridis_c(.option = "magma")
                     ->coord_fixed()
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *hexbins(void)
{
    Image *img = cyplot(economics, aes("unemploy", "psavert"))
                     ->geom_hex(.bins = 20)
                     ->scale_fill_viridis_c()
                     ->render(640, 440);
    return img;
}

static Image *density_2d(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy"))
                     ->geom_point(.alpha = 0.3)
                     ->geom_density_2d()
                     ->render(640, 440);
    return img;
}

static Image *dodged_bars(void)
{
    Image *img = cyplot(mpg, aes("class", .fill = "drv"))
                     ->geom_bar(.position = "dodge")
                     ->scale_fill_brewer(.palette = "Set2")
                     ->render(640, 440);
    return img;
}

static Image *proportions(void)
{
    Image *img = cyplot(mpg, aes("class", .fill = "drv"))
                     ->geom_bar(.position = "fill")
                     ->scale_y_continuous(.label_fn = label_percent(), .name = "Share")
                     ->scale_fill_viridis_d()
                     ->render(640, 440);
    return img;
}

static Image *jitter(void)
{
    Image *img = cyplot(mpg, aes("drv", "hwy", .colour = "drv"))
                     ->geom_boxplot(.outliers = 0)
                     ->geom_jitter(.width = 0.2, .height = 0, .alpha = 0.5)
                     ->theme(.legend_position = "none")
                     ->render(640, 440);
    return img;
}

static Image *dates(void)
{
    Image *img = cyplot(economics, aes("date", "psavert"))
                     ->geom_area(.fill = "lightblue", .colour = "steelblue")
                     ->scale_x_date(.date_breaks = "10 years", .date_labels = "%Y")
                     ->labs(.x = "", .y = "Personal savings rate (%)")
                     ->render(640, 440);
    return img;
}

static Image *log_scale(void)
{
    Image *img = cyplot(economics, aes("date", "unemploy"))
                     ->geom_line(.colour = "firebrick")
                     ->scale_y_log10(.label_fn = label_comma())
                     ->labs(.y = "Unemployed (thousands, log scale)")
                     ->render(640, 440);
    return img;
}

static Image *diverging(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg", .colour = "mpg - 20"))
                     ->geom_point(.size = 3)
                     ->scale_colour_gradient2(.low = "firebrick", .mid = "grey85", .high = "steelblue")
                     ->labs(.colour = "mpg - 20")
                     ->render(640, 440);
    return img;
}

static Image *manual_colours(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "drv", .shape = "drv"))
                     ->geom_point(.size = 2.5)
                     ->scale_colour_manual(.values = cy_s("darkorange", "purple", "cyan4"),
                                           .labels = cy_s("4wd", "front", "rear"))
                     ->scale_shape_manual(.values = cy_s("16", "17", "15"),
                                          .labels = cy_s("4wd", "front", "rear"))
                     ->render(640, 440);
    return img;
}

static Image *flipped(void)
{
    Image *img = cyplot(mpg, aes("class", "hwy"))
                     ->geom_boxplot(.fill = "wheat")
                     ->coord_flip()
                     ->render(640, 440);
    return img;
}

static Image *pie(void)
{
    DataFrame *df = df_new()
                        ->col_s("x", (const char *[]){ "1", "1", "1", "1" }, 4)
                        ->col_s("browser", (const char *[]){ "Alpha", "Beta", "Gamma", "Delta" }, 4)
                        ->col_d("share", (double[]){ 45, 25, 20, 10 }, 4)
                        ->$$;
    Image *img = cyplot(df, aes("x", "share", .fill = "browser"))
                     ->geom_col(.width = 1, .colour = "white")
                     ->coord_polar(.theta = "y")
                     ->theme_void()
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *radial(void)
{
    Image *img = cyplot(mpg, aes("class", .fill = "drv"))
                     ->geom_bar()
                     ->coord_radial(.inner_radius = 0.3)
                     ->render(640, 440);
    return img;
}

static Image *transformed(void)
{
    Image *img = cyplot(economics, aes("pce", "unemploy"))
                     ->geom_point(.alpha = 0.4)
                     ->geom_smooth(.method = "lm")
                     ->coord_transform(.x = "log10", .y = "log10")
                     ->render(640, 440);
    return img;
}

static Image *expressions(void)
{
    Image *img = cyplot(mpg, aes("cut_width(displ, 1)", "hwy/cty"))
                     ->geom_boxplot(.fill = "lightgreen")
                     ->labs(.x = "Engine size (L, binned)", .y = "Highway / city mileage")
                     ->render(640, 440);
    return img;
}

static Image *after_stat(void)
{
    Image *img = cyplot(mpg, aes("hwy"))
                     ->geom_histogram(aes(.y = "after_stat(density)"), .binwidth = 2, .fill = "grey70")
                     ->geom_density(.colour = "firebrick", .linewidth = 1)
                     ->render(640, 440);
    return img;
}

static Image *annotations(void)
{
    Image *img = cyplot(economics, aes("date", "unemploy"))
                     ->annotate("rect", .xmin = 14245, .xmax = 14792, .ymin = -INFINITY, .ymax = INFINITY,
                                .fill = "red", .alpha = 0.15)
                     ->geom_line()
                     ->annotate("text", .x = 14518, .y = 4000, .label = "Great\nRecession", .colour = "red")
                     ->annotate("segment", .x = 4000, .xend = 4600, .y = 11000, .yend = 9000)
                     ->annotate("label", .x = 4000, .y = 11500, .label = "1982 peak")
                     ->render(640, 440);
    return img;
}

static Image *legend_layout(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->guides(.colour = guide_legend(.nrow = 2, .title = "Vehicle class"))
                     ->theme(.legend_position = "bottom")
                     ->render(640, 440);
    return img;
}

static Image *dark_ink(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
                     ->geom_point()
                     ->geom_smooth(.method = "lm")
                     ->labs(.title = "Light on dark", .subtitle = "theme_grey(ink = \"white\", paper = \"grey15\")")
                     ->theme_grey(.ink = "white", .paper = "grey15")
                     ->render(640, 440);
    return img;
}

static Image *minimal_titles(void)
{
    Image *img = cyplot(mpg, aes("hwy", .fill = "class"))
                     ->geom_histogram(.binwidth = 2)
                     ->labs(.title = "Highway mileage", .subtitle = "Centred over the whole plot",
                            .caption = "Data: EPA (mpg)")
                     ->theme_minimal()
                     ->theme(.plot_title = element_text(.hjust = 0.5, .face = "bold"),
                             .plot_subtitle = element_text(.hjust = 0.5),
                             .plot_title_position = "plot")
                     ->render(640, 440);
    return img;
}

/* A sombrero z = sin(2r) / r on a 41 x 41 grid, one row per grid point. */
static DataFrame *sombrero(void)
{
    enum { N = 41 };
    static double x[N * N], y[N * N], z[N * N];
    for (int j = 0, k = 0; j < N; j++)
        for (int i = 0; i < N; i++, k++) {
            x[k] = -3 + 6.0 * i / (N - 1);
            y[k] = -3 + 6.0 * j / (N - 1);
            double r = sqrt(x[k] * x[k] + y[k] * y[k]);
            z[k] = r > 0 ? sin(2 * r) / r : 2;
        }
    return df_new()->col_d("x", x, N * N)->col_d("y", y, N * N)->col_d("z", z, N * N);
}

static Image *scatter3d(void)
{
    Image *img = cyplot(mtcars, aes("wt", "mpg", .z = "qsec", .colour = "factor(cyl)", .size = "hp"))
                     ->geom_point(.alpha = 0.8)
                     ->coord_3d(.theta = 35, .phi = 20)
                     ->labs(.colour = "cylinders")
                     ->render(640, 480);
    return img;
}

static Image *surface3d(void)
{
    Image *img = cyplot(sombrero(), aes("x", "y", .z = "z", .fill = "z"))
                     ->geom_surface(.colour = "NA")
                     ->scale_fill_viridis_c()
                     ->coord_3d(.theta = 30, .phi = 30, .shade = 0.5)
                     ->render(640, 480);
    return img;
}

static Image *wireframe3d(void)
{
    Image *img = cyplot(sombrero(), aes("x", "y", .z = "z"))
                     ->geom_surface(.fill = "NA", .colour = "steelblue", .linewidth = 0.3)
                     ->coord_3d(.theta = -40, .phi = 25)
                     ->theme_minimal()
                     ->render(640, 480);
    return img;
}

static Image *facets3d(void)
{
    Image *img = cyplot(mpg, aes("displ", "cty", .z = "hwy", .colour = "class"))
                     ->geom_point()
                     ->facet_wrap("~ drv")
                     ->coord_3d(.theta = 30, .phi = 20)
                     ->theme(.legend_position = "bottom")
                     ->render(900, 440);
    return img;
}

typedef struct {
    const char *name, *title, *ggplot2;
    Image *(*fn)(void);
    const char *section; /* starts a new section of the page, or NULL */
} Entry;

#define E(fn, title, gg) { #fn, title, gg, fn, NULL }
#define S(sec, fn, title, gg) { #fn, title, gg, fn, sec }
static const Entry entries[] = {
    S("Basics", scatter, "Scatter plot, discrete colour",
      "ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point()"),
    E(bubbles, "Size and colour legends",
      "ggplot(mtcars, aes(wt, mpg, size = hp, colour = factor(cyl))) + geom_point(alpha = 0.7) + labs(...)"),
    E(colourbar, "Continuous colour: a colour bar",
      "ggplot(iris, aes(Sepal.Length, Petal.Length, colour = Petal.Width)) + geom_point(size = 2.5) + theme_classic()"),
    E(lines, "Lines and points, title and subtitle",
      "ggplot(mtcars, aes(wt, mpg, colour = factor(cyl))) + geom_line(linewidth = 0.8) + geom_point(size = 2) + labs(...)"),
    E(text_labels, "Text as points",
      "ggplot(mtcars, aes(hp, qsec, label = cyl, colour = factor(gear))) + geom_text(size = 4.5, fontface = \"bold\")"),
    E(stacked_bars, "Stacked bar chart",
      "ggplot(mpg, aes(class, fill = drv)) + geom_bar() + theme_minimal() + theme(legend.position = \"bottom\")"),
    E(columns, "Columns from your own data",
      "ggplot(df, aes(quarter, balance, fill = result)) + geom_col(width = 0.7) + geom_hline(yintercept = 0) + theme_light()"),
    E(histogram, "Stacked histogram",
      "ggplot(iris, aes(Sepal.Length, fill = Species)) + geom_histogram(binwidth = 0.2, colour = \"white\", linewidth = 0.3)"),
    E(areas, "Stacked areas",
      "ggplot(df, aes(t, v, fill = series)) + geom_area(colour = \"black\", linewidth = 0.3, alpha = 0.8)"),
    E(reference_lines, "Reference lines",
      "ggplot(mtcars, aes(wt, mpg)) + geom_point() + geom_hline(...) + geom_vline(...) + geom_abline(...)"),
    S("Facets and axes", wrap, "facet_wrap",
      "ggplot(mpg, aes(displ, hwy)) + geom_point(colour = \"grey30\") + facet_wrap(~ class, nrow = 2) + theme_bw()"),
    E(grid, "facet_grid",
      "ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point() + facet_grid(drv ~ cyl)"),
    E(free_scales, "Facets with free scales",
      "ggplot(mpg, aes(displ, hwy)) + geom_point() + facet_wrap(~ drv, scales = \"free\")"),
    E(rotated_labels, "Rotated axis labels",
      "ggplot(mpg, aes(manufacturer)) + geom_bar(fill = \"steelblue\") + guides(x = guide_axis(angle = 45))"),
    E(zoom, "Zooming with coord_cartesian",
      "ggplot(mtcars, aes(wt, mpg)) + geom_point(size = 3) + geom_line(colour = \"grey50\") + coord_cartesian(xlim = c(2, 4), ylim = c(15, 25))"),
    S("Themes", dark, "theme_dark",
      "ggplot(mpg, aes(cty, hwy, colour = displ)) + geom_point(size = 2) + theme_dark()"),
    E(custom_theme, "Customising the theme",
      "ggplot(mpg, aes(class, hwy, colour = drv)) + geom_point() + labs(...) + theme(axis.text.x = element_text(...), ...)"),
    E(dark_ink, "Theme colours from ink and paper",
      "ggplot(mpg, aes(displ, hwy, colour = drv)) + geom_point() + geom_smooth(method = \"lm\") + labs(...) + theme_grey(ink = \"white\", paper = \"grey15\")"),
    E(minimal_titles, "theme_minimal with centred titles",
      "ggplot(mpg, aes(hwy, fill = class)) + geom_histogram(binwidth = 2) + labs(...) + theme_minimal() + theme(plot.title = element_text(hjust = 0.5, face = \"bold\"), ..., plot.title.position = \"plot\")"),
    S("Distributions and statistics", violin_box, "Violins with boxplots",
      "ggplot(mpg, aes(class, hwy)) + geom_violin(fill = \"grey90\", scale = \"width\") + geom_boxplot(width = 0.15, outliers = FALSE)"),
    E(densities, "Density curves",
      "ggplot(mpg, aes(hwy, fill = drv)) + geom_density(alpha = 0.5) + labs(...)"),
    E(smooth, "Loess smoother with confidence band",
      "ggplot(mpg, aes(displ, hwy)) + geom_point(alpha = 0.5) + geom_smooth()"),
    E(error_bars, "Means with error bars",
      "ggplot(df, aes(factor(treatment, levels = ...), mean)) + geom_col(fill = \"steelblue\", width = 0.6) + geom_errorbar(aes(ymin = mean - se, ymax = mean + se), width = 0.2)"),
    E(heatmap, "Heatmap with geom_raster",
      "ggplot(df, aes(x, y, fill = z)) + geom_raster() + scale_fill_viridis_c(option = \"magma\") + coord_fixed()"),
    E(hexbins, "Hexagonal binning",
      "ggplot(economics, aes(unemploy, psavert)) + geom_hex(bins = 20) + scale_fill_viridis_c()"),
    E(density_2d, "2D density contours",
      "ggplot(mpg, aes(displ, hwy)) + geom_point(alpha = 0.3) + geom_density_2d()"),
    E(after_stat, "Histogram on the density scale (after_stat)",
      "ggplot(mpg, aes(hwy)) + geom_histogram(aes(y = after_stat(density)), binwidth = 2, fill = \"grey70\") + geom_density(colour = \"firebrick\", linewidth = 1)"),
    E(expressions, "Expressions in aes(): binning and ratios",
      "ggplot(mpg, aes(cut_width(displ, 1), hwy/cty)) + geom_boxplot(fill = \"lightgreen\") + labs(...)"),
    S("Positions", dodged_bars, "Dodged bars, a ColorBrewer palette",
      "ggplot(mpg, aes(class, fill = drv)) + geom_bar(position = \"dodge\") + scale_fill_brewer(palette = \"Set2\")"),
    E(proportions, "Proportions with position = \"fill\"",
      "ggplot(mpg, aes(class, fill = drv)) + geom_bar(position = \"fill\") + scale_y_continuous(labels = scales::label_percent(), name = \"Share\") + scale_fill_viridis_d()"),
    E(jitter, "Jittered points over boxplots",
      "ggplot(mpg, aes(drv, hwy, colour = drv)) + geom_boxplot(outliers = FALSE) + geom_jitter(width = 0.2, height = 0, alpha = 0.5) + theme(legend.position = \"none\")"),
    S("Scales", dates, "Date axis",
      "ggplot(economics, aes(date, psavert)) + geom_area(fill = \"lightblue\", colour = \"steelblue\") + scale_x_date(date_breaks = \"10 years\", date_labels = \"%Y\") + labs(...)"),
    E(log_scale, "Log scale with formatted labels",
      "ggplot(economics, aes(date, unemploy)) + geom_line(colour = \"firebrick\") + scale_y_log10(labels = scales::label_comma()) + labs(...)"),
    E(diverging, "Diverging colour scale",
      "ggplot(mtcars, aes(wt, mpg, colour = mpg - 20)) + geom_point(size = 3) + scale_colour_gradient2(low = \"firebrick\", mid = \"grey85\", high = \"steelblue\")"),
    E(manual_colours, "Manual colours and shapes in one legend",
      "ggplot(mpg, aes(displ, hwy, colour = drv, shape = drv)) + geom_point(size = 2.5) + scale_colour_manual(values = ..., labels = ...) + scale_shape_manual(values = c(16, 17, 15), labels = ...)"),
    S("Coordinates", flipped, "coord_flip",
      "ggplot(mpg, aes(class, hwy)) + geom_boxplot(fill = \"wheat\") + coord_flip()"),
    E(pie, "Pie chart (coord_polar)",
      "ggplot(df, aes(x, share, fill = browser)) + geom_col(width = 1, colour = \"white\") + coord_polar(theta = \"y\") + theme_void()"),
    E(radial, "coord_radial with an inner radius",
      "ggplot(mpg, aes(class, fill = drv)) + geom_bar() + coord_radial(inner.radius = 0.3)"),
    E(transformed, "coord_transform: log-log without transforming the data",
      "ggplot(economics, aes(pce, unemploy)) + geom_point(alpha = 0.4) + geom_smooth(method = \"lm\") + coord_transform(x = \"log10\", y = \"log10\")"),
    S("Annotations and guides", annotations, "annotate(): bands, text, segments, labels",
      "ggplot(economics, aes(date, unemploy)) + annotate(\"rect\", ...) + geom_line() + annotate(\"text\", ...) + annotate(\"segment\", ...) + annotate(\"label\", ...)"),
    E(legend_layout, "A legend in two rows at the bottom",
      "ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point() + guides(colour = guide_legend(nrow = 2, title = \"Vehicle class\")) + theme(legend.position = \"bottom\")"),
    S("3D plots (beyond ggplot2)", scatter3d, "A 3D scatter: coord_3d with colour and size legends",
      "no ggplot2 equivalent (coord_3d follows persp(theta = 35, phi = 20))"),
    E(surface3d, "A shaded surface filled by height",
      "persp(x, y, z, theta = 30, phi = 30, shade = 0.5, col = ...)"),
    E(wireframe3d, "A wireframe", "persp(x, y, z, theta = -40, phi = 25, border = \"steelblue\")"),
    E(facets3d, "One 3D view per facet", "no ggplot2 equivalent"),
};
#define NENTRIES ((int)(sizeof entries / sizeof entries[0]))

/* Reads a whole text file, dropping '\r'. */
static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *buf = malloc(cap);
    int c;
    while (buf && (c = fgetc(f)) != EOF) {
        if (c == '\r') continue;
        if (n + 1 >= cap) {
            char *nb = realloc(buf, cap *= 2);
            if (!nb) { free(buf); buf = NULL; break; }
            buf = nb;
        }
        buf[n++] = (char)c;
    }
    fclose(f);
    if (buf) buf[n] = '\0';
    return buf;
}

/* Writes the body of `static Image *name(void)` from `src`, dedented by four
 * spaces and without its final `return img;`. Returns 0 on success. */
static int write_body(FILE *out, const char *src, const char *name)
{
    char head[128];
    snprintf(head, sizeof head, "static Image *%s(void)\n{\n", name);
    const char *p = strstr(src, head);
    if (!p) return -1;
    p += strlen(head);
    const char *end = strstr(p, "\n    return img;\n}\n");
    if (!end) return -1;
    while (p <= end) {
        const char *nl = strchr(p, '\n');
        if (!nl || nl > end) nl = end;
        const char *line = p;
        if (strncmp(line, "    ", 4) == 0) line += 4;
        fprintf(out, "%.*s\n", (int)(nl - line), line);
        p = nl + 1;
    }
    return 0;
}

static int write_page(const char *dir, const char *src)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/README.md", dir);
    FILE *out = fopen(path, "wb");
    if (!out) return -1;
    fprintf(out,
            "# cyplot gallery\n\n"
            "Each image below was rendered by cyplot from the C code under it, with the\n"
            "equivalent ggplot2 call for comparison. The page is generated by\n"
            "[examples/gallery.c](../../examples/gallery.c) (`cmake --build <dir> --target gallery_docs`),\n"
            "which copies the code from its own source, so code and images always match.\n\n");
    for (int i = 0; i < NENTRIES; i++) {
        if (entries[i].section) fprintf(out, "%s**%s**\n\n", i ? "\n" : "", entries[i].section);
        fprintf(out, "- [%s](#%d-%s)\n", entries[i].title, i + 1, entries[i].name);
    }
    fprintf(out, "\n[Saving as SVG, PDF or at a physical size](#output)\n");
    int rc = 0;
    for (int i = 0; i < NENTRIES; i++) {
        const Entry *e = &entries[i];
        if (e->section) fprintf(out, "\n# %s\n", e->section);
        fprintf(out, "\n<a id=\"%d-%s\"></a>\n## %d. %s\n\n", i + 1, e->name, i + 1, e->title);
        fprintf(out, "![%s](%s.png)\n\n```c\n", e->title, e->name);
        if (write_body(out, src, e->name) != 0) {
            fprintf(stderr, "gallery: no body found for %s\n", e->name);
            rc = -1;
        }
        fprintf(out, "```\n\nggplot2:\n\n```r\n%s\n```\n", e->ggplot2);
    }
    fprintf(out,
            "\n<a id=\"output\"></a>\n# Saving as SVG, PDF or at a physical size\n\n"
            "Every plot above can also be written as vector graphics, with the same layout\n"
            "(text stays selectable text in the embedded Liberation Sans):\n\n"
            "```c\n"
            "Plot *p = cyplot(mpg, aes(\"displ\", \"hwy\", .colour = \"class\"))->geom_point()->$$;\n"
            "p->save_svg(\"scatter.svg\", 640, 440);                       /* pixels at 96 dpi */\n"
            "p->save_pdf(\"scatter.pdf\", 640, 440);\n"
            "p->ggsave(\"figure1.pdf\", 6, 4);                              /* 6 x 4 in */\n"
            "p->ggsave(\"figure1.png\", 15, 10, .units = \"cm\", .dpi = 600);\n"
            "cyplot_free(p);\n"
            "```\n\n"
            "ggplot2: `ggsave(\"figure1.pdf\", p, width = 6, height = 4)`.\n");
    if (fclose(out) != 0) rc = -1;
    if (rc == 0) printf("wrote %s\n", path);
    return rc;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <outdir> [gallery.c]\n", argv[0]);
        return 2;
    }
    const char *dir = argv[1];
    int failures = 0;
    for (int i = 0; i < NENTRIES; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.png", dir, entries[i].name);
        Image *img = entries[i].fn();
        if (!img || image_save_png(img, path) != 0) {
            fprintf(stderr, "%s: %s\n", path, cyplot_last_error());
            cyplot_clear_error();
            failures++;
        }
        image_free(img);
    }
    printf("rendered %d/%d plots into %s\n", NENTRIES - failures, NENTRIES, dir);
    if (argc > 2) {
        char *src = read_text(argv[2]);
        if (!src) {
            fprintf(stderr, "gallery: cannot read %s\n", argv[2]);
            return 1;
        }
        if (write_page(dir, src) != 0) failures++;
        free(src);
    }
    return failures ? 1 : 0;
}
