/* SPDX-License-Identifier: MIT */
#include "grammar/ldata.h"
#include "stat/stat.h"
#include "test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Layer data from a numeric x (and optional discrete group via codes). */
static void make_x(cy_ldata *d, const double *x, int n)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *v = cy_ldata_set_num(d, CY_A_X);
    for (int i = 0; i < n; i++) v[i] = x[i];
    cy_ldata_add_group(d);
}

static cy_layer layer_with(CyLayerArgs a)
{
    cy_layer l;
    memset(&l, 0, sizeof l);
    l.params = a;
    return l;
}

/* mpg$class mapped to discrete positions 1..7 (as the build will do). */
static void mpg_class_positions(cy_ldata *d, const char *fill)
{
    char err[200];
    Plot *p = cyplot(mpg, aes("class", .fill = fill))->$$;
    cy_layer l = layer_with(CY_LAYER_ARGS());
    REQUIRE(cy_layer_compute_aesthetics(p->impl_, &l, d, err, sizeof err) == 0);
    cy_vec *x = &d->aes[CY_A_X];
    cy_vec num;
    cy_vec_new_num(&num, d->n);
    for (int i = 0; i < d->n; i++) num.num[i] = x->code[i] + 1;
    num.mapped_discrete = 1;
    cy_vec_free(x);
    *x = num;
    cyplot_free(p);
}

static void test_stat_count(void)
{
    char err[200];
    cy_ldata in, out;
    cy_stat_ctx ctx = { .x_range = { 0, 0 } };
    cy_layer l = layer_with(CY_LAYER_ARGS());

    mpg_class_positions(&in, NULL); /* no fill: x is the only discrete aes */
    CHECK_EQ_INT(in.ngroups, 7);    /* x itself is discrete -> groups by x */
    REQUIRE(CY_STAT_COUNT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 7);
    double expect[7] = { 5, 47, 41, 11, 33, 35, 62 }; /* table(mpg$class) */
    const double *cnt = cy_ldata_extra(&out, "count"), *prop = cy_ldata_extra(&out, "prop");
    for (int k = 0; k < 7; k++) {
        CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[k], k + 1, 0);
        CHECK_NEAR(cnt[k], expect[k], 0);
        CHECK_NEAR(prop[k], 1.0, 0); /* one x per group */
    }
    CHECK(out.aes[CY_A_X].mapped_discrete);
    CHECK_STR_EQ(CY_STAT_COUNT.default_y, "count");
    cy_ldata_free(&in);
    cy_ldata_free(&out);

    /* fill = drv: counts per (class, drv); constant fill is carried along */
    mpg_class_positions(&in, "drv");
    REQUIRE(CY_STAT_COUNT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    double compact_4wd = -1, suv_r = -1;
    for (int i = 0; i < out.n; i++) {
        const char *drv = cy_vec_label(&out.aes[CY_A_FILL], i);
        double x = cy_ldata_num(&out, CY_A_X)[i];
        if (x == 2 && strcmp(drv, "4") == 0) compact_4wd = cy_ldata_extra(&out, "count")[i];
        if (x == 7 && strcmp(drv, "r") == 0) suv_r = cy_ldata_extra(&out, "count")[i];
    }
    CHECK_NEAR(compact_4wd, 12, 0); /* table(mpg$class, mpg$drv) */
    CHECK_NEAR(suv_r, 11, 0);
    cy_ldata_free(&in);
    cy_ldata_free(&out);
}

static void test_stat_bin(void)
{
    char err[200];
    cy_ldata in, out;
    cy_layer l = layer_with(CY_LAYER_ARGS());

    /* x = 0..29, default 30 bins over the range: one integer per bin */
    double x[30];
    for (int i = 0; i < 30; i++) x[i] = i;
    make_x(&in, x, 30);
    cy_stat_ctx ctx = { .x_range = { 0, 29 } };
    /* pad (geom_freqpoly): an empty bin one width beyond each end */
    cy_layer lp = layer_with(CY_LAYER_ARGS(.pad = 1));
    REQUIRE(CY_STAT_BIN.compute(&lp, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 32);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], -1, 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[31], 30, 1e-12);
    CHECK_NEAR(cy_ldata_extra(&out, "count")[0], 0, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "count")[1], 1, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "count")[31], 0, 0);
    cy_ldata_free(&out);
    REQUIRE(CY_STAT_BIN.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 30);
    int ones = 1;
    for (int k = 0; k < 30; k++) ones &= cy_ldata_extra(&out, "count")[k] == 1;
    CHECK(ones);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_XMIN)[0], -0.5, 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[29], 29, 1e-12);
    cy_ldata_free(&in);
    cy_ldata_free(&out);

    /* binwidth + boundary, right-closed. ggplot starts at
     * boundary + floor((min - boundary) / width) * width = 1, so the breaks
     * are 1..10: [1,2] (2,3] ... (9,10] */
    double y[8] = { 1, 1.5, 2, 2, 3, 3, 3, 10 };
    make_x(&in, y, 8);
    cy_stat_ctx c2 = { .x_range = { 1, 10 } };
    cy_layer lw = layer_with(CY_LAYER_ARGS(.binwidth = 1, .boundary = 0));
    REQUIRE(CY_STAT_BIN.compute(&lw, &in, &out, &c2, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 9);
    const double *cnt = cy_ldata_extra(&out, "count");
    CHECK_NEAR(cnt[0], 4, 0); /* 1 (include.lowest), 1.5, 2, 2 */
    CHECK_NEAR(cnt[1], 3, 0); /* 3, 3, 3 */
    CHECK_NEAR(cnt[8], 1, 0); /* 10 */
    double integral = 0;
    for (int k = 0; k < out.n; k++) integral += cy_ldata_extra(&out, "density")[k] * cy_ldata_extra(&out, "width")[k];
    CHECK_NEAR(integral, 1, 1e-12);
    CHECK_NEAR(cy_ldata_extra(&out, "ncount")[0], 1, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "ncount")[1], 0.75, 0);
    cy_ldata_free(&out);

    /* closed = "left": [1,2) [2,3) ... [9,10] */
    cy_layer ll = layer_with(CY_LAYER_ARGS(.binwidth = 1, .boundary = 0, .closed = "left"));
    REQUIRE(CY_STAT_BIN.compute(&ll, &in, &out, &c2, err, sizeof err) == 0);
    cnt = cy_ldata_extra(&out, "count");
    CHECK_NEAR(cnt[0], 2, 0); /* 1, 1.5 */
    CHECK_NEAR(cnt[1], 2, 0); /* 2, 2 */
    CHECK_NEAR(cnt[2], 3, 0); /* 3, 3, 3 */
    CHECK_NEAR(cnt[8], 1, 0); /* 10 (include.lowest at the top) */
    cy_ldata_free(&out);

    /* errors */
    cy_layer bad = layer_with(CY_LAYER_ARGS(.binwidth = -1));
    CHECK_EQ_INT(CY_STAT_BIN.compute(&bad, &in, &out, &c2, err, sizeof err), -1);
    CHECK(strstr(err, "binwidth must be positive") != NULL);
    cy_ldata_free(&in);
}

