/*
 * Draws cyplot's logo with cyplot: a ggplot2-style panel (grey, white grid,
 * points in ggplot2's hue colours, a trend line in the accent blue) and the
 * name. Writes the light and dark variants as SVG (text as outlines, so it
 * looks the same everywhere) and PNG:
 *
 *   cyplot_logo <dir>     -> logo.svg, logo-dark.svg, logo.png, logo-dark.png
 *
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"

#include <math.h>
#include <stdio.h>

#define W 760
#define H 200

/* The logo on a background `paper`, its name in `ink`. */
static Plot *logo(const char *ink, const char *paper)
{
    /* the icon: a rounded square, [0, 1] x [0, 1] */
    enum { ARC = 24 };
    static double rx[4 * (ARC + 1)], ry[4 * (ARC + 1)];
    const double r = 0.2, cx[4] = { 1 - r, r, r, 1 - r }, cy[4] = { 1 - r, 1 - r, r, r };
    for (int c = 0, k = 0; c < 4; c++)
        for (int i = 0; i <= ARC; i++, k++) {
            double a = (c * 90.0 + 90.0 * i / ARC) * 3.14159265358979323846 / 180;
            rx[k] = cx[c] + r * cos(a);
            ry[k] = cy[c] + r * sin(a);
        }
    /* a trend through the points */
    enum { NT = 40 };
    static double tx[NT], ty[NT];
    for (int i = 0; i < NT; i++) {
        tx[i] = 0.14 + 0.72 * i / (NT - 1);
        ty[i] = 0.18 + 0.62 * pow((tx[i] - 0.14) / 0.72, 1.4);
    }
    return cyplot()
        ->geom_polygon(.data = df_new()->col_d("x", rx, 4 * (ARC + 1))->col_d("y", ry, 4 * (ARC + 1)),
                       .mapping = aes("x", "y"), .fill = "#EBEBEB", .colour = "NA")
        ->annotate("segment", .xs = cy_c(0.333, 0.667, 0.07, 0.07), .xends = cy_c(0.333, 0.667, 0.93, 0.93),
                   .ys = cy_c(0.07, 0.07, 0.333, 0.667), .yends = cy_c(0.93, 0.93, 0.333, 0.667),
                   .colour = "white", .linewidth = 1.6)
        ->geom_path(.data = df_new()->col_d("x", tx, NT)->col_d("y", ty, NT), .mapping = aes("x", "y"),
                    .colour = "#3366FF", .linewidth = 2.2)
        ->annotate("point", .xs = cy_c(0.22, 0.42, 0.62, 0.80), .ys = cy_c(0.30, 0.30, 0.56, 0.70), .size = 7,
                   .colour = "white")
        ->geom_point(.data = df_new()
                                 ->col_d("x", (double[]){ 0.22, 0.42, 0.62, 0.80 }, 4)
                                 ->col_d("y", (double[]){ 0.30, 0.30, 0.56, 0.70 }, 4)
                                 ->col_s("g", (const char *[]){ "a", "b", "c", "d" }, 4),
                     .mapping = aes("x", "y", .colour = "g"), .size = 5.2)
        ->scale_colour_manual(.values = cy_s("#F8766D", "#7CAE00", "#00BFC4", "#C77CFF"), .guide = "none")
        ->annotate("text", .x = 1.28, .y = 0.47, .label = "cyplot", .hjust = 0, .size = 36, .fontface = "bold",
                   .colour = ink)
        ->scale_x_continuous(.limits = { 0, 3.8 }, .expand = expansion())
        ->scale_y_continuous(.limits = { 0, 1 }, .expand = expansion())
        ->coord_fixed()
        ->theme_void(.paper = paper)
        ->theme(.plot_margin = { 8, 8, 8, 8 })
        ->$$;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    struct {
        const char *name, *ink, *paper;
    } v[2] = { { "logo", "#24292f", "white" }, { "logo-dark", "#e6edf3", "#0d1117" } };
    char path[1024];
    for (int k = 0; k < 2; k++) {
        Plot *p = logo(v[k].ink, v[k].paper);
        snprintf(path, sizeof path, "%s/%s.svg", dir, v[k].name);
        if ($(p)->save_svg(path, W, H, .text_as_paths = 1)) goto fail;
        snprintf(path, sizeof path, "%s/%s.png", dir, v[k].name);
        if ($(p)->ggsave(path, .width = W / 96.0, .height = H / 96.0, .units = "in", .dpi = 192)) goto fail;
        cyplot_free(p);
        continue;
    fail:
        fprintf(stderr, "%s: %s\n", path, cyplot_last_error());
        cyplot_free(p);
        return 1;
    }
    return 0;
}
