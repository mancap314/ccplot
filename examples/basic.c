/*
 * cyplot basic example: a few classic ggplot2 plots, saved as PNG files.
 * SPDX-License-Identifier: MIT
 *
 *   ./basic [output-directory]
 */
#include <stdio.h>

#include "cyplot.h"

static int report(const char *file, int rc)
{
    if (rc == 0) printf("wrote %s\n", file);
    else fprintf(stderr, "%s: %s\n", file, cyplot_last_error());
    cyplot_clear_error();
    return rc != 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char path[512];
    int failures = 0;

    /* 1. Scatter plot with a colour legend */
    snprintf(path, sizeof path, "%s/scatter.png", dir);
    failures += report(path, cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                                 ->geom_point()
                                 ->labs(.title = "Engine size vs. highway mileage",
                                        .x = "Displacement (L)", .y = "Highway MPG")
                                 ->save_png(path, 800, 600));

    /* 2. Stacked bar chart, minimal theme, legend at the bottom */
    snprintf(path, sizeof path, "%s/bars.png", dir);
    failures += report(path, cyplot(mpg, aes("class", .fill = "drv"))
                                 ->geom_bar()
                                 ->theme_minimal()
                                 ->theme(.legend_position = "bottom")
                                 ->save_png(path, 800, 600));

    /* 3. Histograms in facets */
    snprintf(path, sizeof path, "%s/facets.png", dir);
    failures += report(path, cyplot(iris, aes("Sepal.Length", .fill = "Species"))
                                 ->geom_histogram(.binwidth = 0.25, .colour = "white")
                                 ->facet_wrap("~ Species", .ncol = 1)
                                 ->theme_bw()
                                 ->theme(.legend_position = "none")
                                 ->save_png(path, 600, 700));

    /* 4. Keep a plot (->$$) and render it twice: screen size and 2x for print */
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .colour = "hp"))
                  ->geom_point(.size = 3)
                  ->geom_hline(.yintercept = 20, .linetype = "dashed")
                  ->theme_classic()
                  ->$$;
    Image *img = $(p)->render(640, 480);
    snprintf(path, sizeof path, "%s/mtcars.png", dir);
    failures += report(path, img ? image_save_png(img, path) : -1);
    image_free(img);
    img = $(p)->render_dpi(1280, 960, 192);
    snprintf(path, sizeof path, "%s/mtcars@2x.png", dir);
    failures += report(path, img ? image_save_png(img, path) : -1);
    image_free(img);
    cyplot_free(p);

    return failures ? 1 : 0;
}
