/*
 * ccplot benchmark: wall-clock times of typical and heavy workloads, to
 * track performance (run it by hand on a Release build; timings are too
 * noisy for CI).
 *
 *   build/gcc-release/tools/ccplot_bench [repeat-factor]
 *
 * Each line reports the mean time per run in milliseconds.
 * SPDX-License-Identifier: MIT
 */
#include "ccplot.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

#define BENCH(label, reps, body)                                                         \
    do {                                                                                 \
        int n_ = (reps) * scale;                                                         \
        double t0_ = now_ms();                                                           \
        for (int r_ = 0; r_ < n_; r_++) { body; }                                        \
        printf("%-46s %10.2f ms\n", label, (now_ms() - t0_) / n_);                       \
        fflush(stdout);                                                                  \
    } while (0)

int main(int argc, char **argv)
{
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    if (scale < 1) scale = 1;
    enum { N = 100000 };
    static double x[N], y[N], g[N];
    unsigned s = 1;
    for (int i = 0; i < N; i++) { /* a small LCG: the same data on every platform */
        s = s * 1103515245u + 12345u;
        x[i] = (s >> 8) / 16777216.0;
        s = s * 1103515245u + 12345u;
        y[i] = x[i] + 0.3 * ((s >> 8) / 16777216.0);
        g[i] = (double)(i % 4);
    }
    DataFrame *big = df_new()->col_d("x", x, N)->col_d("y", y, N)->col_d("g", g, N)->$$;
    DataFrame *labels = df_new()->col_d("x", x, 10000)->col_d("y", y, 10000)->$$; /* the first 10k points */
    const char *tmp = "ccplot_bench_tmp.png";
    Image *img;

    printf("ccplot %s benchmark (mean per run)\n", CCPLOT_VERSION_STRING);
    BENCH("mpg scatter 800x600: build + render", 20,
          img = ccplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(800, 600);
          image_free(img));
    BENCH("mpg scatter 2400x1800: build + render", 5,
          img = ccplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(2400, 1800);
          image_free(img));
    img = ccplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(800, 600);
    BENCH("save PNG 800x600", 10, image_save_png(img, tmp));
    image_free(img);
    img = ccplot(mpg, aes("displ", "hwy"))->geom_point()->render(2400, 1800);
    BENCH("save PNG 2400x1800", 3, image_save_png(img, tmp));
    image_free(img);
    BENCH("economics line 800x600", 20,
          img = ccplot(economics, aes("date", "unemploy"))->geom_line()->render(800, 600); image_free(img));
    BENCH("mpg facet_wrap(~class) + loess 1200x900", 3,
          img = ccplot(mpg, aes("displ", "hwy"))->geom_point()->geom_smooth()->facet_wrap("~ class")->render(1200, 900);
          image_free(img));
    BENCH("100k points scatter 800x600", 1,
          img = ccplot(big, aes("x", "y"))->geom_point(.alpha = 0.1)->render(800, 600); image_free(img));
    BENCH("100k points histogram", 3, img = ccplot(big, aes("x"))->geom_histogram()->render(800, 600); image_free(img));
    BENCH("100k points density, 4 groups", 3,
          img = ccplot(big, aes("x", .colour = "factor(g)"))->geom_density()->render(800, 600); image_free(img));
    BENCH("100k points bin_2d", 3, img = ccplot(big, aes("x", "y"))->geom_bin_2d()->render(800, 600); image_free(img));
    BENCH("100k points density_2d", 1,
          img = ccplot(big, aes("x", "y"))->geom_density_2d()->render(800, 600); image_free(img));
    BENCH("10k text labels 800x600", 1,
          img = ccplot(labels, aes("x", "y", .label = "round(x * 1000)"))->geom_text(.size = 3)->render(800, 600);
          image_free(img));
    df_free(labels);
    df_free(big);
    remove(tmp);
    return 0;
}
