/*
 * The render thread pool: every job runs once, runs nest, pools are reused
 * and freed; and plots render to the same pixels whatever ->threads(n).
 * SPDX-License-Identifier: MIT
 */
#include "ccplot.h"
#include "runtime/thread.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int *count;  /* per job */
    cc_pool *pool;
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
    if (c->inner) cc_pool_run(c->pool, c->inner, inner_job, c->nested + (size_t)job * c->inner);
}

static void test_pool_runs_every_job_once(void)
{
    CHECK(cc_cpu_count() >= 1);
    CHECK_EQ_INT(cc_pool_resolve(3), 3);
    CHECK(cc_pool_resolve(0) == cc_cpu_count() || cc_pool_resolve(0) == CC_POOL_MAX_THREADS);
    CHECK(cc_pool_new(1) == NULL);
    CHECK_EQ_INT(cc_pool_threads(NULL), 1);
    const int threads[] = { 1, 2, 3, 4, 8 };
    for (size_t t = 0; t < sizeof threads / sizeof *threads; t++) {
        cc_pool *p = cc_pool_new(threads[t]);
        CHECK_EQ_INT(cc_pool_threads(p), threads[t]);
        const int sizes[] = { 0, 1, 2, 7, 64, 1000 };
        for (int rep = 0; rep < 3; rep++) /* the same pool, run after run */
            for (size_t k = 0; k < sizeof sizes / sizeof *sizes; k++) {
                int n = sizes[k];
                int *count = calloc((size_t)(n > 0 ? n : 1), sizeof *count);
                int *nested = calloc((size_t)(n > 0 ? n : 1) * 5, sizeof *nested);
                REQUIRE(count && nested);
                job_ctx c = { count, p, rep == 2 ? 5 : 0, nested };
                cc_pool_run(p, n, outer_job, &c);
                int ok = 1;
                for (int j = 0; j < n; j++) ok &= count[j] == 1;
                for (int j = 0; c.inner && j < n * c.inner; j++) ok &= nested[j] == 1;
                if (!ok) printf("       %d threads, %d jobs: a job ran other than once\n", threads[t], n);
                CHECK(ok);
                free(count);
                free(nested);
            }
        cc_pool_free(p);
    }
    cc_pool_free(NULL);
    /* a pool that never ran starts no threads and frees cleanly */
    cc_pool_free(cc_pool_new(4));
}

/* 3000 points: enough work for density_2d to use the threads */
static DataFrame *cloud(void)
{
    double x[3000], y[3000]; /* the data frame copies them */
    unsigned s = 7;
    for (int i = 0; i < 3000; i++) {
        s = s * 1103515245u + 12345u;
        x[i] = (s >> 8) / 16777216.0;
        s = s * 1103515245u + 12345u;
        y[i] = x[i] * x[i] + 0.3 * ((s >> 8) / 16777216.0);
    }
    return df_new()->col_d("x", x, 3000)->col_d("y", y, 3000)->$$;
}

static Plot *plot_case(int k, int threads, DataFrame *df)
{
    switch (k) {
    case 0: /* the parallel stat: a large density_2d */
        return ccplot(df, aes("x", "y"))->geom_density_2d(.n = 60)->threads(threads)->$$;
    default:
        return ccplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()->geom_smooth()
            ->facet_wrap("~ drv")->threads(threads)->$$;
    }
}

static void test_same_pixels_whatever_the_threads(void)
{
    const int counts[] = { 2, 3, 4, 0 };
    DataFrame *df = cloud();
    REQUIRE(df != NULL);
    for (int k = 0; k < 2; k++) {
        Plot *p1 = plot_case(k, 1, df);
        REQUIRE(p1 != NULL);
        Image *ref = p1->render(420, 300);
        REQUIRE(ref != NULL);
        for (size_t c = 0; c < sizeof counts / sizeof *counts; c++) {
            Plot *p = plot_case(k, counts[c], df);
            REQUIRE(p != NULL);
            Image *img = p->render(420, 300);
            REQUIRE(img != NULL);
            int same = memcmp(img->pixels, ref->pixels, (size_t)ref->stride * ref->height) == 0;
            if (!same) printf("       plot %d differs with %d threads\n", k, counts[c]);
            CHECK(same);
            image_free(img);
            ccplot_free(p);
        }
        image_free(ref);
        ccplot_free(p1);
    }
    df_free(df);
    /* a negative count is an error */
    Image *bad = ccplot(mpg, aes("displ", "hwy"))->geom_point()->threads(-1)->render(100, 100);
    CHECK(bad == NULL);
    CHECK(strstr(ccplot_last_error(), "threads(): n must be 0") != NULL);
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_pool_runs_every_job_once), TEST_CASE(test_same_pixels_whatever_the_threads))
