/* SPDX-License-Identifier: MIT */
#include "cyplot.h"
#include "grammar/ldata.h"
#include "position/position.h"
#include "runtime/rng.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Rows (x, y, group) with ymin = 0, ymax = y, as bars have before stacking. */
static void bars(cy_ldata *d, const double *x, const double *y, const int *g, int n)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *ax = cy_ldata_set_num(d, CY_A_X), *ay = cy_ldata_set_num(d, CY_A_Y);
    double *lo = cy_ldata_set_num(d, CY_A_YMIN), *hi = cy_ldata_set_num(d, CY_A_YMAX);
    d->group = malloc((size_t)n * sizeof(int));
    for (int i = 0; i < n; i++) {
        ax[i] = x[i];
        ay[i] = y[i];
        lo[i] = y[i] == y[i] ? fmin(0, y[i]) : NAN;
        hi[i] = y[i] == y[i] ? fmax(0, y[i]) : NAN;
        d->group[i] = g[i];
    }
    d->ngroups = 3;
}

static void test_position_stack(void)
{
    char err[100];
    cy_ldata d;
    cy_pos_params pp = cy_pos_params_default();
    /* x = 1: groups 0,1,2 with heights 1,2,3; x = 2: two negatives, one NA */
    double x[6] = { 1, 1, 1, 2, 2, 2 }, y[6] = { 1, 2, 3, -1, -2, NAN };
    int g[6] = { 0, 1, 2, 0, 1, 2 };
    bars(&d, x, y, g, 6);
    REQUIRE(CY_POS_STACK.compute(&d, &pp, err, sizeof err) == 0);
    const double *ymin = cy_ldata_num(&d, CY_A_YMIN), *ymax = cy_ldata_num(&d, CY_A_YMAX);
    const double *yy = cy_ldata_num(&d, CY_A_Y);
    /* highest group at the bottom, so group 0 ends up on top (legend order) */
    CHECK_NEAR(ymin[2], 0, 0); CHECK_NEAR(ymax[2], 3, 0);
    CHECK_NEAR(ymin[1], 3, 0); CHECK_NEAR(ymax[1], 5, 0);
    CHECK_NEAR(ymin[0], 5, 0); CHECK_NEAR(ymax[0], 6, 0);
    CHECK_NEAR(yy[0], 6, 0);   /* y = ymax (vjust = 1) */
    /* negatives stack downwards separately; the NA row has zero height */
    CHECK_NEAR(ymax[4], 0, 0); CHECK_NEAR(ymin[4], -2, 0);
    CHECK_NEAR(ymax[3], -2, 0); CHECK_NEAR(ymin[3], -3, 0);
    CHECK_NEAR(ymin[5], 0, 0); CHECK_NEAR(ymax[5], 0, 0);
    /* rows keep their original order */
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[3], 2, 0);
    cy_ldata_free(&d);

    /* identity leaves data untouched */
    bars(&d, x, y, g, 6);
    REQUIRE(CY_POS_IDENTITY.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[1], 2, 0);
    cy_ldata_free(&d);
    CHECK(cy_position_find("stack") == &CY_POS_STACK);
    CHECK(cy_position_find("beeswarm") == NULL);
}

/* Bars as geom_bar has them before the position: xmin/xmax = x -+ w/2. */
static void boxes(cy_ldata *d, const double *x, const int *g, int n, double w)
{
    double y[8];
    for (int i = 0; i < n; i++) y[i] = 1 + i;
    bars(d, x, y, g, n);
    double *lo = cy_ldata_set_num(d, CY_A_XMIN), *hi = cy_ldata_set_num(d, CY_A_XMAX);
    for (int i = 0; i < n; i++) lo[i] = x[i] - w / 2, hi[i] = x[i] + w / 2;
}

