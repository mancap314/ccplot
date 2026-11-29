/* SPDX-License-Identifier: MIT */
#include "grammar/ldata.h"
#include "stat/stat.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Layer data from a numeric x (and optional discrete group via codes). */
static void make_x(cc_ldata *d, const double *x, int n)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *v = cc_ldata_set_num(d, CC_A_X);
    for (int i = 0; i < n; i++) v[i] = x[i];
    cc_ldata_add_group(d);
}

static cc_layer layer_with(CcLayerArgs a)
{
    cc_layer l;
    memset(&l, 0, sizeof l);
    l.params = a;
    return l;
}

/* mpg$class mapped to discrete positions 1..7 (as the build will do). */
static void mpg_class_positions(cc_ldata *d, const char *fill)
{
    char err[200];
    Plot *p = ccplot(mpg, aes("class", .fill = fill))->$$;
    cc_layer l = layer_with(CC_LAYER_ARGS());
    REQUIRE(cc_layer_compute_aesthetics(p->impl_, &l, d, err, sizeof err) == 0);
    cc_vec *x = &d->aes[CC_A_X];
    cc_vec num;
    cc_vec_new_num(&num, d->n);
    for (int i = 0; i < d->n; i++) num.num[i] = x->code[i] + 1;
    num.mapped_discrete = 1;
    cc_vec_free(x);
    *x = num;
    ccplot_free(p);
}

static void test_stat_count(void)
{
    char err[200];
    cc_ldata in, out;
    cc_stat_ctx ctx = { { 0, 0 }, NULL, 0, 0, 0 };
    cc_layer l = layer_with(CC_LAYER_ARGS());

    mpg_class_positions(&in, NULL); /* no fill: x is the only discrete aes */
    CHECK_EQ_INT(in.ngroups, 7);    /* x itself is discrete -> groups by x */
    REQUIRE(CC_STAT_COUNT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 7);
    double expect[7] = { 5, 47, 41, 11, 33, 35, 62 }; /* table(mpg$class) */
    const double *cnt = cc_ldata_extra(&out, "count"), *prop = cc_ldata_extra(&out, "prop");
    for (int k = 0; k < 7; k++) {
        CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[k], k + 1, 0);
        CHECK_NEAR(cnt[k], expect[k], 0);
        CHECK_NEAR(prop[k], 1.0, 0); /* one x per group */
    }
    CHECK(out.aes[CC_A_X].mapped_discrete);
    CHECK_STR_EQ(CC_STAT_COUNT.default_y, "count");
    cc_ldata_free(&in);
    cc_ldata_free(&out);

    /* fill = drv: counts per (class, drv); constant fill is carried along */
    mpg_class_positions(&in, "drv");
    REQUIRE(CC_STAT_COUNT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    double compact_4wd = -1, suv_r = -1;
    for (int i = 0; i < out.n; i++) {
        const char *drv = cc_vec_label(&out.aes[CC_A_FILL], i);
        double x = cc_ldata_num(&out, CC_A_X)[i];
        if (x == 2 && strcmp(drv, "4") == 0) compact_4wd = cc_ldata_extra(&out, "count")[i];
        if (x == 7 && strcmp(drv, "r") == 0) suv_r = cc_ldata_extra(&out, "count")[i];
    }
    CHECK_NEAR(compact_4wd, 12, 0); /* table(mpg$class, mpg$drv) */
    CHECK_NEAR(suv_r, 11, 0);
    cc_ldata_free(&in);
    cc_ldata_free(&out);
}

