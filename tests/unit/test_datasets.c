/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "test.h"

#include <string.h>

static double col_sum(const DataFrame *df, const char *name)
{
    int j = cy_df_find(df, name);
    const double *v = cy_df_num(df, j);
    double s = 0;
    for (int i = 0; i < cy_df_nrow(df); i++) s += v[i];
    return s;
}

/* Reference values computed in R. */
static void test_mtcars(void)
{
    DataFrame *df = mtcars;
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 32);
    CHECK_EQ_INT(cy_df_ncol(df), 11);
    const char *names[11] = { "mpg", "cyl", "disp", "hp", "drat", "wt",
                              "qsec", "vs", "am", "gear", "carb" };
    for (int j = 0; j < 11; j++) {
        CHECK_STR_EQ(cy_df_name(df, j), names[j]);
        CHECK_EQ_INT(cy_df_type(df, j), CY_COL_NUM);
    }
    CHECK_NEAR(col_sum(df, "mpg") / 32, 20.090625, 1e-12);
    CHECK_NEAR(col_sum(df, "cyl"), 198, 0);
    CHECK_NEAR(col_sum(df, "wt"), 102.952, 1e-9);
    CHECK_NEAR(cy_df_num(df, cy_df_find(df, "hp"))[30], 335, 0); /* Maserati Bora */
    CHECK_STR_EQ(cy_df_rowname(df, 0), "Mazda RX4");
    CHECK_STR_EQ(cy_df_rowname(df, 30), "Maserati Bora");
    CHECK_STR_EQ(cy_df_rowname(df, 31), "Volvo 142E");
    df_free(df);
}

static void test_iris(void)
{
    DataFrame *df = iris;
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 150);
    CHECK_EQ_INT(cy_df_ncol(df), 5);
    CHECK_NEAR(col_sum(df, "Sepal.Length"), 876.5, 1e-9);
    CHECK_NEAR(col_sum(df, "Petal.Width"), 179.9, 1e-9);
    int sp = cy_df_find(df, "Species");
    CHECK_EQ_INT(cy_df_type(df, sp), CY_COL_FACTOR);
    CHECK_EQ_INT(cy_df_nlevels(df, sp), 3);
    CHECK_STR_EQ(cy_df_level(df, sp, 2), "virginica");
    int count[3] = { 0, 0, 0 };
    for (int i = 0; i < 150; i++) count[cy_df_codes(df, sp)[i]]++;
    CHECK(count[0] == 50 && count[1] == 50 && count[2] == 50);
    df_free(df);
}

static void test_mpg(void)
{
    DataFrame *df = mpg;
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 234);
    CHECK_EQ_INT(cy_df_ncol(df), 11);
    CHECK_NEAR(col_sum(df, "hwy"), 5485, 0);
    CHECK_NEAR(col_sum(df, "cty"), 3945, 0);
    CHECK_NEAR(col_sum(df, "displ"), 812.4, 1e-9);
    CHECK_EQ_INT(cy_df_type(df, cy_df_find(df, "class")), CY_COL_STR);
    CHECK_STR_EQ(cy_df_str(df, cy_df_find(df, "model"))[0], "a4");

    int g[234];
    int cls[1] = { cy_df_find(df, "class") };
    CHECK_EQ_INT(cy_df_group_ids(df, cls, 1, g), 7);     /* 2seater ... suv */
    int man[1] = { cy_df_find(df, "manufacturer") };
    CHECK_EQ_INT(cy_df_group_ids(df, man, 1, g), 15);
    int both[2] = { man[0], cls[0] };
    CHECK_EQ_INT(cy_df_group_ids(df, both, 2, g), 32);   /* nrow(count(mpg, manufacturer, class)) */
    df_free(df);
}

static void test_unknown_dataset(void)
{
    cyplot_clear_error();
    DataFrame *df = cy_dataset("diamondz");
    CHECK(cyplot_failed(df));
    CHECK(strstr(cyplot_last_error(), "unknown dataset \"diamondz\"") != NULL);
    df_free(df);
    cyplot_clear_error();
}

static void test_economics(void)
{
    DataFrame *df = economics;
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 574);
    CHECK_EQ_INT(cy_df_ncol(df), 6);
    int d = cy_df_find(df, "date");
    CHECK_EQ_INT(cy_df_type(df, d), CY_COL_DATE);
    CHECK_NEAR(cy_df_num(df, d)[0], -915, 0);    /* 1967-07-01 */
    CHECK_NEAR(cy_df_num(df, d)[573], 16526, 0); /* 2015-04-01 */
    CHECK_NEAR(cy_df_num(df, cy_df_find(df, "unemploy"))[0], 2944, 0);
    df_free(df);
}

TEST_MAIN(TEST_CASE(test_economics),
          TEST_CASE(test_mtcars),
          TEST_CASE(test_iris),
          TEST_CASE(test_mpg),
          TEST_CASE(test_unknown_dataset))