static void test_position_dodge(void)
{
    char err[100];
    cy_ldata d;
    cy_pos_params pp = cy_pos_params_default();
    /* x = 1: groups 2, 0, 1 (unsorted rows); x = 2: groups 0 and 2 */
    double x[5] = { 1, 1, 1, 2, 2 };
    int g[5] = { 2, 0, 1, 0, 2 };
    boxes(&d, x, g, 5, 0.9);
    REQUIRE(CY_POS_DODGE.compute(&d, &pp, err, sizeof err) == 0);
    const double *ax = cy_ldata_num(&d, CY_A_X);
    const double *lo = cy_ldata_num(&d, CY_A_XMIN), *hi = cy_ldata_num(&d, CY_A_XMAX);
    /* three groups share 0.9: centres 0.7, 1.0, 1.3 in group order */
    CHECK_NEAR(ax[1], 0.7, 1e-12); CHECK_NEAR(lo[1], 0.55, 1e-12); CHECK_NEAR(hi[1], 0.85, 1e-12);
    CHECK_NEAR(ax[2], 1.0, 1e-12);
    CHECK_NEAR(ax[0], 1.3, 1e-12); CHECK_NEAR(hi[0], 1.45, 1e-12);
    /* two groups: halves of 0.9 */
    CHECK_NEAR(ax[3], 1.775, 1e-12); CHECK_NEAR(lo[3], 1.55, 1e-12); CHECK_NEAR(hi[3], 2.0, 1e-12);
    CHECK_NEAR(ax[4], 2.225, 1e-12);
    cy_ldata_free(&d);

    /* preserve = "single": n = 3 everywhere, so x = 2 keeps thirds,
     * left-aligned as in ggplot2 */
    boxes(&d, x, g, 5, 0.9);
    cy_ldata *panels[1] = { &d };
    pp.preserve_single = 1;
    CY_POS_DODGE.setup(panels, 1, &pp);
    CHECK_EQ_INT(pp.n, 3);
    REQUIRE(CY_POS_DODGE.compute(&d, &pp, err, sizeof err) == 0);
    ax = cy_ldata_num(&d, CY_A_X);
    lo = cy_ldata_num(&d, CY_A_XMIN);
    CHECK_NEAR(ax[3], 1.7, 1e-12); CHECK_NEAR(lo[3], 1.55, 1e-12);
    CHECK_NEAR(ax[4], 2.0, 1e-12);
    cy_ldata_free(&d);

    /* reverse: the highest group goes left */
    boxes(&d, x, g, 5, 0.9);
    pp = cy_pos_params_default();
    pp.reverse = 1;
    REQUIRE(CY_POS_DODGE.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[0], 0.7, 1e-12);
    cy_ldata_free(&d);

    /* points (no xmin/xmax): width from the parameter */
    double px[2] = { 1, 1 }, py[2] = { 3, 4 };
    int pg[2] = { 0, 1 };
    bars(&d, px, py, pg, 2);
    cy_vec_free(&d.aes[CY_A_YMIN]);
    cy_vec_free(&d.aes[CY_A_YMAX]);
    pp = cy_pos_params_default();
    pp.width = 0.5;
    REQUIRE(CY_POS_DODGE.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[0], 0.875, 1e-12);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[1], 1.125, 1e-12);
    cy_ldata_free(&d);
}

static void test_position_dodge2(void)
{
    char err[100];
    cy_ldata d;
    cy_pos_params pp = cy_pos_params_default();
    /* boxes of width 0.75: two at x = 1, one alone at x = 2 */
    double x[3] = { 1, 2, 1 };
    int g[3] = { 1, 0, 0 };
    boxes(&d, x, g, 3, 0.75);
    REQUIRE(CY_POS_DODGE2.compute(&d, &pp, err, sizeof err) == 0);
    const double *ax = cy_ldata_num(&d, CY_A_X);
    const double *lo = cy_ldata_num(&d, CY_A_XMIN), *hi = cy_ldata_num(&d, CY_A_XMAX);
    /* halves of 0.75, then 10% padding */
    CHECK_NEAR(ax[2], 0.8125, 1e-12);
    CHECK_NEAR(lo[2], 0.8125 - 0.16875, 1e-12); CHECK_NEAR(hi[2], 0.8125 + 0.16875, 1e-12);
    CHECK_NEAR(ax[0], 1.1875, 1e-12);
    /* the lone box keeps its place but is padded too */
    CHECK_NEAR(ax[1], 2, 1e-12); CHECK_NEAR(lo[1], 2 - 0.3375, 1e-12);
    cy_ldata_free(&d);

    /* preserve = "single": the lone box gets the width of one of two, centred */
    boxes(&d, x, g, 3, 0.75);
    cy_ldata *panels[1] = { &d };
    pp.preserve_single = 1;
    CY_POS_DODGE2.setup(panels, 1, &pp);
    CHECK_EQ_INT(pp.n, 2);
    REQUIRE(CY_POS_DODGE2.compute(&d, &pp, err, sizeof err) == 0);
    ax = cy_ldata_num(&d, CY_A_X);
    lo = cy_ldata_num(&d, CY_A_XMIN);
    CHECK_NEAR(ax[1], 2, 1e-12); CHECK_NEAR(lo[1], 2 - 0.16875, 1e-12);
    cy_ldata_free(&d);

    /* nothing overlaps: data unchanged, no padding */
    double x2[2] = { 1, 2 };
    int g2[2] = { 0, 1 };
    boxes(&d, x2, g2, 2, 0.75);
    pp = cy_pos_params_default();
    pp.padding = 0.5;
    REQUIRE(CY_POS_DODGE2.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_XMIN)[1], 1.625, 1e-12);
    cy_ldata_free(&d);
}