static void test_stat_identity_and_align(void)
{
    char err[200];
    cy_ldata in, out;
    cy_layer l = layer_with(CY_LAYER_ARGS());
    cy_stat_ctx ctx = { .x_range = { 0, 0 } };
    double x[3] = { 3, 1, 2 };
    make_x(&in, x, 3);
    REQUIRE(CY_STAT_IDENTITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 3);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 3, 0);
    cy_ldata_free(&in);
    cy_ldata_free(&out);

    /* two groups on different x: aligned on the union, padded with zeros */
    memset(&in, 0, sizeof in);
    in.n = 6;
    double *ax = cy_ldata_set_num(&in, CY_A_X), *ay = cy_ldata_set_num(&in, CY_A_Y);
    double xs[6] = { 1, 2, 3, 2, 3, 4 }, ys[6] = { 1, 1, 1, 2, 2, 2 };
    for (int i = 0; i < 6; i++) ax[i] = xs[i], ay[i] = ys[i];
    cy_vec *g = &in.aes[CY_A_GROUP];
    cy_vec_new_num(g, 6);
    for (int i = 0; i < 6; i++) g->num[i] = i < 3 ? 1 : 2;
    cy_ldata_add_group(&in);
    REQUIRE(CY_STAT_ALIGN.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    /* group 1: 7 locations in [1, 3] + 2 padding rows */
    int n1 = 0;
    for (int i = 0; i < out.n; i++) n1 += out.group[i] == 0;
    CHECK_EQ_INT(n1, 9);
    CHECK_EQ_INT(out.n, 18);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[0], 0, 0);           /* padding */
    CHECK_NEAR(cy_ldata_extra(&out, "align_padding")[0], 1, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 1 - 0.003, 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[1], 1, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[8], 0, 0);
    cy_ldata_free(&in);
    cy_ldata_free(&out);
    CHECK(cy_stat_find("bin") == &CY_STAT_BIN);
    CHECK(cy_stat_find("nope") == NULL);
}

/* Rows (x, y) in groups g; x NULL leaves x unmapped. */
static void make_xy(cy_ldata *d, const double *x, const double *y, const int *g, int n, int ngroups)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *vy = cy_ldata_set_num(d, CY_A_Y);
    for (int i = 0; i < n; i++) vy[i] = y[i];
    if (x) {
        double *vx = cy_ldata_set_num(d, CY_A_X);
        for (int i = 0; i < n; i++) vx[i] = x[i];
        d->aes[CY_A_X].mapped_discrete = 1;
    }
    d->group = malloc((size_t)n * sizeof(int));
    for (int i = 0; i < n; i++) d->group[i] = g ? g[i] : 0;
    d->ngroups = ngroups;
    d->no_group = g == NULL;
}

static void test_stat_boxplot(void)
{
    char err[200];
    cy_ldata in, out;
    cy_stat_ctx ctx = { .x_range = { 0, 0 } };
    cy_layer l = layer_with(CY_LAYER_ARGS());

    /* R: quantile type 7 of c(1:10, 30) and Tukey's 1.5 IQR rule */
    CHECK_NEAR(cy_quantile7((const double[]){ 1, 2, 3, 4 }, 4, 0.25), 1.75, 1e-15);
    CHECK_NEAR(cy_quantile7((const double[]){ 5 }, 1, 0.75), 5, 0);
    double y[12] = { 30, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, NAN };
    make_xy(&in, NULL, y, NULL, 12, 1);
    REQUIRE(CY_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 1);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 0, 0);      /* no x: one box at 0 */
    CHECK_NEAR(cy_ldata_num(&out, CY_A_LOWER)[0], 3.5, 1e-15);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_MIDDLE)[0], 6, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_UPPER)[0], 8.5, 1e-15);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_YMIN)[0], 1, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_YMAX)[0], 10, 0);  /* whisker stops at the last non-outlier */
    REQUIRE(out.outl != NULL);
    CHECK_EQ_INT(out.noutl[0], 1);
    CHECK_NEAR(out.outl[0][0], 30, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "width")[0], 0.75, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "relvarwidth")[0], sqrt(11.0), 1e-15);
    CHECK_NEAR(cy_ldata_extra(&out, "notchupper")[0], 6 + 1.58 * 5 / sqrt(11.0), 1e-14);
    CHECK_NEAR(cy_ldata_extra(&out, "notchlower")[0], 6 - 1.58 * 5 / sqrt(11.0), 1e-14);
    cy_ldata_free(&in);
    cy_ldata_free(&out);

    /* two discrete x positions, coef = 0.5 makes more outliers */
    double x2[8] = { 1, 1, 1, 1, 2, 2, 2, 2 }, y2[8] = { 1, 2, 3, 10, 5, 6, 7, 8 };
    int g2[8] = { 0, 0, 0, 0, 1, 1, 1, 1 };
    make_xy(&in, x2, y2, g2, 8, 2);
    l = layer_with(CY_LAYER_ARGS(.coef = 0.5));
    REQUIRE(CY_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 2);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[1], 2, 0);
    CHECK(out.aes[CY_A_X].mapped_discrete);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_LOWER)[0], 1.75, 1e-15); /* 1, 2, 3, 10 */
    CHECK_NEAR(cy_ldata_num(&out, CY_A_UPPER)[0], 4.75, 1e-15);
    CHECK_EQ_INT(out.noutl[0], 1);                              /* 10 > 4.75 + 1.5 */
    CHECK_NEAR(cy_ldata_num(&out, CY_A_YMAX)[0], 4.75, 1e-15);  /* range includes upper */
    CHECK_EQ_INT(out.noutl[1], 0);
    CHECK_NEAR(cy_ldata_extra(&out, "width")[1], 0.75, 0);      /* resolution 1 (discrete) */
    CHECK_EQ_INT(out.group[1], 1);
    cy_ldata_free(&in);
    cy_ldata_free(&out);

    /* errors */
    make_x(&in, (const double[]){ 1, 2 }, 2);
    l = layer_with(CY_LAYER_ARGS());
    CHECK(CY_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK_STR_EQ(err, "stat_boxplot() requires a continuous y aesthetic");
    cy_ldata_free(&in);
    CHECK(cy_stat_find("boxplot") == &CY_STAT_BOXPLOT);
}

