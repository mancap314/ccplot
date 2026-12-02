/*
 * Plots built and rendered on several threads at once give what one thread
 * gives: pixels, SVG and PNG bytes. The plots share one kept data frame
 * (references counted atomically); each thread has its own chain state and
 * its own last error. Run under ThreadSanitizer in CI.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "output/png.h"
#include "runtime/thread.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCASES 6
#define NJOBS 48

static DataFrame *shared; /* kept, read by every thread */

static Plot *make(int k, int threads)
{
    switch (k) {
    case 0: return cyplot(shared, aes("x", "y"))->geom_point(.alpha = 0.4)->threads(threads)->$$;
    case 1:
        return cyplot(shared, aes("x", "y", .colour = "factor(g)"))->geom_smooth(.method = "loess")
            ->facet_wrap("~ g")->threads(threads)->$$;
    case 2: return cyplot(shared, aes("x", "y"))->geom_density_2d(.n = 40)->threads(threads)->$$;
    case 3: return cyplot(shared, aes("x"))->geom_histogram(.bins = 30)->theme_minimal()->threads(threads)->$$;
    case 4:
        return cyplot(mpg, aes("displ", "hwy", .colour = "class"))->geom_point()
            ->labs(.title = "Engines", .subtitle = "on many threads")->threads(threads)->$$;
    default:
        return cyplot(mtcars, aes("wt", "mpg", .label = "cyl"))->geom_text(.angle = 20)->coord_polar()
            ->threads(threads)->$$;
    }
}

typedef struct {
    Image *img;
    char *svg;
    uint8_t *png;
    size_t png_len;
} result;

static void render_case(int k, int threads, result *r)
{
    memset(r, 0, sizeof *r);
    Plot *p = make(k, threads);
    if (!p) return;
    r->img = $(p)->render(520, 400);
    r->svg = $(p)->render_svg(520, 400);
    if (r->img) r->png = cy_png_encode(r->img->pixels, r->img->width, r->img->height, r->img->stride, 0, -1, &r->png_len);
    cyplot_free(p);
}

static void free_result(result *r)
{
    image_free(r->img);
    cy_string_free(r->svg);
    free(r->png);
}

static result refs[NCASES];

typedef struct {
    int ok[NJOBS];      /* the job's results match the references */
    int err_ok[NJOBS];  /* its own error, and no other thread's */
} stress;

static void job(void *ctx, int j)
{
    stress *s = ctx;
    int k = j % NCASES;
    s->err_ok[j] = cyplot_last_error()[0] == 0; /* nothing left by another job */
    result r;
    render_case(k, 1 + j % 3, &r);
    const result *f = &refs[k];
    s->ok[j] = r.img && f->img && memcmp(r.img->pixels, f->img->pixels, (size_t)f->img->stride * f->img->height) == 0 &&
               r.svg && f->svg && strcmp(r.svg, f->svg) == 0 && r.png && r.png_len == f->png_len &&
               memcmp(r.png, f->png, r.png_len) == 0;
    free_result(&r);
    /* an error on this thread: seen here only */
    char want[64];
    snprintf(want, sizeof want, "job %d", j);
    Image *bad = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.title = want)->threads(-1)->render(50, 50);
    s->err_ok[j] &= bad == NULL && strstr(cyplot_last_error(), "threads(): n must be 0") != NULL;
    cyplot_clear_error();
}

static void test_render_on_many_threads(void)
{
    double x[2000], y[2000], g[2000];
    unsigned u = 11;
    for (int i = 0; i < 2000; i++) {
        u = u * 1103515245u + 12345u;
        x[i] = (u >> 8) / 16777216.0;
        u = u * 1103515245u + 12345u;
        y[i] = x[i] * (1 - x[i]) + 0.2 * ((u >> 8) / 16777216.0);
        g[i] = i % 3;
    }
    shared = df_new()->col_d("x", x, 2000)->col_d("y", y, 2000)->col_d("g", g, 2000)->$$;
    REQUIRE(shared != NULL);
    for (int k = 0; k < NCASES; k++) {
        render_case(k, 1, &refs[k]);
        REQUIRE(refs[k].img && refs[k].svg && refs[k].png);
    }
    stress *s = calloc(1, sizeof *s);
    REQUIRE(s != NULL);
    cy_pool *pool = cy_pool_new(8); /* 8 threads at once, whatever the CPU */
    REQUIRE(pool != NULL);
    cy_pool_run(pool, NJOBS, job, s);
    cy_pool_free(pool);
    int good = 0, errs = 0;
    for (int j = 0; j < NJOBS; j++) good += s->ok[j], errs += s->err_ok[j];
    printf("       %d / %d jobs matched, %d / %d kept their own errors\n", good, NJOBS, errs, NJOBS);
    CHECK_EQ_INT(good, NJOBS);
    CHECK_EQ_INT(errs, NJOBS);
    free(s);
    for (int k = 0; k < NCASES; k++) free_result(&refs[k]);
    df_free(shared);
    CHECK(cyplot_last_error()[0] == 0);
}

TEST_MAIN(TEST_CASE(test_render_on_many_threads))
