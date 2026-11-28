/*
 * ccplot gallery: renders every example below to <outdir>/<name>.png and,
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ccplot.h"

static Image *scatter(void)
{
    Image *img = ccplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->render(640, 440);
    return img;
}

static Image *bubbles(void)
{
    Image *img = ccplot(mtcars, aes("wt", "mpg", .size = "hp", .colour = "factor(cyl)"))
                     ->geom_point(.alpha = 0.7)
                     ->labs(.x = "Weight (1000 lbs)", .y = "Miles per gallon",
                            .colour = "Cylinders", .size = "Horsepower")
                     ->render(640, 440);
    return img;
}

static Image *colourbar(void)
{
    Image *img = ccplot(iris, aes("Sepal.Length", "Petal.Length", .colour = "Petal.Width"))
                     ->geom_point(.size = 2.5)
                     ->theme_classic()
                     ->render(640, 440);
    return img;
}

static Image *lines(void)
{
    Image *img = ccplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                     ->geom_line(.linewidth = 0.8)
                     ->geom_point(.size = 2)
                     ->labs(.title = "Weight vs. mileage", .subtitle = "by number of cylinders",
                            .colour = "cyl")
                     ->render(640, 440);
    return img;
}

static Image *text_labels(void)
{
    Image *img = ccplot(mtcars, aes("hp", "qsec", .label = "cyl", .colour = "factor(gear)"))
                     ->geom_text(.size = 4.5, .fontface = "bold")
                     ->labs(.colour = "gears")
                     ->render(640, 440);
    return img;
}

static Image *stacked_bars(void)
{
    Image *img = ccplot(mpg, aes("class", .fill = "drv"))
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
    Image *img = ccplot(df, aes("quarter", "balance", .fill = "result"))
                     ->geom_col(.width = 0.7)
                     ->geom_hline(.yintercept = 0)
                     ->theme_light()
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *histogram(void)
{
    Image *img = ccplot(iris, aes("Sepal.Length", .fill = "Species"))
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
    Image *img = ccplot(df, aes("t", "v", .fill = "series"))
                     ->geom_area(.colour = "black", .linewidth = 0.3, .alpha = 0.8)
                     ->render(640, 440);
    df_free(df);
    return img;
}

static Image *reference_lines(void)
{
    Image *img = ccplot(mtcars, aes("wt", "mpg"))
                     ->geom_point()
                     ->geom_hline(.yintercept = 20, .colour = "firebrick", .linetype = "dashed")
                     ->geom_vline(.xintercept = 3.5, .colour = "steelblue")
                     ->geom_abline(.intercept = 37.285, .slope = -5.344, .colour = "darkgreen")
                     ->render(640, 440);
    return img;
}

static Image *wrap(void)
{
    Image *img = ccplot(mpg, aes("displ", "hwy"))
                     ->geom_point(.colour = "grey30")
                     ->facet_wrap("~ class", .nrow = 2)
                     ->theme_bw()
                     ->render(640, 440);
    return img;
}

static Image *grid(void)
{
    Image *img = ccplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->facet_grid("drv ~ cyl")
                     ->render(640, 440);
    return img;
}

static Image *free_scales(void)
{
    Image *img = ccplot(mpg, aes("displ", "hwy"))
                     ->geom_point()
                     ->facet_wrap("~ drv", .scales = "free")
                     ->render(640, 440);
    return img;
}

static Image *rotated_labels(void)
{
    Image *img = ccplot(mpg, aes("manufacturer"))
                     ->geom_bar(.fill = "steelblue")
                     ->guides(.x = guide_axis(.angle = 45))
                     ->render(640, 440);
    return img;
}

static Image *zoom(void)
{
    Image *img = ccplot(mtcars, aes("wt", "mpg"))
                     ->geom_point(.size = 3)
                     ->geom_line(.colour = "grey50")
                     ->coord_cartesian(.xlim = { 2, 4 }, .ylim = { 15, 25 })
                     ->render(640, 440);
    return img;
}

static Image *dark(void)
{
    Image *img = ccplot(mpg, aes("cty", "hwy", .colour = "displ"))
                     ->geom_point(.size = 2)
                     ->theme_dark()
                     ->render(640, 440);
    return img;
}

static Image *custom_theme(void)
{
    Image *img = ccplot(mpg, aes("class", "hwy", .colour = "drv"))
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

typedef struct {
    const char *name, *title, *ggplot2;
    Image *(*fn)(void);
} Entry;

#define E(fn, title, gg) { #fn, title, gg, fn }
static const Entry entries[] = {
    E(scatter, "Scatter plot, discrete colour",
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
    E(wrap, "facet_wrap",
      "ggplot(mpg, aes(displ, hwy)) + geom_point(colour = \"grey30\") + facet_wrap(~ class, nrow = 2) + theme_bw()"),
    E(grid, "facet_grid",
      "ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point() + facet_grid(drv ~ cyl)"),
    E(free_scales, "Facets with free scales",
      "ggplot(mpg, aes(displ, hwy)) + geom_point() + facet_wrap(~ drv, scales = \"free\")"),
    E(rotated_labels, "Rotated axis labels",
      "ggplot(mpg, aes(manufacturer)) + geom_bar(fill = \"steelblue\") + guides(x = guide_axis(angle = 45))"),
    E(zoom, "Zooming with coord_cartesian",
      "ggplot(mtcars, aes(wt, mpg)) + geom_point(size = 3) + geom_line(colour = \"grey50\") + coord_cartesian(xlim = c(2, 4), ylim = c(15, 25))"),
    E(dark, "theme_dark",
      "ggplot(mpg, aes(cty, hwy, colour = displ)) + geom_point(size = 2) + theme_dark()"),
    E(custom_theme, "Customising the theme",
      "ggplot(mpg, aes(class, hwy, colour = drv)) + geom_point() + labs(...) + theme(axis.text.x = element_text(...), ...)"),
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
            "# ccplot gallery\n\n"
            "Each image below was rendered by ccplot from the C code under it, with the\n"
            "equivalent ggplot2 call for comparison. The page is generated by\n"
            "[examples/gallery.c](../../examples/gallery.c) (`cmake --build <dir> --target gallery_docs`),\n"
            "which copies the code from its own source, so code and images always match.\n\n");
    for (int i = 0; i < NENTRIES; i++)
        fprintf(out, "- [%s](#%d-%s)\n", entries[i].title, i + 1, entries[i].name);
    int rc = 0;
    for (int i = 0; i < NENTRIES; i++) {
        const Entry *e = &entries[i];
        fprintf(out, "\n<a id=\"%d-%s\"></a>\n## %d. %s\n\n", i + 1, e->name, i + 1, e->title);
        fprintf(out, "![%s](%s.png)\n\n```c\n", e->title, e->name);
        if (write_body(out, src, e->name) != 0) {
            fprintf(stderr, "gallery: no body found for %s\n", e->name);
            rc = -1;
        }
        fprintf(out, "```\n\nggplot2:\n\n```r\n%s\n```\n", e->ggplot2);
    }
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
            fprintf(stderr, "%s: %s\n", path, ccplot_last_error());
            ccplot_clear_error();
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
