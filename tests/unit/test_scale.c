/* SPDX-License-Identifier: MIT */
#include "scale/breaks.h"
#include "scale/palettes.h"
#include "scale/scale.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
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

/* --- discrete position scale --------------------------------------------- */

static void disc_vec(cc_vec *v, const char *const *levels, int nl, const int *codes, int n,
                     int is_factor)
{
    memset(v, 0, sizeof *v);
    v->kind = CC_VEC_DISC;
    v->n = n;
    v->is_factor = is_factor;
    v->nlevels = nl;
    v->levels = malloc((size_t)nl * sizeof(char *));
    for (int k = 0; k < nl; k++) {
        v->levels[k] = malloc(strlen(levels[k]) + 1);
        strcpy(v->levels[k], levels[k]);
    }
    v->code = malloc((size_t)n * sizeof(int));
    memcpy(v->code, codes, (size_t)n * sizeof(int));
}

static void test_discrete_scale(void)
{
    cc_scale s;
    cc_scale_init(&s, CC_A_X);
    s.kind = CC_SCALE_DISC;
    cc_vec a, b;
    /* character data from two layers: union stays sorted */
    disc_vec(&a, (const char *[]){ "compact", "suv" }, 2, (int[]){ 0, 1, 1 }, 3, 0);
    disc_vec(&b, (const char *[]){ "midsize", "pickup", "zzz" }, 3, (int[]){ 0, 1, -1 }, 3, 0);
    REQUIRE(cc_scale_train_disc(&s, &a) == 0);
    REQUIRE(cc_scale_train_disc(&s, &b) == 0);
    CHECK_EQ_INT(s.nlevels, 4); /* "zzz" never occurs: dropped */
    const char *expect[4] = { "compact", "midsize", "pickup", "suv" };
    for (int k = 0; k < 4; k++) CHECK_STR_EQ(s.levels[k], expect[k]);
    CHECK_EQ_INT(cc_scale_level_index(&s, "pickup"), 2);
    CHECK_EQ_INT(cc_scale_level_index(&s, "zzz"), -1);

    double r[2];
    cc_scale_view_range(&s, NULL, 1, r); /* [1, 4] + 0.6 */
    CHECK_NEAR(r[0], 0.4, 1e-12);
    CHECK_NEAR(r[1], 4.6, 1e-12);
    /* bars (x +- 0.45) stay inside the discrete expansion */
    double edges[2] = { 0.55, 4.45 };
    cc_scale_train_num(&s, edges, 2);
    cc_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 0.4, 1e-12);
    CHECK_NEAR(r[1], 4.6, 1e-12);
    /* ... but wider continuous values widen it */
    double wide[1] = { 5.2 };
    cc_scale_train_num(&s, wide, 1);
    cc_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[1], 5.2, 1e-12);

    cc_breaks br;
    cc_scale_breaks(&s, r, &br);
    CHECK_EQ_INT(br.n, 4);
    CHECK_NEAR(br.pos[3], 4, 0);
    CHECK_STR_EQ(br.label[1], "midsize");
    CHECK_EQ_INT(br.nminor, 0);
    cc_vec_free(&a);
    cc_vec_free(&b);
    cc_scale_free(&s);

    /* factor data keeps level order (not sorted); one level -> +-0.5 */
    cc_scale_init(&s, CC_A_X);
    s.kind = CC_SCALE_DISC;
    disc_vec(&a, (const char *[]){ "low", "mid", "high" }, 3, (int[]){ 2, 0, 0 }, 3, 1);
    REQUIRE(cc_scale_train_disc(&s, &a) == 0);
    CHECK_EQ_INT(s.nlevels, 2);
    CHECK_STR_EQ(s.levels[0], "low");
    CHECK_STR_EQ(s.levels[1], "high");
    cc_vec_free(&a);
    cc_scale_free(&s);

    cc_scale_init(&s, CC_A_X);
    s.kind = CC_SCALE_DISC;
    disc_vec(&a, (const char *[]){ "only" }, 1, (int[]){ 0, 0 }, 2, 0);
    cc_scale_train_disc(&s, &a);
    cc_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 0.5, 1e-12);
    CHECK_NEAR(r[1], 1.5, 1e-12);
    cc_vec_free(&a);
    cc_scale_free(&s);
}

TEST_MAIN(TEST_CASE(test_continuous_expansion),
          TEST_CASE(test_discrete_scale))
