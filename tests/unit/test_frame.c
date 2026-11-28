/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "test.h"

#include <math.h>
#include <string.h>

static void test_numeric_and_string_columns(void)
{
    ccplot_clear_error();
    CcDataFrame *df = cc_df_alloc();
    double x[4] = { 1.5, NAN, -2, 1e300 };
    const char *s[4] = { "a", NULL, "", "\xC3\xA9t\xC3\xA9" };
    REQUIRE(cc_df_add_num(df, "x", x, 4) == 0);
    REQUIRE(cc_df_add_str(df, "s", s, 4) == 0);
    CHECK_EQ_INT(cc_df_nrow(df), 4);
    CHECK_EQ_INT(cc_df_ncol(df), 2);
    CHECK_EQ_INT(cc_df_find(df, "s"), 1);
    CHECK_EQ_INT(cc_df_find(df, "nope"), -1);
    CHECK_STR_EQ(cc_df_name(df, 0), "x");
    CHECK_EQ_INT(cc_df_type(df, 0), CC_COL_NUM);
    CHECK_EQ_INT(cc_df_type(df, 1), CC_COL_STR);
    CHECK_EQ_INT(cc_df_type(df, 2), 0);

    const double *xv = cc_df_num(df, 0);
    REQUIRE(xv != NULL);
    CHECK_NEAR(xv[0], 1.5, 0);
    CHECK(cc_is_na(xv[1]));
    CHECK(!cc_is_na(xv[3]));
    CHECK(cc_df_num(df, 1) == NULL); /* wrong type */

    const char *const *sv = cc_df_str(df, 1);
    REQUIRE(sv != NULL);
    CHECK(sv[1] == NULL);            /* NA */
    CHECK_STR_EQ(sv[2], "");          /* empty string is not NA */
    CHECK_STR_EQ(sv[3], "\xC3\xA9t\xC3\xA9");
    CHECK(sv[0] != s[0]);             /* copied */
    CHECK(!ccplot_failed(df));
    cc_df_free(df);
}

static void test_factor_columns(void)
{
    CcDataFrame *df = cc_df_alloc();
    /* default levels: sorted unique values, R-like collation */
    const char *v[7] = { "b", "A", "a", NULL, "B", "c", "a" };
    REQUIRE(cc_df_add_factor(df, "f", v, 7, NULL, 0) == 0);
    CHECK_EQ_INT(cc_df_nlevels(df, 0), 5);
    const char *expect[5] = { "a", "A", "b", "B", "c" };
    for (int k = 0; k < 5; k++) CHECK_STR_EQ(cc_df_level(df, 0, k), expect[k]);
    const int *codes = cc_df_codes(df, 0);
    REQUIRE(codes != NULL);
    CHECK_EQ_INT(codes[0], 2);
    CHECK_EQ_INT(codes[1], 1);
    CHECK_EQ_INT(codes[3], -1); /* NA */
    CHECK_EQ_INT(codes[6], 0);

    /* explicit levels define the order; unknown values become NA */
    const char *lv[3] = { "low", "mid", "high" };
    const char *w[7] = { "high", "low", "mid", "bogus", NULL, "low", "high" };
    REQUIRE(cc_df_add_factor(df, "g", w, 7, lv, 3) == 0);
    codes = cc_df_codes(df, 1);
    int expect_codes[7] = { 2, 0, 1, -1, -1, 0, 2 };
    for (int i = 0; i < 7; i++) CHECK_EQ_INT(codes[i], expect_codes[i]);

    /* from codes */
    int c[7] = { 0, 1, 1, 0, -1, 5, 0 };
    const char *yn[2] = { "no", "yes" };
    REQUIRE(cc_df_add_codes(df, "yn", c, 7, yn, 2) == 0);
    CHECK_EQ_INT(cc_df_codes(df, 2)[5], -1); /* out of range -> NA */
    CHECK_STR_EQ(cc_df_level(df, 2, 1), "yes");
    CHECK(cc_df_level(df, 2, 2) == NULL);
    cc_df_free(df);
}

static void test_collation(void)
{
    CHECK(cc_collate("apple", "Banana") < 0);  /* case-insensitive first */
    CHECK(cc_collate("a", "A") < 0);           /* then lowercase first */
    CHECK(cc_collate("A", "a") > 0);
    CHECK(cc_collate("ab", "abc") < 0);
    CHECK(cc_collate("10", "4") < 0);          /* strings, not numbers */
    CHECK(cc_collate("same", "same") == 0);
}