static void test_position_specs(void)
{
    char err[120];
    cy_pos_params pp;
    CHECK(cy_position_parse("dodge", &pp, err, sizeof err) == &CY_POS_DODGE);
    CHECK(pp.width != pp.width && !pp.preserve_single);
    CHECK(cy_position_parse(" dodge2 ( width = 0.5, padding=0.2 ,preserve=single,reverse=1) ", &pp, err,
                            sizeof err) == &CY_POS_DODGE2);
    CHECK_NEAR(pp.width, 0.5, 0);
    CHECK_NEAR(pp.padding, 0.2, 0);
    CHECK(pp.preserve_single && pp.reverse);
    CHECK(cy_position_parse("dodge(padding=1)", &pp, err, sizeof err) == NULL);
    CHECK_STR_EQ(err, "position_dodge() has no argument \"padding\"");
    CHECK(cy_position_parse("beeswarm", &pp, err, sizeof err) == NULL);
    CHECK_STR_EQ(err, ".position: unknown position \"beeswarm\"");
    CHECK(cy_position_parse("dodge(width=wide)", &pp, err, sizeof err) == NULL);
    CHECK_STR_EQ(err, "position_dodge(): width must be a number");
    CHECK(cy_position_parse("dodge(preserve=all)", &pp, err, sizeof err) == NULL);
    CHECK(cy_position_parse("dodge(width=1", &pp, err, sizeof err) == NULL);
    CHECK(cy_position_parse("dodge(width)", &pp, err, sizeof err) == NULL);

    /* the public builders write specs that parse back */
    CHECK_STR_EQ(position_dodge(0.75), "dodge(width=0.75)");
    CHECK_STR_EQ(position_dodge(), "dodge()");
    CHECK_STR_EQ(position_dodge2(.padding = 0.2, .preserve = "single", .reverse = 1),
                 "dodge2(padding=0.2,preserve=single,reverse=1)");
    CHECK(cy_position_parse(position_dodge2(1.0 / 3), &pp, err, sizeof err) == &CY_POS_DODGE2);
    CHECK(pp.width == 1.0 / 3);
}