static void test_stat_density(void)
{
    /* R: bw.nrd0(mtcars$mpg) = 0.9 * min(sd, IQR / 1.34) * 32^-0.2, printed
     * by density(mtcars$mpg) as 2.477 */
    DataFrame *cars = mtcars->$$;
    int nm = cy_df_nrow(cars);
    const double *v = cy_df_num(cars, cy_df_find(cars, "mpg"));
    double bw = cy_bw_nrd0(v, nm);
    CHECK_NEAR(bw, 0.9 * (7.375 / 1.34) * 0.5, 1e-12);
    CHECK_NEAR(bw, 2.477, 5e-4);
    CHECK_NEAR(cy_bw_nrd(v, nm), 1.06 * (7.375 / 1.34) * 0.5, 1e-12);
    CHECK_NEAR(cy_bw_nrd0((const double[]){ 3, 3, 3 }, 3), 0.9 * 3 * pow(3.0, -0.2), 1e-12); /* sd 0 */
    CHECK(cy_bw_nrd0((const double[]){ 1 }, 1) != cy_bw_nrd0((const double[]){ 1 }, 1));     /* NaN */

    /* density(): close to the exact kernel sum, integrates to ~1 */
    double ox[512], oy[512];
    REQUIRE(cy_density(v, NULL, nm, bw, CY_KERNEL_GAUSSIAN, 512, 5, 40, ox, oy) == 0);
    CHECK_NEAR(ox[0], 5, 0);
    CHECK_NEAR(ox[511], 40, 0);
    double integral = 0, maxerr = 0;
    for (int i = 0; i < 512; i++) {
        double exact = 0;
        for (int j = 0; j < nm; j++) {
            double z = (ox[i] - v[j]) / bw;
            exact += exp(-0.5 * z * z) / (bw * sqrt(2 * 3.14159265358979323846)) / nm;
        }
        if (fabs(oy[i] - exact) > maxerr) maxerr = fabs(oy[i] - exact);
        if (i > 0) integral += 0.5 * (oy[i] + oy[i - 1]) * (ox[i] - ox[i - 1]);
    }
    CHECK(maxerr < 2e-4);           /* binning error only (peak ~0.07) */
    CHECK_NEAR(integral, 1, 2e-3);  /* tails beyond [5, 40] are tiny */
    /* other kernels keep unit mass */
    cy_kernel k;
    REQUIRE(cy_kernel_parse("epanechnikov", &k) == 0);
    CHECK(k == CY_KERNEL_EPANECHNIKOV);
    REQUIRE(cy_kernel_parse("rect", &k) == 0);
    CHECK(k == CY_KERNEL_RECTANGULAR);
    CHECK(cy_kernel_parse("bogus", &k) == -1);
    for (int kk = 0; kk <= CY_KERNEL_OPTCOSINE; kk++) {
        REQUIRE(cy_density(v, NULL, nm, bw, (cy_kernel)kk, 512, 0, 45, ox, oy) == 0);
        double s = 0;
        for (int i = 1; i < 512; i++) s += 0.5 * (oy[i] + oy[i - 1]) * (ox[i] - ox[i - 1]);
        /* the rectangular kernel's hard edges fall between grid points:
         * up to about dx / width of its mass is lost, as in R */
        CHECK_NEAR(s, 1, kk == CY_KERNEL_RECTANGULAR ? 1.5e-2 : 3e-3);
    }

    /* the stat: 512 rows over the x scale, computed variables */
    char err[200];
    cy_ldata in, out;
    cy_stat_ctx ctx = { .x_range = { 10, 34 } };
    make_x(&in, v, nm);
    cy_layer l = layer_with(CY_LAYER_ARGS());
    REQUIRE(CY_STAT_DENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 512);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 10, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[511], 34, 0);
    const double *dens = cy_ldata_extra(&out, "density"), *cnt = cy_ldata_extra(&out, "count");
    const double *sc = cy_ldata_extra(&out, "scaled");
    REQUIRE(dens && cnt && sc);
    CHECK_NEAR(cnt[100], dens[100] * 32, 1e-12);
    double mx = 0;
    for (int i = 0; i < 512; i++) mx = fmax(mx, sc[i]);
    CHECK_NEAR(mx, 1, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "n")[0], 32, 0);
    cy_ldata_free(&out);

    /* trim = 1: the data range; n and adjust */
    l = layer_with(CY_LAYER_ARGS(.trim = 1, .n = 64, .adjust = 2));
    REQUIRE(CY_STAT_DENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 64);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 10.4, 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[63], 33.9, 1e-12);
    cy_ldata_free(&out);

    /* bounds: reflected mass stays inside [10.4, 35] */
    l = layer_with(CY_LAYER_ARGS(.bounds = { 10.4, 35 }));
    REQUIRE(CY_STAT_DENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 10.4, 1e-12);
    double s = 0;
    const double *bx = cy_ldata_num(&out, CY_A_X), *by = cy_ldata_extra(&out, "density");
    for (int i = 1; i < out.n; i++) s += 0.5 * (by[i] + by[i - 1]) * (bx[i] - bx[i - 1]);
    CHECK(s > 0.95 && s < 1.01); /* range ends at 34 (the scale), so a little is cut */
    cy_ldata_free(&out);

    /* errors and small groups */
    l = layer_with(CY_LAYER_ARGS(.kernel = "nope"));
    CHECK(CY_STAT_DENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK_STR_EQ(err, "stat_density(): unknown kernel \"nope\"");
    cy_ldata_free(&in);
    make_x(&in, (const double[]){ 5 }, 1);
    l = layer_with(CY_LAYER_ARGS());
    REQUIRE(CY_STAT_DENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 0); /* fewer than two points: dropped */
    cy_ldata_free(&in);
    cy_ldata_free(&out);
    df_free(cars);
}