static void test_replace_and_errors(void)
{
    ccplot_clear_error();
    CcDataFrame *df = cc_df_alloc();
    double a[3] = { 1, 2, 3 }, b[3] = { 4, 5, 6 }, c2[2] = { 7, 8 };
    REQUIRE(cc_df_add_num(df, "a", a, 3) == 0);
    REQUIRE(cc_df_add_num(df, "a", b, 3) == 0); /* replaces */
    CHECK_EQ_INT(cc_df_ncol(df), 1);
    CHECK_NEAR(cc_df_num(df, 0)[0], 4, 0);
    REQUIRE(cc_df_add_num(df, "a", c2, 2) == 0); /* sole column: may change nrow */
    CHECK_EQ_INT(cc_df_nrow(df), 2);

    const char *names[2] = { "r1", "r2" };
    REQUIRE(cc_df_set_rownames(df, names, 2) == 0);
    CHECK_STR_EQ(cc_df_rowname(df, 1), "r2");
    CHECK(cc_df_rowname(df, 2) == NULL);

    /* length mismatch: sticky failure with a clear message */
    CHECK_EQ_INT(cc_df_add_num(df, "b", a, 3), -1);
    CHECK(ccplot_failed(df));
    CHECK_STR_EQ(ccplot_last_error(),
                 "DataFrame: col_d(\"b\"): length 3 does not match the 2 rows of the data frame");
    CHECK_EQ_INT(cc_df_add_num(df, "c", c2, 2), -1); /* no-op after failure */
    CHECK_EQ_INT(cc_df_ncol(df), 1);
    cc_df_free(df);
    ccplot_clear_error();

    CcDataFrame *e = cc_df_alloc();
    CHECK_EQ_INT(cc_df_add_num(e, NULL, a, 3), -1);
    CHECK(strstr(ccplot_last_error(), "column name is missing") != NULL);
    cc_df_free(e);
    ccplot_clear_error();
    e = cc_df_alloc();
    CHECK_EQ_INT(cc_df_add_str(e, "s", NULL, 3), -1);
    CHECK(strstr(ccplot_last_error(), "values are NULL") != NULL);
    cc_df_free(e);
    ccplot_clear_error();
    e = cc_df_alloc();
    const char *dup[2] = { "x", "x" };
    CHECK_EQ_INT(cc_df_add_factor(e, "f", dup, 2, dup, 2), -1);
    CHECK(strstr(ccplot_last_error(), "duplicated level") != NULL);
    cc_df_free(e);
    ccplot_clear_error();

    /* accessors tolerate NULL */
    CHECK_EQ_INT(cc_df_nrow(NULL), 0);
    CHECK(cc_df_name(NULL, 0) == NULL);
    cc_df_free(NULL);
}

static void test_fluent_builder(void)
{
    ccplot_clear_error();
    DataFrame *df = df_new()
        ->col_d("x", (double[]){ 1.5, 2.5, NAN }, 3)
        ->col_i("n", (int[]){ 1, CC_NA_INT, 3 }, 3)
        ->col_s("s", (const char *[]){ "a", NULL, "c" }, 3)
        ->col_f("g", (const char *[]){ "lo", "hi", "lo" }, 3,
                .levels = (const char *[]){ "lo", "hi" }, .nlevels = 2)
        ->rownames((const char *[]){ "r1", "r2", "r3" }, 3)
        ->$$;
    CHECK(!ccplot_failed(df));
    CHECK_STR_EQ(ccplot_last_error(), "");
    CHECK_EQ_INT(cc_df_nrow(df), 3);
    CHECK_EQ_INT(cc_df_ncol(df), 4);
    CHECK(cc_is_na(cc_df_num(df, 0)[2]));
    CHECK(cc_is_na(cc_df_num(df, 1)[1]));       /* CC_NA_INT -> NA */
    CHECK_NEAR(cc_df_num(df, 1)[2], 3, 0);
    CHECK(cc_df_str(df, 2)[1] == NULL);
    CHECK_EQ_INT(cc_df_codes(df, 3)[1], 1);     /* "hi" is level 2 */
    CHECK_STR_EQ(cc_df_rowname(df, 2), "r3");

    /* a second data frame becomes current; df is protected by traps */
    DataFrame *other = df_new()->col_d("y", (double[]){ 9 }, 1)->$$;
    df->col_d("z", (double[]){ 1, 2, 3 }, 3);
    CHECK_EQ_INT(cc_df_ncol(df), 4);
    CHECK_EQ_INT(cc_df_ncol(other), 1);
    CHECK(strstr(ccplot_last_error(), "->col_d() called on a DataFrame") != NULL);
    ccplot_clear_error();
    $(df)->col_d("z", (double[]){ 1, 2, 3 }, 3);
    CHECK_EQ_INT(cc_df_ncol(df), 5);

    /* errors inside a chain are sticky */
    DataFrame *bad = df_new()->col_d("a", (double[]){ 1, 2 }, 2)->col_d("b", (double[]){ 1 }, 1)
                         ->col_d("c", (double[]){ 1, 2 }, 2)->$$;
    CHECK(ccplot_failed(bad));
    CHECK_EQ_INT(cc_df_ncol(bad), 1);
    CHECK(strstr(ccplot_last_error(), "col_d(\"b\"): length 1") != NULL);
    ccplot_clear_error();

    df_free(bad);
    df_free(other);
    df_free(df);

    /* an ephemeral (never kept) data frame is freed by df_free too */
    DataFrame *tmp = df_new()->col_d("x", (double[]){ 1 }, 1);
    df_free(tmp);
}

