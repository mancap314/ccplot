/*
 * cyplot benchmark: wall-clock times of typical and heavy workloads, to
 * track performance (run it by hand on a Release build; timings are too
 * noisy for CI).
 *
 *   build/gcc-release/tools/cyplot_bench [repeat-factor]
 *       each line: the mean time per run in milliseconds
 *   build/gcc-release/tools/cyplot_bench --compare [reps] [threads]
 *       the workloads of tools/bench_ggplot2.R, end to end as ggsave() does
 *       there (build, render, write the PNG at 96 dpi): the median of `reps`
 *       runs (5) after a warm-up, on `threads` threads (0: one per
 *       processor). See docs/benchmarks.md.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* The median of `reps` runs after a warm-up; body returns 0 on success. */
#define MEDIAN(label, reps, body)                                                        \
    do {                                                                                 \
        double t_[64];                                                                   \
        int n_ = (reps) > 64 ? 64 : (reps), ok_ = (body) == 0;                           \
        for (int r_ = 0; r_ < n_; r_++) {                                                \
            double t0_ = now_ms();                                                       \
            ok_ &= (body) == 0;                                                          \
            t_[r_] = now_ms() - t0_;                                                     \
        }                                                                                \
        qsort(t_, (size_t)n_, sizeof *t_, cmp_double);                                   \
        double m_ = n_ % 2 ? t_[n_ / 2] : 0.5 * (t_[n_ / 2 - 1] + t_[n_ / 2]);           \
        printf("%-46s %10.1f ms%s\n", label, m_, ok_ ? "" : "  (FAILED)");               \
        fflush(stdout);                                                                  \
    } while (0)

#define SAVE(plot, w, h) ((plot)->threads(threads)->ggsave(out, w, h, .units = "px", .dpi = 96))

