/* SPDX-License-Identifier: MIT */
#include "grammar/ldata.h"
#include "position/position.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Rows (x, y, group) with ymin = 0, ymax = y, as bars have before stacking. */
static void bars(cc_ldata *d, const double *x, const double *y, const int *g, int n)
{
    memset(d, 0, sizeof *d);
    d->n = n;
    double *ax = cc_ldata_set_num(d, CC_A_X), *ay = cc_ldata_set_num(d, CC_A_Y);
    double *lo = cc_ldata_set_num(d, CC_A_YMIN), *hi = cc_ldata_set_num(d, CC_A_YMAX);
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
    cc_ldata d;
    cc_layer l;
    memset(&l, 0, sizeof l);
    /* x = 1: groups 0,1,2 with heights 1,2,3; x = 2: two negatives, one NA */
    double x[6] = { 1, 1, 1, 2, 2, 2 }, y[6] = { 1, 2, 3, -1, -2, NAN };
    int g[6] = { 0, 1, 2, 0, 1, 2 };
    bars(&d, x, y, g, 6);
    REQUIRE(CC_POS_STACK.compute(&d, &l, err, sizeof err) == 0);
    const double *ymin = cc_ldata_num(&d, CC_A_YMIN), *ymax = cc_ldata_num(&d, CC_A_YMAX);
    const double *yy = cc_ldata_num(&d, CC_A_Y);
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
    CHECK_NEAR(cc_ldata_num(&d, CC_A_X)[3], 2, 0);
    cc_ldata_free(&d);

    /* identity leaves data untouched */
    bars(&d, x, y, g, 6);
    REQUIRE(CC_POS_IDENTITY.compute(&d, &l, err, sizeof err) == 0);
    CHECK_NEAR(cc_ldata_num(&d, CC_A_YMAX)[1], 2, 0);
    cc_ldata_free(&d);
    CHECK(cc_position_find("stack") == &CC_POS_STACK);
    CHECK(cc_position_find("dodge") == NULL);
}

TEST_MAIN(TEST_CASE(test_position_stack))
