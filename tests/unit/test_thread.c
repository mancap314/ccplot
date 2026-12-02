/*
 * The render thread pool: every job runs once, runs nest, pools are reused
 * and freed; and plots render to the same pixels whatever ->threads(n).
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "runtime/thread.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int *count;  /* per job */
    cy_pool *pool;
    int inner;   /* nested jobs per job */
    int *nested; /* njobs * inner */
} job_ctx;

static void inner_job(void *ctx, int job)
{
    int *slot = ctx;
    slot[job]++;
}

static void outer_job(void *ctx, int job)
{
    job_ctx *c = ctx;
    /* some work, so that jobs overlap; its result (1999000) is checked */
    double s = 0;
    for (int i = 0; i < 2000; i++) s += i;
    c->count[job] += s == 1999000.0;
    if (c->inner) cy_pool_run(c->pool, c->inner, inner_job, c->nested + (size_t)job * c->inner);
}

static void test_pool_runs_every_job_once(void)
{
    CHECK(cy_cpu_count() >= 1);
    CHECK_EQ_INT(cy_pool_resolve(3), 3);
    CHECK(cy_pool_resolve(0) == cy_cpu_count() || cy_pool_resolve(0) == CY_POOL_MAX_THREADS);
    CHECK(cy_pool_new(1) == NULL);
    CHECK_EQ_INT(cy_pool_threads(NULL), 1);
    const int threads[] = { 1, 2, 3, 4, 8 };
    for (size_t t = 0; t < sizeof threads / sizeof *threads; t++) {
        cy_pool *p = cy_pool_new(threads[t]);
        CHECK_EQ_INT(cy_pool_threads(p), threads[t]);
        const int sizes[] = { 0, 1, 2, 7, 64, 1000 };
        for (int rep = 0; rep < 3; rep++) /* the same pool, run after run */
            for (size_t k = 0; k < sizeof sizes / sizeof *sizes; k++) {
                int n = sizes[k];
                int *count = calloc((size_t)(n > 0 ? n : 1), sizeof *count);
                int *nested = calloc((size_t)(n > 0 ? n : 1) * 5, sizeof *nested);
                REQUIRE(count && nested);
                job_ctx c = { count, p, rep == 2 ? 5 : 0, nested };
                cy_pool_run(p, n, outer_job, &c);
                int ok = 1;
                for (int j = 0; j < n; j++) ok &= count[j] == 1;
                for (int j = 0; c.inner && j < n * c.inner; j++) ok &= nested[j] == 1;
                if (!ok) printf("       %d threads, %d jobs: a job ran other than once\n", threads[t], n);
                CHECK(ok);
                free(count);
                free(nested);
            }
        cy_pool_free(p);
    }
    cy_pool_free(NULL);
    /* a pool that never ran starts no threads and frees cleanly */
    cy_pool_free(cy_pool_new(4));
}

/* 3000 points: enough work for density_2d to use the threads */
static DataFrame *cloud(void)
{
    double x[3000], y[3000], g[3000]; /* the data frame copies them */
    unsigned s = 7;
    for (int i = 0; i < 3000; i++) {
        s = s * 1103515245u + 12345u;
        x[i] = (s >> 8) / 16777216.0;
        s = s * 1103515245u + 12345u;
        y[i] = x[i] * x[i] + 0.3 * ((s >> 8) / 16777216.0);
        g[i] = i % 3;
    }
    return df_new()->col_d("x", x, 3000)->col_d("y", y, 3000)->col_d("g", g, 3000)->$$;
}

static Plot *plot_case(int k, int threads, DataFrame *df)
{
    switch (k) {
    case 0: /* the parallel stat: a large density_2d, filled bands */
        return cyplot(df, aes("x", "y"))->geom_density_2d(.n = 60)->geom_point(.alpha = 0.3)->threads(threads)->$$;
    case 1: /* facets, smooth bands, legend, many point sprites across band edges */
        return cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point(.size = 3)->geom_smooth()
            ->facet_wrap("~ drv")->threads(threads)->$$;
    case 2: /* rotated text, wide strokes, shapes with fills */
        return cyplot(mtcars, aes("wt", "mpg", .fill = "factor(cyl)", .label = "mpg"))
            ->geom_point(.shape = 21, .size = 6, .stroke = 2)->geom_text(.angle = 30, .size = 5)
            ->geom_hline(.yintercept = 20, .linewidth = 3)->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1))
            ->labs(.title = "Weight and fuel use")->threads(threads)->$$;
    case 3: /* polar coordinates and bars */
        return cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->coord_polar()->threads(threads)->$$;
    case 5: /* stats per group on the threads: 4 groups of 3000 rows */
        return cyplot(df, aes("x", "y", .colour = "factor(round(x * 3))"))->geom_smooth(.method = "loess")
            ->geom_density_2d(.n = 30)->threads(threads)->$$;
    case 6: /* stats per panel on the threads: 3 panels */
        return cyplot(df, aes("x", "y", .colour = "factor(round(x * 3))"))->geom_smooth(.method = "loess")
            ->geom_density_2d(.n = 30)->facet_wrap("~ g")->threads(threads)->$$;
    default: { /* a raster: a 40 x 30 grid */
        double gx[1200], gy[1200], gz[1200];
        for (int i = 0; i < 1200; i++) gx[i] = i % 40, gy[i] = i / 40, gz[i] = (i % 40) * (i / 40) % 17;
        return cyplot(df_new()->col_d("x", gx, 1200)->col_d("y", gy, 1200)->col_d("z", gz, 1200),
                      aes("x", "y", .fill = "z"))
            ->geom_raster()->threads(threads)->$$;
    }
    }
}

static void test_same_pixels_whatever_the_threads(void)
{
    const int counts[] = { 2, 3, 4, 7, 0 };
    /* small (drawn in one go) and large (drawn in bands) */
    const int sizes[][2] = { { 420, 300 }, { 977, 701 } };
    DataFrame *df = cloud();
    REQUIRE(df != NULL);
    int compared = 0;
    for (int k = 0; k < 7; k++)
        for (int z = 0; z < 2; z++) {
            int w = sizes[z][0], h = sizes[z][1];
            Plot *p1 = plot_case(k, 1, df);
            REQUIRE(p1 != NULL);
            Image *ref = p1->render(w, h);
            if (!ref) printf("       plot %d: %s\n", k, cyplot_last_error());
            REQUIRE(ref != NULL);
            for (size_t c = 0; c < sizeof counts / sizeof *counts; c++) {
                Plot *p = plot_case(k, counts[c], df);
                REQUIRE(p != NULL);
                Image *img = p->render(w, h);
                REQUIRE(img != NULL);
                int same = memcmp(img->pixels, ref->pixels, (size_t)ref->stride * ref->height) == 0;
                if (!same) printf("       plot %d (%dx%d) differs with %d threads\n", k, w, h, counts[c]);
                CHECK(same);
                compared++;
                image_free(img);
                cyplot_free(p);
            }
            image_free(ref);
            cyplot_free(p1);
        }
    printf("       %d renders compared\n", compared);
    df_free(df);
    /* a negative count is an error */
    Image *bad = cyplot(mpg, aes("displ", "hwy"))->geom_point()->threads(-1)->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(cyplot_last_error(), "threads(): n must be 0") != NULL);
    cyplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_pool_runs_every_job_once), TEST_CASE(test_same_pixels_whatever_the_threads))
