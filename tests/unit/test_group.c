/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "grammar/ldata.h"
#include "grammar/plot.h"
#include "test.h"

#include <string.h>

/* Evaluates a layer with the given layer mapping on a plot. */
static int eval_layer(Plot *p, CyAes layer_map, cy_ldata *out, char *err)
{
    cy_layer l;
    memset(&l, 0, sizeof l);
    l.mapping = layer_map;
    l.params = CY_LAYER_ARGS();
    return cy_layer_compute_aesthetics(p->impl_, &l, out, err, 200);
}

static void test_groups_from_discrete_aesthetics(void)
{
    char err[200];
    cy_ldata d;
    Plot *p = cyplot(mtcars, aes("wt", "mpg"))->$$;

    /* no discrete aesthetic: one implicit group */
    REQUIRE(eval_layer(p, aes(), &d, err) == 0);
    CHECK_EQ_INT(d.n, 32);
    CHECK(d.no_group);
    CHECK_EQ_INT(d.ngroups, 1);
    CHECK_EQ_INT(d.aes[CY_A_X].kind, CY_VEC_NUM);
    cy_ldata_free(&d);

    /* colour = factor(cyl): 3 groups in level order */
    REQUIRE(eval_layer(p, aes(.colour = "factor(cyl)"), &d, err) == 0);
    CHECK(!d.no_group);
    CHECK_EQ_INT(d.ngroups, 3);
    CHECK_EQ_INT(d.group[0], 1);  /* Mazda RX4: 6 cyl */
    CHECK_EQ_INT(d.group[2], 0);  /* Datsun 710: 4 cyl */
    CHECK_EQ_INT(d.group[4], 2);  /* Hornet Sportabout: 8 cyl */
    cy_ldata_free(&d);

    /* explicit numeric group mapping */
    REQUIRE(eval_layer(p, aes(.group = "gear"), &d, err) == 0);
    CHECK_EQ_INT(d.ngroups, 3);
    CHECK(!d.no_group);
    cy_ldata_free(&d);

    /* label is discrete but never defines groups */
    DataFrame *named = df_new()->col_d("x", (double[]){ 1, 2 }, 2)
                           ->col_s("lab", (const char *[]){ "a", "b" }, 2)->$$;
    Plot *q = cyplot(named, aes("x", "x", .label = "lab"))->$$;
    REQUIRE(eval_layer(q, aes(), &d, err) == 0);
    CHECK(d.no_group);
    CHECK_EQ_INT(d.aes[CY_A_LABEL].kind, CY_VEC_DISC);
    cy_ldata_free(&d);
    cyplot_free(q);
    df_free(named);

    /* errors name the aesthetic and the column */
    CHECK_EQ_INT(eval_layer(p, aes(.y = "nope"), &d, err), -1);
    CHECK_STR_EQ(err, "aes y = \"nope\": column \"nope\" not found in the data");
    cyplot_free(p);
}

static void test_interaction_matches_dataframe_grouping(void)
{
    char err[200];
    cy_ldata d;
    Plot *p = cyplot(mpg, aes("displ", "hwy", .colour = "class", .shape = "drv"))->$$;
    REQUIRE(eval_layer(p, aes(), &d, err) == 0);

    /* cross-check with the independent data-frame implementation */
    const CyDataFrame *df = p->impl_->data;
    int cols[2] = { cy_df_find(df, "class"), cy_df_find(df, "drv") };
    int ids[234];
    int ng = cy_df_group_ids(df, cols, 2, ids);
    CHECK_EQ_INT(d.ngroups, ng);
    int same = 1;
    for (int i = 0; i < 234; i++) same &= d.group[i] == ids[i];
    CHECK(same);

    /* inherit.aes = FALSE drops the plot mapping */
    cy_layer l;
    memset(&l, 0, sizeof l);
    l.mapping = aes(.x = "cty");
    l.params = CY_LAYER_ARGS(.inherit_aes = 0);
    cy_ldata d2;
    REQUIRE(cy_layer_compute_aesthetics(p->impl_, &l, &d2, err, sizeof err) == 0);
    CHECK_EQ_INT(d2.aes[CY_A_Y].kind, CY_VEC_NONE);
    CHECK(d2.no_group);
    cy_ldata_free(&d2);
    cy_ldata_free(&d);
    cyplot_free(p);
}

TEST_MAIN(TEST_CASE(test_groups_from_discrete_aesthetics),
          TEST_CASE(test_interaction_matches_dataframe_grouping))
