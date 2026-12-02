/* SPDX-License-Identifier: MIT */
#include "cyplot.h"
#include "test.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_types_and_na(void)
{
    cyplot_clear_error();
    DataFrame *df = read_csv(.text = "x,name,y,allna\n"
                                     "1,alpha,2.5,NA\n"
                                     " 2 ,beta,,\n"
                                     "-3e2,NA,-Inf,NA\n"
                                     "4.25,,1e-3,\n");
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 4);
    CHECK_EQ_INT(cy_df_ncol(df), 4);
    CHECK_EQ_INT(cy_df_type(df, 0), CY_COL_NUM);
    CHECK_EQ_INT(cy_df_type(df, 1), CY_COL_STR);
    CHECK_EQ_INT(cy_df_type(df, 2), CY_COL_NUM);
    CHECK_EQ_INT(cy_df_type(df, 3), CY_COL_NUM); /* all NA -> numeric NA */
    const double *x = cy_df_num(df, 0), *y = cy_df_num(df, 2);
    CHECK_NEAR(x[1], 2, 0);                      /* surrounding spaces ok */
    CHECK_NEAR(x[2], -300, 0);
    CHECK_NEAR(x[3], 4.25, 0);
    CHECK(cy_is_na(y[1]));                       /* empty numeric -> NA */
    CHECK(isinf(y[2]) && y[2] < 0);
    CHECK_NEAR(y[3], 0.001, 1e-18);
    const char *const *s = cy_df_str(df, 1);
    CHECK(s[2] == NULL);                         /* "NA" -> NA */
    CHECK_STR_EQ(s[3], "");                      /* empty string stays "" */
    df_free(df);
}

static void test_quoting_and_line_endings(void)
{
    cyplot_clear_error();
    DataFrame *df = read_csv(.text = "\xEF\xBB\xBF" "id,text,n\r\n"
                                     "1,\"a, b\",\"10\"\r\n"
                                     "\r\n"
                                     "2,\"she said \"\"hi\"\"\",20\r\n"
                                     "3,\"two\nlines\",30\r\n"
                                     "4,plain,40");      /* no final newline */
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 4);
    CHECK_STR_EQ(cy_df_name(df, 0), "id"); /* BOM stripped */
    const char *const *t = cy_df_str(df, 1);
    CHECK_STR_EQ(t[0], "a, b");
    CHECK_STR_EQ(t[1], "she said \"hi\"");
    CHECK_STR_EQ(t[2], "two\nlines");
    CHECK_STR_EQ(t[3], "plain");
    CHECK_EQ_INT(cy_df_type(df, 2), CY_COL_NUM); /* quoted "10" is a number */
    CHECK_NEAR(cy_df_num(df, 2)[0], 10, 0);
    df_free(df);
}

static void test_options(void)
{
    cyplot_clear_error();
    /* no header, custom separator and NA strings */
    DataFrame *df = read_csv(.text = "1;x;-\n2;y;3,5\n", .sep = ';', .no_header = 1,
                             .na = (const char *[]){ "-", NULL });
    REQUIRE(!cyplot_failed(df));
    CHECK_STR_EQ(cy_df_name(df, 0), "V1");
    CHECK_STR_EQ(cy_df_name(df, 2), "V3");
    CHECK_EQ_INT(cy_df_type(df, 2), CY_COL_STR); /* "3,5" is not a number */
    CHECK(cy_df_str(df, 2)[0] == NULL);          /* "-" -> NA */
    df_free(df);

    /* header one field short: first column holds row names */
    df = read_csv(.text = "mpg,cyl\nMazda RX4,21,6\nDatsun 710,22.8,4\n");
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_ncol(df), 2);
    CHECK_STR_EQ(cy_df_rowname(df, 1), "Datsun 710");
    CHECK_NEAR(cy_df_num(df, 0)[1], 22.8, 0);
    df_free(df);

    /* strings as factors */
    df = read_csv(.text = "g\nb\na\nb\n", .strings_as_factors = 1);
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_type(df, 0), CY_COL_FACTOR);
    CHECK_STR_EQ(cy_df_level(df, 0, 0), "a");
    CHECK_EQ_INT(cy_df_codes(df, 0)[0], 1);
    df_free(df);

    /* header only, and empty input */
    df = read_csv(.text = "a,b\n");
    CHECK_EQ_INT(cy_df_ncol(df), 2);
    CHECK_EQ_INT(cy_df_nrow(df), 0);
    df_free(df);
    df = read_csv(.text = "");
    CHECK(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_ncol(df), 0);
    df_free(df);
}