static void test_stat_bin(void)
{
    char err[200];
    cc_ldata in, out;
    cc_layer l = layer_with(CC_LAYER_ARGS());

    /* x = 0..29, default 30 bins over the range: one integer per bin */
    double x[30];
    for (int i = 0; i < 30; i++) x[i] = i;
    make_x(&in, x, 30);
    cc_stat_ctx ctx = { { 0, 29 }, NULL, 0, 0, 0 };
    REQUIRE(CC_STAT_BIN.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 30);
    int ones = 1;
    for (int k = 0; k < 30; k++) ones &= cc_ldata_extra(&out, "count")[k] == 1;
    CHECK(ones);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_XMIN)[0], -0.5, 1e-12);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[29], 29, 1e-12);
    cc_ldata_free(&in);
    cc_ldata_free(&out);

    /* binwidth + boundary, right-closed. ggplot starts at
     * boundary + floor((min - boundary) / width) * width = 1, so the breaks
     * are 1..10: [1,2] (2,3] ... (9,10] */
    double y[8] = { 1, 1.5, 2, 2, 3, 3, 3, 10 };
    make_x(&in, y, 8);
    cc_stat_ctx c2 = { { 1, 10 }, NULL, 0, 0, 0 };
    cc_layer lw = layer_with(CC_LAYER_ARGS(.binwidth = 1, .boundary = 0));
    REQUIRE(CC_STAT_BIN.compute(&lw, &in, &out, &c2, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 9);
    const double *cnt = cc_ldata_extra(&out, "count");
    CHECK_NEAR(cnt[0], 4, 0); /* 1 (include.lowest), 1.5, 2, 2 */
    CHECK_NEAR(cnt[1], 3, 0); /* 3, 3, 3 */
    CHECK_NEAR(cnt[8], 1, 0); /* 10 */
    double integral = 0;
    for (int k = 0; k < out.n; k++) integral += cc_ldata_extra(&out, "density")[k] * cc_ldata_extra(&out, "width")[k];
    CHECK_NEAR(integral, 1, 1e-12);
    CHECK_NEAR(cc_ldata_extra(&out, "ncount")[0], 1, 0);
    CHECK_NEAR(cc_ldata_extra(&out, "ncount")[1], 0.75, 0);
    cc_ldata_free(&out);

    /* closed = "left": [1,2) [2,3) ... [9,10] */
    cc_layer ll = layer_with(CC_LAYER_ARGS(.binwidth = 1, .boundary = 0, .closed = "left"));
    REQUIRE(CC_STAT_BIN.compute(&ll, &in, &out, &c2, err, sizeof err) == 0);
    cnt = cc_ldata_extra(&out, "count");
    CHECK_NEAR(cnt[0], 2, 0); /* 1, 1.5 */
    CHECK_NEAR(cnt[1], 2, 0); /* 2, 2 */
    CHECK_NEAR(cnt[2], 3, 0); /* 3, 3, 3 */
    CHECK_NEAR(cnt[8], 1, 0); /* 10 (include.lowest at the top) */
    cc_ldata_free(&out);

    /* errors */
    cc_layer bad = layer_with(CC_LAYER_ARGS(.binwidth = -1));
    CHECK_EQ_INT(CC_STAT_BIN.compute(&bad, &in, &out, &c2, err, sizeof err), -1);
    CHECK(strstr(err, "binwidth must be positive") != NULL);
    cc_ldata_free(&in);
}

static void test_stat_identity_and_align(void)
{
    char err[200];
    cc_ldata in, out;
    cc_layer l = layer_with(CC_LAYER_ARGS());
    cc_stat_ctx ctx = { { 0, 0 }, NULL, 0, 0, 0 };
    double x[3] = { 3, 1, 2 };
    make_x(&in, x, 3);
    REQUIRE(CC_STAT_IDENTITY.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    CHECK_EQ_INT(out.n, 3);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[0], 3, 0);
    cc_ldata_free(&in);
    cc_ldata_free(&out);

    /* two groups on different x: aligned on the union, padded with zeros */
    memset(&in, 0, sizeof in);
    in.n = 6;
    double *ax = cc_ldata_set_num(&in, CC_A_X), *ay = cc_ldata_set_num(&in, CC_A_Y);
    double xs[6] = { 1, 2, 3, 2, 3, 4 }, ys[6] = { 1, 1, 1, 2, 2, 2 };
    for (int i = 0; i < 6; i++) ax[i] = xs[i], ay[i] = ys[i];
    cc_vec *g = &in.aes[CC_A_GROUP];
    cc_vec_new_num(g, 6);
    for (int i = 0; i < 6; i++) g->num[i] = i < 3 ? 1 : 2;
    cc_ldata_add_group(&in);
    REQUIRE(CC_STAT_ALIGN.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    /* group 1: 7 locations in [1, 3] + 2 padding rows */
    int n1 = 0;
    for (int i = 0; i < out.n; i++) n1 += out.group[i] == 0;
    CHECK_EQ_INT(n1, 9);
    CHECK_EQ_INT(out.n, 18);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_Y)[0], 0, 0);           /* padding */
    CHECK_NEAR(cc_ldata_extra(&out, "align_padding")[0], 1, 0);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[0], 1 - 0.003, 1e-12);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_Y)[1], 1, 0);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_Y)[8], 0, 0);
    cc_ldata_free(&in);
    cc_ldata_free(&out);
    CHECK(cc_stat_find("bin") == &CC_STAT_BIN);
    CHECK(cc_stat_find("nope") == NULL);
}