static void test_position_stack_fill_nudge_jitter(void)
{
    char err[100];
    cy_ldata d;
    double x[4] = { 1, 1, 2, 2 }, y[4] = { 1, 3, 2, 2 };
    int g[4] = { 0, 1, 0, 1 };
    /* vjust = 0.5: y in the middle of each segment */
    cy_pos_params pp = cy_pos_params_default();
    pp.vjust = 0.5;
    bars(&d, x, y, g, 4);
    REQUIRE(CY_POS_STACK.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_Y)[1], 1.5, 0); /* group 1 at the bottom: 0..3 */
    CHECK_NEAR(cy_ldata_num(&d, CY_A_Y)[0], 3.5, 0); /* group 0 on top: 3..4 */
    cy_ldata_free(&d);
    /* reverse: group 0 at the bottom */
    pp = cy_pos_params_default();
    pp.reverse = 1;
    bars(&d, x, y, g, 4);
    REQUIRE(CY_POS_STACK.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[0], 1, 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[1], 4, 0);
    cy_ldata_free(&d);
    /* fill: every stack scaled to 1 */
    pp = cy_pos_params_default();
    bars(&d, x, y, g, 4);
    cy_ldata *panels[1] = { &d };
    CY_POS_FILL.setup(panels, 1, &pp);
    REQUIRE(CY_POS_FILL.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[1], 0.75, 1e-15);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[0], 1, 1e-15);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[3], 0.5, 1e-15);
    cy_ldata_free(&d);
    /* nudge: every x-like and y-like aesthetic */
    pp = cy_pos_params_default();
    pp.x = 0.25;
    pp.y = -1;
    bars(&d, x, y, g, 4);
    REQUIRE(CY_POS_NUDGE.compute(&d, &pp, err, sizeof err) == 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[2], 2.25, 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_Y)[1], 2, 0);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_YMAX)[1], 2, 0);
    cy_ldata_free(&d);
    /* jitter with seed 1 = R: set.seed(1); runif(3, -0.2, 0.2) */
    pp = cy_pos_params_default();
    pp.width = 0.2;
    pp.height = 0;
    pp.seed = 1;
    double jx[3] = { 1, 2, 3 }, jy[3] = { 5, 5, 5 };
    int jg[3] = { 0, 0, 0 };
    bars(&d, jx, jy, jg, 3);
    panels[0] = &d;
    CY_POS_JITTER.setup(panels, 1, &pp);
    REQUIRE(CY_POS_JITTER.compute(&d, &pp, err, sizeof err) == 0);
    const double u[3] = { 0.2655087, 0.3721239, 0.5728534 };
    for (int i = 0; i < 3; i++) CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[i], jx[i] - 0.2 + 0.4 * u[i], 1e-7);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_Y)[0], 5, 0); /* height 0: no vertical jitter */
    cy_ldata_free(&d);
    /* default width: 0.4 * resolution */
    pp = cy_pos_params_default();
    pp.height = 0;
    bars(&d, jx, jy, jg, 3);
    panels[0] = &d;
    CY_POS_JITTER.setup(panels, 1, &pp);
    CHECK_NEAR(cy_ldata_num(&d, CY_A_X)[0], 1 - 0.4 + 0.8 * u[0], 1e-7); /* seed 1 by default */
    cy_ldata_free(&d);
    /* specs */
    CHECK(cy_position_parse(position_jitter(0.3, 0.1, .seed = 7), &pp, err, sizeof err) == &CY_POS_JITTER);
    CHECK(pp.width == 0.3 && pp.height == 0.1 && pp.seed == 7);
    CHECK(cy_position_parse(position_fill(.vjust = 0.5, .reverse = 1), &pp, err, sizeof err) == &CY_POS_FILL);
    CHECK(pp.vjust == 0.5 && pp.reverse);
    CHECK(cy_position_parse(position_nudge(.x = 1), &pp, err, sizeof err) == &CY_POS_NUDGE);
    CHECK_STR_EQ(position_identity(), "identity");
    CHECK(cy_position_parse("stack(width=1)", &pp, err, sizeof err) == NULL);
}

static void test_rng_matches_r(void)
{
    /* set.seed(s); runif(n) in R 4.6.2 */
    cy_rng r;
    cy_rng_seed(&r, 1);
    const double a[5] = { 0.26550866314209998, 0.37212389963679016, 0.57285336335189641, 0.90820778999477625,
                          0.2016819310374558 };
    for (int i = 0; i < 5; i++) CHECK_NEAR(cy_rng_unif(&r), a[i], 1e-15);
    /* across state regenerations: draws 1, 624, 625, 1248, 1249, 1500 */
    cy_rng_seed(&r, 42);
    const int at[6] = { 1, 624, 625, 1248, 1249, 1500 };
    const double b[6] = { 0.91480604349635541, 0.7340297200717032, 0.15048409905284643, 0.79851508140563965,
                          0.18615145469084382, 0.14419665466994047 };
    int k = 0;
    for (int i = 1; i <= 1500; i++) {
        double u = cy_rng_unif(&r);
        if (k < 6 && i == at[k]) CHECK_NEAR(u, b[k++], 1e-15);
    }
    /* negative seeds wrap as unsigned 32-bit integers */
    cy_rng_seed(&r, (uint32_t)-7);
    CHECK_NEAR(cy_rng_unif(&r), 0.32649485557340086, 1e-15);
    CHECK_NEAR(cy_rng_unif(&r), 0.53986111702397466, 1e-15);
}

TEST_MAIN(TEST_CASE(test_rng_matches_r),
          TEST_CASE(test_position_stack),
          TEST_CASE(test_position_stack_fill_nudge_jitter),
          TEST_CASE(test_position_dodge),
          TEST_CASE(test_position_dodge2),
          TEST_CASE(test_position_specs))