static void test_file_and_errors(void)
{
    cyplot_clear_error();
    const char *path = CYPLOT_TEST_OUTPUT_DIR "/test.csv";
    FILE *f = fopen(path, "wb");
    REQUIRE(f != NULL);
    fputs("a,b\n", f);
    for (int i = 0; i < 5000; i++) fprintf(f, "%d,s%d\n", i, i % 7); /* > 64 KiB */
    fclose(f);
    DataFrame *df = read_csv(path);
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_nrow(df), 5000);
    CHECK_NEAR(cy_df_num(df, 0)[4999], 4999, 0);
    CHECK_STR_EQ(cy_df_str(df, 1)[4999], "s1");
    df_free(df);

    df = read_csv(CYPLOT_TEST_OUTPUT_DIR "/does_not_exist.csv");
    CHECK(cyplot_failed(df));
    CHECK(strstr(cyplot_last_error(), "cannot open") != NULL);
    df_free(df);
    cyplot_clear_error();

    df = read_csv(.text = "a,b\n1,2\n3\n");
    CHECK(cyplot_failed(df));
    CHECK_STR_EQ(cyplot_last_error(), "DataFrame: read_csv(text): line 3 has 1 fields, expected 2");
    df_free(df);
    cyplot_clear_error();

    df = read_csv(.text = "a\n\"open\n");
    CHECK(cyplot_failed(df));
    CHECK(strstr(cyplot_last_error(), "unterminated quoted field") != NULL);
    df_free(df);
    cyplot_clear_error();

    df = df_from_csv(); /* neither path nor text */
    CHECK(cyplot_failed(df));
    df_free(df);
    cyplot_clear_error();
}

static void test_date_columns(void)
{
    cyplot_clear_error();
    DataFrame *df = read_csv(.text = "day,when,mixed,num\n"
                                     "2024-01-15,2024-01-15 08:30:00,2024-01-15,1\n"
                                     "NA,2024-01-16T12:00:00Z,soon,2\n"
                                     "1999-12-31,,2024-01-17,3\n");
    REQUIRE(!cyplot_failed(df));
    CHECK_EQ_INT(cy_df_type(df, 0), CY_COL_DATE);
    CHECK_EQ_INT(cy_df_type(df, 1), CY_COL_DATETIME);
    CHECK_EQ_INT(cy_df_type(df, 2), CY_COL_STR); /* not every value is a date */
    CHECK_EQ_INT(cy_df_type(df, 3), CY_COL_NUM);
    CHECK_NEAR(cy_df_num(df, 0)[0], 19737, 0);
    CHECK(cy_is_na(cy_df_num(df, 0)[1]));
    CHECK_NEAR(cy_df_num(df, 0)[2], 10956, 0);
    CHECK_NEAR(cy_df_num(df, 1)[1], 19738 * 86400.0 + 12 * 3600, 0);
    CHECK(cy_is_na(cy_df_num(df, 1)[2]));
    df_free(df);
}

TEST_MAIN(TEST_CASE(test_date_columns),
          TEST_CASE(test_types_and_na),
          TEST_CASE(test_quoting_and_line_endings),
          TEST_CASE(test_options),
          TEST_CASE(test_file_and_errors))
