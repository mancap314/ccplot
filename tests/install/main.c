/*
 * Built against an installed cyplot (find_package or pkg-config): renders
 * a plot, saves it as PNG, and checks the result. Exit status 0 on success.
 * SPDX-License-Identifier: MIT
 */
#include <cyplot.h>

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "consumer.png";
    printf("cyplot %s\n", cyplot_version());
    if (strcmp(cyplot_version(), CYPLOT_VERSION_STRING) != 0) {
        fprintf(stderr, "header %s and library %s differ\n", CYPLOT_VERSION_STRING, cyplot_version());
        return 1;
    }
    Image *img = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                     ->geom_point(.size = 3)
                     ->labs(.title = "Built against the installed package")
                     ->render(400, 300);
    if (!img || img->width != 400 || img->height != 300) {
        fprintf(stderr, "render failed: %s\n", cyplot_last_error());
        return 1;
    }
    int rc = image_save_png(img, out);
    image_free(img);
    if (rc != 0) {
        fprintf(stderr, "cannot write %s\n", out);
        return 1;
    }
    printf("wrote %s\n", out);
    return 0;
}