static void test_group_ids(void)
{
    /* factor with level order hi < lo (explicit), string column, NA */
    DataFrame *df = df_new()
        ->col_f("f", (const char *[]){ "lo", "hi", "lo", "hi", "lo", NULL }, 6,
                .levels = (const char *[]){ "hi", "lo", "unused" }, .nlevels = 3)
        ->col_s("s", (const char *[]){ "b", "b", "a", "b", "b", "a" }, 6)
        ->col_d("x", (double[]){ 3, 1, NAN, 3, 2, 1 }, 6)
        ->$$;
    int g[6];
    /* single factor: ids follow level order, unused level dropped, NA last */
    int cols1[1] = { 0 };
    CHECK_EQ_INT(cc_df_group_ids(df, cols1, 1, g), 3);
    int e1[6] = { 1, 0, 1, 0, 1, 2 };
    for (int i = 0; i < 6; i++) CHECK_EQ_INT(g[i], e1[i]);

    /* interaction f x s: (hi,b) (lo,a) (lo,b) (NA,a); absent combos dropped */
    int cols2[2] = { 0, 1 };
    CHECK_EQ_INT(cc_df_group_ids(df, cols2, 2, g), 4);
    int e2[6] = { 2, 0, 1, 0, 2, 3 };
    for (int i = 0; i < 6; i++) CHECK_EQ_INT(g[i], e2[i]);

    /* numeric column: values ascending, NA last */
    int cols3[1] = { 2 };
    CHECK_EQ_INT(cc_df_group_ids(df, cols3, 1, g), 4);
    int e3[6] = { 2, 0, 3, 2, 1, 0 };
    for (int i = 0; i < 6; i++) CHECK_EQ_INT(g[i], e3[i]);

    /* no grouping columns: one group; invalid column: error */
    CHECK_EQ_INT(cc_df_group_ids(df, NULL, 0, g), 1);
    CHECK_EQ_INT(g[5], 0);
    int bad[1] = { 9 };
    CHECK_EQ_INT(cc_df_group_ids(df, bad, 1, g), -1);
    df_free(df);

    /* larger input: ids are consistent with the key */
    enum { N = 10000 };
    static double v[N];
    static int ids[N];
    for (int i = 0; i < N; i++) v[i] = (double)((i * 7919) % 37);
    DataFrame *big = df_new()->col_d("v", v, N)->$$;
    int c0[1] = { 0 };
    CHECK_EQ_INT(cc_df_group_ids(big, c0, 1, ids), 37);
    int ok = 1;
    for (int i = 0; i < N; i++) ok &= ids[i] == (int)v[i];
    CHECK(ok);
    df_free(big);
}

TEST_MAIN(TEST_CASE(test_numeric_and_string_columns),
          TEST_CASE(test_group_ids),
          TEST_CASE(test_fluent_builder),
          TEST_CASE(test_factor_columns),
          TEST_CASE(test_collation),
          TEST_CASE(test_replace_and_errors))
