/* SPDX-License-Identifier: MIT */
#include "grammar/vec.h"
#include "scale/format.h"
#include "test.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Expected strings are what R prints for format(x) / as.character(x). */
static void check_format(const double *x, int n, const char *const *expect)
{
    char out[8][CY_NUMBUF];
    cy_format_numbers(x, n, 7, out);
    for (int i = 0; i < n; i++) CHECK_STR_EQ(out[i], expect[i]);
}

static void test_r_number_format(void)
{
    check_format((double[]){ 10, 15, 20 }, 3, (const char *[]){ "10", "15", "20" });
    check_format((double[]){ 2.5, 5, 7.5 }, 3, (const char *[]){ "2.5", "5.0", "7.5" });
    check_format((double[]){ 0, 0.25, 0.5, 0.75, 1 }, 5,
                 (const char *[]){ "0.00", "0.25", "0.50", "0.75", "1.00" });
    check_format((double[]){ 1e6, 2e6, 3e6 }, 3, (const char *[]){ "1e+06", "2e+06", "3e+06" });
    check_format((double[]){ 0, 1e6, 2e6 }, 3, (const char *[]){ "0e+00", "1e+06", "2e+06" });
    check_format((double[]){ 1e5 }, 1, (const char *[]){ "1e+05" });
    check_format((double[]){ 123456 }, 1, (const char *[]){ "123456" });
    check_format((double[]){ -1, 0.5 }, 2, (const char *[]){ "-1.0", "0.5" });
    check_format((double[]){ 0.001, 0.002 }, 2, (const char *[]){ "0.001", "0.002" });
    check_format((double[]){ 1e-5 }, 1, (const char *[]){ "1e-05" });
    check_format((double[]){ 1.5, NAN, INFINITY, -INFINITY }, 4,
                 (const char *[]){ "1.5", "NA", "Inf", "-Inf" });
    check_format((double[]){ 1.5e6, 2.25e6 }, 2, (const char *[]){ "1500000", "2250000" });
    /* floating-point noise from break computations disappears at 7 digits */
    check_format((double[]){ 0.1 + 0.2, 0.6000000000000001 }, 2, (const char *[]){ "0.3", "0.6" });

    char b[CY_NUMBUF];
    cy_format_number(0.1 + 0.2, b);  CHECK_STR_EQ(b, "0.3");
    cy_format_number(1.0 / 3, b);    CHECK_STR_EQ(b, "0.333333333333333");
    cy_format_number(4, b);          CHECK_STR_EQ(b, "4");
    cy_format_number(1e-20, b);      CHECK_STR_EQ(b, "1e-20");
    cy_format_number(-2.875, b);     CHECK_STR_EQ(b, "-2.875");
}

/* printf rounding of exact halves, made portable (R / glibc: to even) */
static void check_g(double x, int sig, const char *want)
{
    char b[48];
    snprintf(b, sizeof b, "%.*g", sig, cy_tie_even(x, sig));
    CHECK_STR_EQ(b, want);
}

static void test_tie_even(void)
{
    check_g(17.25, 3, "17.2");
    check_g(17.35, 3, "17.4"); /* 17.35 is not exact: plain rounding */
    check_g(0.25, 1, "0.2");
    check_g(0.75, 1, "0.8");
    check_g(2.5, 1, "2");
    check_g(3.5, 1, "4");
    check_g(-2.5, 1, "-2");
    check_g(0.125, 2, "0.12");
    check_g(0.375, 2, "0.38");
    check_g(1250, 2, "1.2e+03");
    check_g(1350, 2, "1.4e+03");
    check_g(0.15, 1, "0.1"); /* below the half in binary */
    check_g(2.675, 3, "2.67");
    check_g(1e300, 3, "1e+300");
    check_g(0, 3, "0");
}

static void test_eval_columns(void)
{
    DataFrame *df = mtcars->$$;
    char err[200];
    cy_vec v;
    REQUIRE(cy_eval_aes(df, "wt", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.kind, CY_VEC_NUM);
    CHECK_NEAR(v.num[0], 2.62, 0);
    cy_vec_free(&v);

    /* factor(numeric): numeric level order, as.character labels */
    REQUIRE(cy_eval_aes(df, " factor( cyl ) ", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.kind, CY_VEC_DISC);
    CHECK_EQ_INT(v.nlevels, 3);
    CHECK_STR_EQ(v.levels[0], "4");
    CHECK_STR_EQ(v.levels[2], "8");
    CHECK_STR_EQ(cy_vec_label(&v, 0), "6"); /* Mazda RX4 */
    CHECK(v.is_factor);
    cy_vec_free(&v);

    REQUIRE(cy_eval_aes(df, "factor(wt)", &v, err, sizeof err) == 0);
    CHECK_STR_EQ(v.levels[0], "1.513");
    cy_vec_free(&v);

    CHECK_EQ_INT(cy_eval_aes(df, "weight", &v, err, sizeof err), -1);
    CHECK_STR_EQ(err, "column \"weight\" not found in the data");
    CHECK_EQ_INT(cy_eval_aes(NULL, "wt", &v, err, sizeof err), -1);
    df_free(df);

    /* character column: sorted levels; factor column: its own levels */
    df = mpg->$$;
    REQUIRE(cy_eval_aes(df, "class", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.nlevels, 7);
    CHECK_STR_EQ(v.levels[0], "2seater");
    CHECK_STR_EQ(v.levels[6], "suv");
    CHECK_STR_EQ(cy_vec_label(&v, 0), "compact");
    CHECK(!v.is_factor);
    cy_vec_free(&v);
    df_free(df);

    df = iris->$$;
    REQUIRE(cy_eval_aes(df, "Species", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.nlevels, 3);
    CHECK_STR_EQ(cy_vec_label(&v, 149), "virginica");
    cy_vec copy, sub;
    REQUIRE(cy_vec_copy(&copy, &v) == 0);
    int idx[2] = { 149, 0 };
    REQUIRE(cy_vec_subset(&sub, &v, idx, 2) == 0);
    CHECK_STR_EQ(cy_vec_label(&sub, 1), "setosa");
    CHECK_STR_EQ(cy_vec_label(&copy, 75), "versicolor");
    cy_vec_free(&v);
    cy_vec_free(&copy);
    cy_vec_free(&sub);
    df_free(df);
}

static void test_eval_dates(void)
{
    DataFrame *df = economics;
    cy_vec v;
    char err[128];
    REQUIRE(cy_eval_aes(df, "date", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.kind, CY_VEC_NUM);
    CHECK_EQ_INT(v.time_kind, 1);
    CHECK_NEAR(v.num[0], -915, 0);
    cy_vec sub;
    int idx[2] = { 573, 0 };
    REQUIRE(cy_vec_subset(&sub, &v, idx, 2) == 0);
    CHECK_EQ_INT(sub.time_kind, 1); /* the tag survives subsetting */
    cy_vec_free(&sub);
    cy_vec_free(&v);
    REQUIRE(cy_eval_aes(df, "factor(date)", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.kind, CY_VEC_DISC);
    CHECK_STR_EQ(cy_vec_label(&v, 0), "1967-07-01");
    cy_vec_free(&v);
    df_free(df);
}

TEST_MAIN(TEST_CASE(test_eval_dates),
          TEST_CASE(test_tie_even),
          TEST_CASE(test_r_number_format),
          TEST_CASE(test_eval_columns))