static void test_stat_ydensity(void)
{
    char err[200];
    cy_ldata in, out;
    cy_stat_ctx ctx = { .x_range = { 0, 0 } };
    /* group 0 at x = 1: 6 values; group 1 at x = 2: 3 values */
    double x[9] = { 1, 1, 1, 1, 1, 1, 2, 2, 2 }, y[9] = { 1, 2, 2, 3, 4, 6, 10, 11, 13 };
    int g[9] = { 0, 0, 0, 0, 0, 0, 1, 1, 1 };
    make_xy(&in, x, y, g, 9, 2);
    cy_layer l = layer_with(CY_LAYER_ARGS());
    REQUIRE(CY_STAT_YDENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 1024);
    const double *oy = cy_ldata_num(&out, CY_A_Y), *ox = cy_ldata_num(&out, CY_A_X);
    /* trim (the default): each violin spans its group's range */
    CHECK_NEAR(oy[0], 1, 0);
    CHECK_NEAR(oy[511], 6, 0);
    CHECK_NEAR(oy[512], 10, 0);
    CHECK_NEAR(ox[0], 1, 0);
    CHECK_NEAR(ox[600], 2, 0);
    CHECK(out.aes[CY_A_X].mapped_discrete);
    const double *vw = cy_ldata_extra(&out, "violinwidth"), *dens = cy_ldata_extra(&out, "density");
    const double *wd = cy_ldata_extra(&out, "width");
    REQUIRE(vw && dens && wd);
    double maxvw = 0, maxd = 0, max0 = 0, max1 = 0;
    for (int i = 0; i < 1024; i++) {
        maxvw = fmax(maxvw, vw[i]);
        maxd = fmax(maxd, dens[i]);
        if (i < 512) max0 = fmax(max0, vw[i]);
        else max1 = fmax(max1, vw[i]);
    }
    CHECK_NEAR(maxvw, 1, 0);              /* scale = "area": density / max over the panel */
    CHECK_NEAR(vw[700], dens[700] / maxd, 1e-15);
    CHECK(wd[0] != wd[0]);                /* one x per group: width left to the geom */
    CHECK_NEAR(cy_ldata_extra(&out, "n")[0], 6, 0);
    cy_ldata_free(&out);

    /* scale = "count": also proportional to n; "width": each max is 1 */
    l = layer_with(CY_LAYER_ARGS(.scale = "count"));
    REQUIRE(CY_STAT_YDENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    vw = cy_ldata_extra(&out, "violinwidth");
    dens = cy_ldata_extra(&out, "density");
    maxd = 0;
    for (int i = 0; i < 1024; i++) maxd = fmax(maxd, dens[i]);
    CHECK_NEAR(vw[700], dens[700] / maxd * 3 / 6, 1e-15);
    cy_ldata_free(&out);
    l = layer_with(CY_LAYER_ARGS(.scale = "width"));
    REQUIRE(CY_STAT_YDENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    vw = cy_ldata_extra(&out, "violinwidth");
    max0 = max1 = 0;
    for (int i = 0; i < 1024; i++) {
        if (i < 512) max0 = fmax(max0, vw[i]);
        else max1 = fmax(max1, vw[i]);
    }
    CHECK_NEAR(max0, 1, 0);
    CHECK_NEAR(max1, 1, 0);
    cy_ldata_free(&out);

    /* trim = 0: three (un-adjusted) bandwidths beyond the range */
    l = layer_with(CY_LAYER_ARGS(.trim = 0, .adjust = 2));
    REQUIRE(CY_STAT_YDENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    double bw0 = cy_bw_nrd0((const double[]){ 1, 2, 2, 3, 4, 6 }, 6);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[0], 1 - 3 * bw0, 1e-12);
    cy_ldata_free(&out);

    /* errors */
    l = layer_with(CY_LAYER_ARGS(.scale = "big"));
    CHECK(CY_STAT_YDENSITY.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK_STR_EQ(err, "stat_ydensity(.scale): scale must be \"area\", \"count\" or \"width\"");
    cy_ldata_free(&in);
    CHECK(cy_stat_find("ydensity") == &CY_STAT_YDENSITY);
}

static void test_stat_smooth(void)
{
    /* R: qt() and pt() */
    CHECK_NEAR(cy_qt_dist(0.975, 30), 2.042272456301238, 1e-10);
    CHECK_NEAR(cy_qt_dist(0.975, 10), 2.228138851986274, 1e-10);
    CHECK_NEAR(cy_qt_dist(0.995, 5), 4.032142983557536, 1e-10);
    CHECK_NEAR(cy_qt_dist(0.9, 1), 3.077683537175253, 1e-10);
    CHECK_NEAR(cy_qt_dist(0.025, 30), -2.042272456301238, 1e-10);
    CHECK_NEAR(cy_pt_dist(0, 7), 0.5, 1e-15);

    /* R: lm(mpg ~ wt, mtcars): 37.2851262 - 5.3444716 wt, sigma 3.045882 */
    DataFrame *cars = mtcars->$$;
    int n = cy_df_nrow(cars);
    const double *wt = cy_df_num(cars, cy_df_find(cars, "wt"));
    const double *v = cy_df_num(cars, cy_df_find(cars, "mpg"));
    double w[32], xs[3] = { 0, 1, 3.21725 }, fit[3], se[3];
    for (int i = 0; i < n; i++) w[i] = 1;
    CHECK_EQ_INT(cy_lm_poly(wt, v, w, n, 1, xs, 3, fit, se), 30);
    CHECK_NEAR(fit[0], 37.2851262, 1e-6);
    CHECK_NEAR(fit[1] - fit[0], -5.3444716, 1e-6);
    CHECK_NEAR(fit[2], 20.090625, 1e-9);        /* at mean(wt): mean(mpg) */
    CHECK_NEAR(se[2], 3.045882 / sqrt(32.0), 1e-6);
    /* R: lm(mpg ~ poly(wt, 2)) = 49.9308 - 13.3803 wt + 1.1711 wt^2 */
    CHECK_EQ_INT(cy_lm_poly(wt, v, w, n, 2, xs, 3, fit, NULL), 29);
    CHECK_NEAR(fit[0], 49.9308, 1e-3);
    CHECK_NEAR(fit[1], 49.9308 - 13.3803 + 1.1711, 2e-3);
    /* too few points for the degree */
    CHECK(cy_lm_poly(wt, v, w, 2, 2, xs, 3, fit, NULL) == -1);

    /* the stat: 80 points over the data range, band from qt */
    char err[200];
    cy_ldata in, out;
    cy_stat_ctx ctx = { .x_range = { 1, 6 } };
    memset(&in, 0, sizeof in);
    in.n = n;
    double *ix = cy_ldata_set_num(&in, CY_A_X), *iy = cy_ldata_set_num(&in, CY_A_Y);
    for (int i = 0; i < n; i++) ix[i] = wt[i], iy[i] = v[i];
    cy_ldata_add_group(&in);
    cy_layer l = layer_with(CY_LAYER_ARGS(.method = "lm"));
    REQUIRE(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 80);
    const double *ox = cy_ldata_num(&out, CY_A_X), *oy = cy_ldata_num(&out, CY_A_Y);
    const double *lo = cy_ldata_num(&out, CY_A_YMIN), *hi = cy_ldata_num(&out, CY_A_YMAX);
    const double *ose = cy_ldata_extra(&out, "se");
    REQUIRE(ox && oy && lo && hi && ose);
    CHECK_NEAR(ox[0], 1.513, 1e-12);
    CHECK_NEAR(ox[79], 5.424, 1e-12);
    CHECK_NEAR(hi[40] - oy[40], 2.042272456301238 * ose[40], 1e-9);
    CHECK_NEAR(oy[0], 37.2851262 - 5.3444716 * 1.513, 1e-6);
    cy_ldata_free(&out);
    /* se = 0, fullrange, n */
    l = layer_with(CY_LAYER_ARGS(.method = "lm", .se = 0, .fullrange = 1, .n = 11));
    REQUIRE(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 11);
    CHECK(!cy_ldata_has(&out, CY_A_YMIN));
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[10], 6, 0);
    cy_ldata_free(&out);
    /* loess: a local quadratic reproduces a quadratic exactly (se 0) */
    double qx[30], qy[30], qw[30], qfit[5], qse[5], qdf = 0;
    double qgrid[5] = { 0, 1.3, 2.9, 4.4, 5.8 };
    for (int i = 0; i < 30; i++) qx[i] = i * 0.2, qy[i] = 1 + 2 * qx[i] - 0.5 * qx[i] * qx[i], qw[i] = 1;
    REQUIRE(cy_loess(qx, qy, qw, 30, 0.75, 2, qgrid, 5, qfit, qse, &qdf) == 0);
    for (int k = 0; k < 5; k++) {
        CHECK_NEAR(qfit[k], 1 + 2 * qgrid[k] - 0.5 * qgrid[k] * qgrid[k], 1e-9);
        CHECK_NEAR(qse[k], 0, 1e-6);
    }
    CHECK(qdf > 3 && qdf < 30);
    /* R 4.6.2: predict(loess(y ~ x, ...), data.frame(x = at), se = TRUE)
     * with the default interpolation and approximate statistics */
    {
        static const struct {
            double span;
            int degree, nat;
            double at[5], fit[5], se[5], df;
        } ref[] = {
            { 0.75, 2, 5, /* mtcars wt -> mpg */
              { 1.6, 2.5, 3.3, 4.2, 5.3 },
              { 31.38066827549569, 22.979005135458706, 18.908454541437695, 14.629513009794735,
                11.937718192909518 },
              { 1.584567140520182, 1.0519120634926264, 0.81736109733320061, 1.6773763432875672,
                1.4924779057589002 },
              26.329762750271172 },
            { 0.5, 1, 3, /* mtcars, degree 1, span 0.5 */
              { 1.6, 3.3, 5.3 },
              { 31.706484602934033, 19.197161310567171, 11.986322159397195 },
              { 1.3904047902443979, 0.77466268490982171, 1.4692562959587667 },
              26.029883607768586 },
        };
        for (size_t r = 0; r < sizeof ref / sizeof *ref; r++) {
            double f[5], s[5], d = 0;
            REQUIRE(cy_loess(wt, v, w, n, ref[r].span, ref[r].degree, ref[r].at, ref[r].nat, f, s, &d) == 0);
            for (int k = 0; k < ref[r].nat; k++) {
                CHECK_NEAR(f[k], ref[r].fit[k], 1e-10);
                CHECK_NEAR(s[k], ref[r].se[k], 1e-10);
            }
            CHECK_NEAR(d, ref[r].df, 1e-9);
        }
        /* mpg displ -> hwy: heavy ties (234 points, 35 distinct x) */
        DataFrame *m = mpg->$$;
        const double *dx = cy_df_num(m, cy_df_find(m, "displ")), *hy = cy_df_num(m, cy_df_find(m, "hwy"));
        double at[4] = { 1.8, 3, 4.5, 6.5 }, f[4], s[4], d = 0;
        const double rf[4] = { 31.428964781948522, 24.224031335711306, 18.019563360477033, 21.081208249208707 };
        const double rs[4] = { 0.54625368576871136, 0.43228728301130548, 0.42091520053300097, 1.235402994311886 };
        REQUIRE(cy_loess(dx, hy, NULL, 234, 0.75, 2, at, 4, f, s, &d) == 0);
        for (int k = 0; k < 4; k++) {
            CHECK_NEAR(f[k], rf[k], 1e-10);
            CHECK_NEAR(s[k], rs[k], 1e-10);
        }
        CHECK_NEAR(d, 228.92275689995677, 1e-9);
        /* outside the data range: NA, as predict.loess */
        double out_at[2] = { 1.5, 7.5 };
        REQUIRE(cy_loess(dx, hy, NULL, 234, 0.75, 2, out_at, 2, f, s, &d) == 0);
        CHECK(f[0] != f[0] && f[1] != f[1] && s[0] != s[0]);
        df_free(m);
    }
    /* on mtcars: a band from qt(0.975, df) * se, df between 3 and n */
    l = layer_with(CY_LAYER_ARGS(.method = "loess"));
    REQUIRE(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 80);
    double lfit[1], lse[1], ldf = 0, at[1] = { cy_ldata_num(&out, CY_A_X)[40] };
    REQUIRE(cy_loess(wt, v, w, n, 0.75, 2, at, 1, lfit, lse, &ldf) == 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[40], lfit[0], 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_YMAX)[40] - lfit[0], cy_qt_dist(0.975, ldf) * lse[0], 1e-9);
    CHECK(ldf > 3 && ldf < 32);
    cy_ldata_free(&out);
    l = layer_with(CY_LAYER_ARGS(.method = "loess", .formula = "y ~ poly(x, 2)"));
    CHECK(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    /* the automatic method is loess below 1000 points */
    l = layer_with(CY_LAYER_ARGS());
    REQUIRE(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[40], lfit[0], 1e-12);
    cy_ldata_free(&out);

    /* errors */
    l = layer_with(CY_LAYER_ARGS(.method = "lm", .formula = "y ~ log(x)"));
    CHECK(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK(strstr(err, "unsupported formula \"y ~ log(x)\"") != NULL);
    l = layer_with(CY_LAYER_ARGS(.method = "glm"));
    CHECK(CY_STAT_SMOOTH.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK(strstr(err, "method \"glm\" is not available") != NULL);
    cy_ldata_free(&in);
    df_free(cars);
}

static void test_stat_contour(void)
{
    /* pretty() as in R */
    double b[64];
    int n = cy_pretty(0, 1, 10, b, 64);
    CHECK(n == 11);
    CHECK_NEAR(b[3], 0.3, 1e-15);
    CHECK_NEAR(b[10], 1, 0);
    n = cy_pretty(0.002, 0.037, 10, b, 64); /* 0.000 0.005 ... 0.040 */
    CHECK(n == 9);
    CHECK_NEAR(b[0], 0, 0);
    CHECK_NEAR(b[1], 0.005, 1e-15);
    CHECK_NEAR(b[8], 0.04, 1e-15);
    n = cy_pretty(-3.7, 12.2, 10, b, 64); /* -4 -2 ... 14 */
    CHECK(n == 10);
    CHECK_NEAR(b[0], -4, 0);
    CHECK_NEAR(b[9], 14, 0);
    n = cy_pretty(94.3, 96.9, 10, b, 64); /* 94.2 94.4 ... 97.0 */
    CHECK(n == 15);
    CHECK_NEAR(b[0], 94.2, 1e-12);
    CHECK_NEAR(b[14], 97, 1e-12);

    /* contour_breaks(): bins and binwidth */
    /* (bins - 1) intervals give one break too few: bins intervals of 1.98 */
    n = cy_contour_breaks((const double[]){ 0.3, 9.7 }, 5, NAN, b, 64);
    CHECK(n == 6);
    CHECK_NEAR(b[0], 0, 1e-12);
    CHECK_NEAR(b[1], 1.98, 1e-12);
    CHECK_NEAR(b[5], 9.9, 1e-12);
    n = cy_contour_breaks((const double[]){ 0.3, 9.7 }, NAN, 2, b, 64); /* 0 2 4 6 8 10 */
    CHECK(n == 6);
    CHECK_NEAR(b[5], 10, 0);
    n = cy_contour_breaks((const double[]){ 0.3, 9.7 }, 1, NAN, b, 64);
    CHECK(n == 2);
    CHECK_NEAR(b[1], 9.9, 1e-12);

    /* isolines: a closed loop around a peak (first point repeated) */
    double g3[3] = { 0, 1, 2 };
    double peak[9] = { 0, 0, 0, 0, 2, 0, 0, 0, 0 };
    cy_isoline *lines = NULL;
    REQUIRE(cy_isolines(g3, 3, g3, 3, peak, 1, &lines) == 1);
    CHECK(lines[0].n == 5);
    CHECK_NEAR(lines[0].x[0], lines[0].x[4], 0);
    CHECK_NEAR(lines[0].y[0], lines[0].y[4], 0);
    for (int i = 0; i < 4; i++)
        CHECK_NEAR(fabs(lines[0].x[i] - 1) + fabs(lines[0].y[i] - 1), 0.5, 1e-15);
    free(lines[0].x), free(lines[0].y), free(lines);
    /* an open line across the grid, through a missing cell's neighbours */
    double ramp[6] = { 0, 1, 2, 0, 1, 2 }; /* z = x on a 3 x 2 grid */
    REQUIRE(cy_isolines(g3, 3, g3, 2, ramp, 0.5, &lines) == 1);
    CHECK(lines[0].n == 2);
    CHECK_NEAR(lines[0].x[0], 0.5, 0);
    CHECK_NEAR(lines[0].x[1], 0.5, 0);
    free(lines[0].x), free(lines[0].y), free(lines);
    ramp[2] = NAN; /* the right cell is skipped */
    CHECK(cy_isolines(g3, 3, g3, 2, ramp, 1.5, &lines) == 0);
    /* saddle: the centre value decides which corners connect */
    double sad[4] = { 1, 0, 0, 1 }; /* z00 z10 / z01 z11 */
    REQUIRE(cy_isolines(g3, 2, g3, 2, sad, 0.5, &lines) == 2);
    /* centre 0.5 >= level: the high corners join, cutting off (1,0) and (0,1) */
    for (int k = 0; k < 2; k++) {
        double cx = 0.5 * (lines[k].x[0] + lines[k].x[1]), cy = 0.5 * (lines[k].y[0] + lines[k].y[1]);
        CHECK(fabs(cx - cy) > 0.4); /* near (1,0) or (0,1), not on the diagonal */
        free(lines[k].x), free(lines[k].y);
    }
    free(lines);

    /* the stat: one group per line, level and nlevel columns */
    cy_ldata in, out;
    memset(&in, 0, sizeof in);
    in.n = 9;
    double *x = cy_ldata_set_num(&in, CY_A_X), *y = cy_ldata_set_num(&in, CY_A_Y);
    double *z = cy_ldata_set_num(&in, CY_A_Z);
    for (int i = 0; i < 9; i++) x[i] = i % 3, y[i] = i / 3, z[i] = peak[i];
    in.group = calloc(9, sizeof(int));
    in.ngroups = 1;
    in.no_group = 1;
    char err[128];
    cy_stat_ctx ctx = { .z_range = { 0, 2 } };
    cy_layer l = layer_with(CY_LAYER_ARGS(.breaks = cy_c(0.5, 1, 1.5, 5)));
    REQUIRE(CY_STAT_CONTOUR.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK(out.n == 15); /* three loops of 5 points; none at 5 */
    CHECK(out.ngroups == 3);
    CHECK(out.group[0] == 0 && out.group[5] == 1 && out.group[14] == 2);
    CHECK_NEAR(cy_ldata_extra(&out, "level")[5], 1, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "nlevel")[0], 0.5 / 1.5, 1e-15);
    cy_ldata_free(&out);
    /* default breaks: pretty(z_range, 10) = 0, 0.2, ..., 2 */
    l = layer_with(CY_LAYER_ARGS());
    REQUIRE(CY_STAT_CONTOUR.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    /* 0.2 ... 1.8, and 2 shrunk to the peak point (z >= level is high, as
     * in isoband); 0 has no crossing */
    CHECK(out.ngroups == 10);
    cy_ldata_free(&out);
    cy_ldata_free(&in);
    /* z is required */
    make_xy(&in, (const double[]){ 1, 2 }, (const double[]){ 1, 2 }, NULL, 2, 1);
    CHECK(CY_STAT_CONTOUR.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK(strstr(err, "requires the z aesthetic") != NULL);
    cy_ldata_free(&in);
}

static double dnorm_ref(double u) { return exp(-0.5 * u * u) / sqrt(2 * 3.14159265358979323846); }

static void test_stat_density_2d(void)
{
    /* kde2d against its formula: sum_k phi(.)phi(.) / (n hx hy), h / 4 */
    double x[3] = { 1, 2, 3 }, y[3] = { 1, 3, 2 }, gx[3], gy[3], z[9];
    REQUIRE(cy_kde2d(x, y, 3, (const double[]){ 1, 2 }, 3, 3, (const double[]){ 1, 3, 1, 3 }, gx, gy, z) == 0);
    CHECK_NEAR(gx[1], 2, 0);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            double s = 0;
            for (int k = 0; k < 3; k++) s += dnorm_ref((gx[i] - x[k]) / 0.25) * dnorm_ref((gy[j] - y[k]) / 0.5);
            CHECK_NEAR(z[j * 3 + i], s / (3 * 0.25 * 0.5), 1e-15);
        }

    /* the stat on mtcars (wt, mpg) */
    DataFrame *cars = mtcars->$$;
    cy_ldata in, out;
    make_xy(&in, cy_df_num(cars, cy_df_find(cars, "wt")), cy_df_num(cars, cy_df_find(cars, "mpg")), NULL, 32, 1);
    in.aes[CY_A_X].mapped_discrete = 0;
    /* MASS::bandwidth.nrd(mtcars$wt) = 4 * 1.06 * (IQR / 1.34) * 32^-0.2 */
    CHECK_NEAR(4 * cy_bw_nrd(cy_df_num(cars, cy_df_find(cars, "wt")), 32), 4 * 1.06 * (3.61 - 2.58125) / 1.34 * 0.5, 1e-12);
    char err[160];
    /* contour = 0: the grid; wide limits hold (nearly) all the mass */
    cy_stat_ctx ctx = { .x_range = { -5, 12 }, .y_range = { -20, 60 } };
    cy_layer l = layer_with(CY_LAYER_ARGS(.contour = 0, .n = 120));
    REQUIRE(CY_STAT_DENSITY_2D.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 120 * 120);
    const double *d = cy_ldata_extra(&out, "density");
    double mass = 0, dmax = 0;
    for (int k = 0; k < out.n; k++) mass += d[k], dmax = fmax(dmax, d[k]);
    mass *= (17.0 / 119) * (80.0 / 119);
    CHECK_NEAR(mass, 1, 2e-3);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[1] - cy_ldata_num(&out, CY_A_X)[0], 17.0 / 119, 1e-12);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[120], -20 + 80.0 / 119, 1e-12); /* x varies fastest */
    CHECK_NEAR(cy_ldata_extra(&out, "count")[5000], 32 * d[5000], 1e-15);
    CHECK_NEAR(cy_ldata_extra(&out, "ndensity")[5000], d[5000] / dmax, 1e-15);
    /* finish: contours, one group per line, levels from pretty(range) */
    cy_ldata *panels[1] = { &out };
    l.params.contour = 1;
    REQUIRE(CY_STAT_DENSITY_2D.finish(&l, panels, 1, err, sizeof err) == 0);
    CHECK(out.n > 0 && out.ngroups >= 3);
    CHECK(cy_ldata_extra(&out, "level") != NULL);
    cy_ldata_free(&out);

    /* errors: bad contour_var, zero bandwidth */
    l = layer_with(CY_LAYER_ARGS(.contour_var = "level"));
    CHECK(CY_STAT_DENSITY_2D.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK(strstr(err, "contour_var") != NULL);
    cy_ldata_free(&in);
    make_xy(&in, (const double[]){ 1, 1, 1 }, (const double[]){ 1, 2, 3 }, NULL, 3, 1);
    l = layer_with(CY_LAYER_ARGS());
    CHECK(CY_STAT_DENSITY_2D.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK(strstr(err, "bandwidth") != NULL);
    cy_ldata_free(&in);
    df_free(cars);
}

static void test_stat_bin_2d_hex(void)
{
    char err[160];
    cy_ldata in, out;
    /* bin_2d: range [0, 10] / 10 bins: breaks 0..10 (the bin past 10 is
     * dropped), right-closed with the lowest included */
    double x[6] = { 0, 1, 1.5, 10, 10, 4 }, y[6] = { 0, 0, 0, 0, 10, 4 };
    make_xy(&in, x, y, NULL, 6, 1);
    in.aes[CY_A_X].mapped_discrete = 0;
    cy_stat_ctx ctx = { .x_range = { 0, 10 }, .y_range = { 0, 10 } };
    cy_layer l = layer_with(CY_LAYER_ARGS(.bins = 10));
    REQUIRE(CY_STAT_BIN_2D.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    /* rows: y bin 1 (x bins 1, 2, 10), y bin 4 (x bin 4), y bin 10 (x bin 10) */
    REQUIRE(out.n == 5);
    const double *cnt = cy_ldata_extra(&out, "count");
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[0], 0.5, 1e-6);
    CHECK_NEAR(cnt[0], 2, 0); /* 0 and 1 */
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[1], 1.5, 1e-6);
    CHECK_NEAR(cnt[1], 1, 0);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_X)[2], 9.5, 1e-6);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[3], 3.5, 1e-6);
    CHECK_NEAR(cy_ldata_num(&out, CY_A_Y)[4], 9.5, 1e-6);
    CHECK_NEAR(cy_ldata_extra(&out, "width")[0], 1, 1e-6);
    CHECK_NEAR(cy_ldata_extra(&out, "density")[0], 2.0 / 6, 1e-15);
    CHECK_NEAR(cy_ldata_extra(&out, "ncount")[1], 0.5, 1e-15);
    cy_ldata_free(&out);
    /* binwidth, weights */
    double wt[6] = { 1, 2, 3, 4, 5, 6 };
    double *w = cy_ldata_set_num(&in, CY_A_WEIGHT);
    memcpy(w, wt, sizeof wt);
    l = layer_with(CY_LAYER_ARGS(.binwidth = 5));
    REQUIRE(CY_STAT_BIN_2D.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 3); /* x bins (0,5], (5,10]; y bins (0,5], (5,10] */
    CHECK_NEAR(cy_ldata_extra(&out, "count")[0], 1 + 2 + 3 + 6, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "count")[1], 4, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "count")[2], 5, 0);
    cy_ldata_free(&out);
    cy_ldata_free(&in);

    /* hexbin: points on lattice centres; rows sqrt(3)/2 apart, odd rows
     * shifted half a cell */
    double hx[5] = { 0, 2, 0.5, 1.5, 2 }, hy[5] = { 0, 0, 0.8660254, 0.8660254, 2 };
    double *ox, *oy, *val;
    int m = cy_hexbin(hx, hy, NULL, 5, (const double[]){ 1, 1 }, &ox, &oy, &val);
    REQUIRE(m == 5);
    double sum = 0;
    for (int k = 0; k < m; k++) sum += val[k];
    CHECK_NEAR(sum, 5, 0);
    /* cells in lattice order: row 0 (x 0, 2), row 1 (x 0.5, 1.5), row 2 */
    CHECK_NEAR(ox[0], 0, 2e-6);
    CHECK_NEAR(oy[0], 0, 2e-6);
    CHECK_NEAR(ox[1], 2, 2e-6);
    CHECK_NEAR(ox[2], 0.5, 2e-6);
    CHECK_NEAR(oy[2], sqrt(3.0) / 2, 1e-5);
    CHECK_NEAR(ox[4], 2, 2e-6);
    CHECK_NEAR(oy[4], sqrt(3.0), 1e-5); /* (2, 2) falls in the row-2 cell */
    free(ox), free(oy), free(val);
    /* the stat: width / height from the scale dimensions / bins */
    make_xy(&in, hx, hy, NULL, 5, 1);
    in.aes[CY_A_X].mapped_discrete = 0;
    ctx = (cy_stat_ctx){ .x_range = { 0, 2 }, .y_range = { 0, 2 } };
    l = layer_with(CY_LAYER_ARGS(.bins = 2));
    REQUIRE(CY_STAT_BIN_HEX.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK(out.n == 5);
    CHECK_NEAR(cy_ldata_extra(&out, "width")[0], 1, 0);
    CHECK_NEAR(cy_ldata_extra(&out, "ndensity")[0], 1, 0);
    cy_ldata_free(&out);
    cy_ldata_free(&in);
}

TEST_MAIN(TEST_CASE(test_stat_count),
          TEST_CASE(test_stat_bin_2d_hex),
          TEST_CASE(test_stat_density_2d),
          TEST_CASE(test_stat_contour),
          TEST_CASE(test_stat_smooth),
          TEST_CASE(test_stat_ydensity),
          TEST_CASE(test_stat_density),
          TEST_CASE(test_stat_boxplot),
          TEST_CASE(test_stat_bin),
          TEST_CASE(test_stat_identity_and_align))
