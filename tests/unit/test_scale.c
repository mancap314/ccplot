/* SPDX-License-Identifier: MIT */
#include "scale/breaks.h"
#include "scale/palettes.h"
#include "scale/scale.h"
#include "test.h"

#include <math.h>
#include <string.h>

/* --- continuous position scale ------------------------------------------- */

static void test_continuous_expansion(void)
{
    cc_scale s;
    cc_scale_init(&s, CC_A_X);
    s.kind = CC_SCALE_CONT;
    double r[2];
    cc_scale_view_range(&s, NULL, 1, r); /* no data: [0, 1] + 5% */
    CHECK_NEAR(r[0], -0.05, 1e-12);
    CHECK_NEAR(r[1], 1.05, 1e-12);

    double wt[3] = { 2.62, 1.513, 5.424 }; /* mtcars$wt extremes */
    cc_scale_train_num(&s, wt, 3);
    double more[2] = { NAN, INFINITY };    /* ignored */
    cc_scale_train_num(&s, more, 2);
    cc_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 1.513 - 0.05 * 3.911, 1e-12);
    CHECK_NEAR(r[1], 5.424 + 0.05 * 3.911, 1e-12);
    cc_scale_view_range(&s, NULL, 0, r);  /* expand = FALSE */
    CHECK_NEAR(r[0], 1.513, 0);
    double lim[2] = { 0, 10 };            /* coord_cartesian(xlim) */
    cc_scale_view_range(&s, lim, 1, r);
    CHECK_NEAR(r[0], -0.5, 1e-12);
    CHECK_NEAR(r[1], 10.5, 1e-12);
    cc_scale_free(&s);

    /* zero-width data range widens by 1 */
    cc_scale_init(&s, CC_A_Y);
    s.kind = CC_SCALE_CONT;
    double c[2] = { 3, 3 };
    cc_scale_train_num(&s, c, 2);
    cc_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 2.5, 1e-12);
    CHECK_NEAR(r[1], 3.5, 1e-12);
    cc_scale_free(&s);
}

TEST_MAIN(TEST_CASE(test_continuous_expansion))