static int compare(int reps, int threads)
{
    /* the data of tools/bench_ggplot2.R: the same sizes and distributions */
    enum { N = 100000 };
    static double x[N], y[N], g[N];
    unsigned s = 1;
    for (int i = 0; i < N; i++) {
        s = s * 1103515245u + 12345u;
        x[i] = (s >> 8) / 16777216.0;
        s = s * 1103515245u + 12345u;
        y[i] = x[i] + 0.3 * ((s >> 8) / 16777216.0);
        g[i] = (double)(i % 4);
    }
    DataFrame *big = df_new()->col_d("x", x, N)->col_d("y", y, N)->col_d("g", g, N)->$$;
    DataFrame *labels = df_new()->col_d("x", x, 10000)->col_d("y", y, 10000)->$$;
    const char *out = "cyplot_bench_compare.png";
    if (threads > 0) printf("cyplot %s, %d thread(s), median of %d runs (ms)\n", CYPLOT_VERSION_STRING, threads, reps);
    else printf("cyplot %s, one thread per processor, median of %d runs (ms)\n", CYPLOT_VERSION_STRING, reps);
    MEDIAN("mpg scatter 800x600", reps, SAVE(cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point(), 800, 600));
    MEDIAN("mpg scatter 2400x1800", reps,
           SAVE(cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point(), 2400, 1800));
    MEDIAN("economics line 800x600", reps, SAVE(cyplot(economics, aes("date", "unemploy"))->geom_line(), 800, 600));
    MEDIAN("mpg facet_wrap(~class) + loess 1200x900", reps,
           SAVE(cyplot(mpg, aes("displ", "hwy"))->geom_point()->geom_smooth(.method = "loess")->facet_wrap("~ class"),
                1200, 900));
    MEDIAN("100k points scatter 800x600", reps, SAVE(cyplot(big, aes("x", "y"))->geom_point(.alpha = 0.1), 800, 600));
    MEDIAN("100k points histogram", reps, SAVE(cyplot(big, aes("x"))->geom_histogram(.bins = 30), 800, 600));
    MEDIAN("100k points density, 4 groups", reps,
           SAVE(cyplot(big, aes("x", .colour = "factor(g)"))->geom_density(), 800, 600));
    MEDIAN("100k points bin_2d", reps, SAVE(cyplot(big, aes("x", "y"))->geom_bin_2d(.bins = 30), 800, 600));
    MEDIAN("100k points density_2d", reps, SAVE(cyplot(big, aes("x", "y"))->geom_density_2d(), 800, 600));
    MEDIAN("10k text labels 800x600", reps,
           SAVE(cyplot(labels, aes("x", "y", .label = "round(x * 1000)"))->geom_text(.size = 3), 800, 600));
    df_free(labels);
    df_free(big);
    remove(out);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--compare"))
        return compare(argc > 2 ? atoi(argv[2]) : 5, argc > 3 ? atoi(argv[3]) : 0);
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    if (scale < 1) scale = 1;
    enum { N = 100000 };
    static double x[N], y[N], g[N], z[N];
    unsigned s = 1;
    for (int i = 0; i < N; i++) { /* a small LCG: the same data on every platform */
        s = s * 1103515245u + 12345u;
        x[i] = (s >> 8) / 16777216.0;
        s = s * 1103515245u + 12345u;
        y[i] = x[i] + 0.3 * ((s >> 8) / 16777216.0);
        g[i] = (double)(i % 4);
        z[i] = x[i] * y[i];
    }
    DataFrame *big = df_new()->col_d("x", x, N)->col_d("y", y, N)->col_d("g", g, N)->col_d("z", z, N)->$$;
    /* a 200 x 200 grid surface: 39,601 cells (two triangles each) */
    enum { G = 200 };
    static double sx[G * G], sy[G * G], sz[G * G];
    for (int j = 0, k = 0; j < G; j++)
        for (int i = 0; i < G; i++, k++) {
            sx[k] = -3 + 6.0 * i / (G - 1), sy[k] = -3 + 6.0 * j / (G - 1);
            double r = sqrt(sx[k] * sx[k] + sy[k] * sy[k]);
            sz[k] = r > 0 ? sin(2 * r) / r : 2;
        }
    DataFrame *grid = df_new()->col_d("x", sx, G * G)->col_d("y", sy, G * G)->col_d("z", sz, G * G)->$$;
    DataFrame *labels = df_new()->col_d("x", x, 10000)->col_d("y", y, 10000)->$$; /* the first 10k points */
    const char *tmp = "cyplot_bench_tmp.png";
    Image *img;

    printf("cyplot %s benchmark (mean per run)\n", CYPLOT_VERSION_STRING);
    BENCH("mpg scatter 800x600: build + render", 20,
          img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(800, 600);
          image_free(img));
    BENCH("mpg scatter 2400x1800: build + render", 5,
          img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(2400, 1800);
          image_free(img));
    img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->render(800, 600);
    BENCH("save PNG 800x600", 10, image_save_png(img, tmp));
    image_free(img);
    img = cyplot(mpg, aes("displ", "hwy"))->geom_point()->render(2400, 1800);
    BENCH("save PNG 2400x1800", 3, image_save_png(img, tmp));
    image_free(img);
    BENCH("economics line 800x600", 20,
          img = cyplot(economics, aes("date", "unemploy"))->geom_line()->render(800, 600); image_free(img));
    BENCH("mpg facet_wrap(~class) + loess 1200x900", 3,
          img = cyplot(mpg, aes("displ", "hwy"))->geom_point()->geom_smooth()->facet_wrap("~ class")->render(1200, 900);
          image_free(img));
    BENCH("100k points scatter 800x600", 1,
          img = cyplot(big, aes("x", "y"))->geom_point(.alpha = 0.1)->render(800, 600); image_free(img));
    BENCH("100k points histogram", 3, img = cyplot(big, aes("x"))->geom_histogram()->render(800, 600); image_free(img));
    BENCH("100k points density, 4 groups", 3,
          img = cyplot(big, aes("x", .colour = "factor(g)"))->geom_density()->render(800, 600); image_free(img));
    BENCH("100k points bin_2d", 3, img = cyplot(big, aes("x", "y"))->geom_bin_2d()->render(800, 600); image_free(img));
    BENCH("100k points density_2d", 1,
          img = cyplot(big, aes("x", "y"))->geom_density_2d()->render(800, 600); image_free(img));
    BENCH("10k text labels 800x600", 1,
          img = cyplot(labels, aes("x", "y", .label = "round(x * 1000)"))->geom_text(.size = 3)->render(800, 600);
          image_free(img));
    BENCH("100k points 3D scatter 800x600 (coord_3d)", 1,
          img = cyplot(big, aes("x", "y", .z = "z"))->geom_point(.alpha = 0.1)->coord_3d(.theta = 30, .phi = 20)
                    ->render(800, 600);
          image_free(img));
    BENCH("200x200 grid as geom_raster (2D)", 3,
          img = cyplot(grid, aes("x", "y", .fill = "z"))->geom_raster()->render(800, 600); image_free(img));
    BENCH("200x200 surface, filled by z (coord_3d)", 3,
          img = cyplot(grid, aes("x", "y", .z = "z", .fill = "z"))->geom_surface(.colour = "NA")
                    ->coord_3d(.theta = 30, .phi = 30)->render(800, 600);
          image_free(img));
    BENCH("200x200 surface, shaded wireframe (coord_3d)", 3,
          img = cyplot(grid, aes("x", "y", .z = "z"))->geom_surface(.linewidth = 0.1)
                    ->coord_3d(.theta = 30, .phi = 30, .shade = 0.75)->render(800, 600);
          image_free(img));
    df_free(grid);
    df_free(labels);
    df_free(big);
    remove(tmp);
    return 0;
}