/* Rows (x, y) in groups g; x NULL leaves x unmapped. */
static void make_xy(cc_ldata *d, const double *x, const double *y, const int *g, int n, int ngroups)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *vy = cc_ldata_set_num(d, CC_A_Y);
    for (int i = 0; i < n; i++) vy[i] = y[i];
    if (x) {
        double *vx = cc_ldata_set_num(d, CC_A_X);
        for (int i = 0; i < n; i++) vx[i] = x[i];
        d->aes[CC_A_X].mapped_discrete = 1;
    }
    d->group = malloc((size_t)n * sizeof(int));
    for (int i = 0; i < n; i++) d->group[i] = g ? g[i] : 0;
    d->ngroups = ngroups;
    d->no_group = g == NULL;
}

static void test_stat_boxplot(void)
{
    char err[200];
    cc_ldata in, out;
    cc_stat_ctx ctx = { { 0, 0 }, NULL, 0, 0, 0 };
    cc_layer l = layer_with(CC_LAYER_ARGS());

    /* R: quantile type 7 of c(1:10, 30) and Tukey's 1.5 IQR rule */
    CHECK_NEAR(cc_quantile7((const double[]){ 1, 2, 3, 4 }, 4, 0.25), 1.75, 1e-15);
    CHECK_NEAR(cc_quantile7((const double[]){ 5 }, 1, 0.75), 5, 0);
    double y[12] = { 30, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, NAN };
    make_xy(&in, NULL, y, NULL, 12, 1);
    REQUIRE(CC_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 1);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[0], 0, 0);      /* no x: one box at 0 */
    CHECK_NEAR(cc_ldata_num(&out, CC_A_LOWER)[0], 3.5, 1e-15);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_MIDDLE)[0], 6, 0);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_UPPER)[0], 8.5, 1e-15);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_YMIN)[0], 1, 0);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_YMAX)[0], 10, 0);  /* whisker stops at the last non-outlier */
    REQUIRE(out.outl != NULL);
    CHECK_EQ_INT(out.noutl[0], 1);
    CHECK_NEAR(out.outl[0][0], 30, 0);
    CHECK_NEAR(cc_ldata_extra(&out, "width")[0], 0.75, 0);
    CHECK_NEAR(cc_ldata_extra(&out, "relvarwidth")[0], sqrt(11.0), 1e-15);
    CHECK_NEAR(cc_ldata_extra(&out, "notchupper")[0], 6 + 1.58 * 5 / sqrt(11.0), 1e-14);
    CHECK_NEAR(cc_ldata_extra(&out, "notchlower")[0], 6 - 1.58 * 5 / sqrt(11.0), 1e-14);
    cc_ldata_free(&in);
    cc_ldata_free(&out);

    /* two discrete x positions, coef = 0.5 makes more outliers */
    double x2[8] = { 1, 1, 1, 1, 2, 2, 2, 2 }, y2[8] = { 1, 2, 3, 10, 5, 6, 7, 8 };
    int g2[8] = { 0, 0, 0, 0, 1, 1, 1, 1 };
    make_xy(&in, x2, y2, g2, 8, 2);
    l = layer_with(CC_LAYER_ARGS(.coef = 0.5));
    REQUIRE(CC_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == 0);
    REQUIRE(out.n == 2);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_X)[1], 2, 0);
    CHECK(out.aes[CC_A_X].mapped_discrete);
    CHECK_NEAR(cc_ldata_num(&out, CC_A_LOWER)[0], 1.75, 1e-15); /* 1, 2, 3, 10 */
    CHECK_NEAR(cc_ldata_num(&out, CC_A_UPPER)[0], 4.75, 1e-15);
    CHECK_EQ_INT(out.noutl[0], 1);                              /* 10 > 4.75 + 1.5 */
    CHECK_NEAR(cc_ldata_num(&out, CC_A_YMAX)[0], 4.75, 1e-15);  /* range includes upper */
    CHECK_EQ_INT(out.noutl[1], 0);
    CHECK_NEAR(cc_ldata_extra(&out, "width")[1], 0.75, 0);      /* resolution 1 (discrete) */
    CHECK_EQ_INT(out.group[1], 1);
    cc_ldata_free(&in);
    cc_ldata_free(&out);

    /* errors */
    make_x(&in, (const double[]){ 1, 2 }, 2);
    l = layer_with(CC_LAYER_ARGS());
    CHECK(CC_STAT_BOXPLOT.compute(&l, &in, &out, &ctx, err, sizeof err) == -1);
    CHECK_STR_EQ(err, "stat_boxplot() requires a continuous y aesthetic");
    cc_ldata_free(&in);
    CHECK(cc_stat_find("boxplot") == &CC_STAT_BOXPLOT);
}

TEST_MAIN(TEST_CASE(test_stat_count),
          TEST_CASE(test_stat_boxplot),
          TEST_CASE(test_stat_bin),
          TEST_CASE(test_stat_identity_and_align))
