/* SPDX-License-Identifier: MIT */
#include "grammar/expr.h"
#include "grammar/vec.h"
#include "test.h"

#include <math.h>
#include <string.h>

#define PI_ 3.14159265358979323846

/* Parses `src` and checks its deparse() (expected values from R 4.6's
 * deparse(str2lang(src))). */
static void check_deparse(const char *src, const char *expect)
{
    cc_expr *e;
    char err[200], out[200];
    if (cc_expr_parse(src, &e, err, sizeof err) != 0) {
        CHECK_STR_EQ(err, "");
        return;
    }
    cc_expr_deparse(e, out, sizeof out);
    CHECK_STR_EQ(out, expect);
    cc_expr_free(e);
}

static void check_error(const char *src, const char *expect)
{
    cc_expr *e = NULL;
    char err[200] = "";
    CHECK(cc_expr_parse(src, &e, err, sizeof err) == -1);
    CHECK(e == NULL);
    CHECK_STR_EQ(err, expect);
}

static void test_deparse_like_r(void)
{
    check_deparse("a/b", "a/b");
    check_deparse("a*b", "a * b");
    check_deparse("a^b", "a^b");
    check_deparse("a%%b", "a%%b");
    check_deparse("a%/%b", "a%/%b");
    check_deparse("a==b", "a == b");
    check_deparse("a&b", "a & b");
    check_deparse("a&&b", "a && b");
    check_deparse("-a", "-a");
    check_deparse("!a", "!a");
    check_deparse("- 2^2", "-2^2");
    check_deparse("f(a,b=1)", "f(a, b = 1)");
    check_deparse("(a+b)*c", "(a + b) * c");
    check_deparse("'x'", "\"x\"");
    check_deparse("1e6", "1e+06");
    check_deparse("100000", "1e+05");
    check_deparse("0.1", "0.1");
    check_deparse("1L", "1L");
    check_deparse("`my col`+1", "`my col` + 1");
    check_deparse("TRUE", "TRUE");
    check_deparse("NA", "NA");
    check_deparse("Inf", "Inf");
    check_deparse("a<=b", "a <= b");
    check_deparse("-(-a)", "-(-a)");
    check_deparse("+a", "+a");
    check_deparse("2^-1", "2^-1");
    check_deparse("a|b", "a | b");
    check_deparse("c(1,2)", "c(1, 2)");
    check_deparse("  factor( cyl ) ", "factor(cyl)");
    check_deparse("..count..", "count");
    check_deparse("'say \\\"hi\\\"'", "\"say \\\"hi\\\"\"");
}

/* The tree shape: R's precedence and associativity. */
static void test_precedence(void)
{
    cc_expr *e;
    char err[200];
    /* -2^2 is -(2^2) */
    REQUIRE(cc_expr_parse("-2^2", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_UNARY);
    CHECK_EQ_INT(e->args[0]->kind, CC_EX_BINARY);
    CHECK_EQ_INT(e->args[0]->op, CC_OP_POW);
    cc_expr_free(e);
    /* 2^3^2 is 2^(3^2) */
    REQUIRE(cc_expr_parse("2^3^2", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_POW);
    CHECK_EQ_INT(e->args[0]->kind, CC_EX_NUM);
    CHECK_EQ_INT(e->args[1]->op, CC_OP_POW);
    cc_expr_free(e);
    /* a - b - c is (a - b) - c */
    REQUIRE(cc_expr_parse("a - b - c", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_SUB);
    CHECK_EQ_INT(e->args[0]->op, CC_OP_SUB);
    CHECK_STR_EQ(e->args[1]->str, "c");
    cc_expr_free(e);
    /* a + b * c %% d: %% binds tighter than * */
    REQUIRE(cc_expr_parse("a + b * c %% d", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_ADD);
    CHECK_EQ_INT(e->args[1]->op, CC_OP_MUL);
    CHECK_EQ_INT(e->args[1]->args[1]->op, CC_OP_MOD);
    cc_expr_free(e);
    /* !a == b is !(a == b); x > 1 & y < 2 | z */
    REQUIRE(cc_expr_parse("!a == b", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_NOT);
    CHECK_EQ_INT(e->args[0]->op, CC_OP_EQ);
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("x > 1 & y < 2 | z", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_OR);
    CHECK_EQ_INT(e->args[0]->op, CC_OP_AND);
    CHECK_EQ_INT(e->args[0]->args[0]->op, CC_OP_GT);
    cc_expr_free(e);
    /* -a * b is (-a) * b */
    REQUIRE(cc_expr_parse("-a * b", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->op, CC_OP_MUL);
    CHECK_EQ_INT(e->args[0]->op, CC_OP_NEG);
    cc_expr_free(e);
}

static void test_literals_and_calls(void)
{
    cc_expr *e;
    char err[200];
    REQUIRE(cc_expr_parse("cut_width(displ, width = 0.5, boundary = 0)", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_CALL);
    CHECK_STR_EQ(e->str, "cut_width");
    CHECK_EQ_INT(e->nargs, 3);
    CHECK(e->argnames[0] == NULL);
    CHECK_STR_EQ(e->argnames[1], "width");
    CHECK_NEAR(e->args[1]->num, 0.5, 0);
    CHECK_STR_EQ(e->argnames[2], "boundary");
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("f()", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->nargs, 0);
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("\"a\\tb\"", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_STR);
    CHECK_STR_EQ(e->str, "a\tb");
    cc_expr_free(e);
    REQUIRE(cc_expr_parse(".5e1", &e, err, sizeof err) == 0);
    CHECK_NEAR(e->num, 5, 0);
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("Sepal.Length", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_NAME);
    CHECK_STR_EQ(e->str, "Sepal.Length");
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("NA_character_", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_STR);
    CHECK(e->str == NULL);
    cc_expr_free(e);
    REQUIRE(cc_expr_parse("NULL", &e, err, sizeof err) == 0);
    CHECK_EQ_INT(e->kind, CC_EX_NULL);
    cc_expr_free(e);
}

static void test_parse_errors(void)
{
    check_error("", "unexpected end of the expression at position 1 in \"\"");
    check_error("a +", "unexpected end of the expression at position 4 in \"a +\"");
    check_error("(a", "expected ')' at position 3 in \"(a\"");
    check_error("a)", "unexpected ')' at position 2 in \"a)\"");
    check_error("f(a b)", "expected ',' or ')' at position 5 in \"f(a b)\"");
    check_error("'abc", "unterminated string at position 1 in \"'abc\"");
    check_error("`abc", "unterminated `name` at position 1 in \"`abc\"");
    check_error("a $ b", "unexpected '$' at position 3 in \"a $ b\"");
    check_error("a b", "unexpected 'b' at position 3 in \"a b\"");
    check_error("2x", "unexpected 'x' at position 2 in \"2x\"");
    check_error("a % b", "unexpected '%' at position 3 in \"a % b\"");
    check_error("* 2", "unexpected '*' at position 1 in \"* 2\"");
}

/* A small frame: x numeric with NA, s strings with NA, f a factor with its
 * own level order, d dates. */
static DataFrame *frame(void)
{
    return df_new()
        ->col_d("x", (double[]){ -5, 0, 2.5, NAN, 10 }, 5)
        ->col_s("s", (const char *[]){ "b", "B", "a", NULL, "1" }, 5)
        ->col_f("f", (const char *[]){ "lo", "hi", "lo", "mid", NULL }, 5,
                .levels = (const char *[]){ "lo", "mid", "hi" }, .nlevels = 3)
        ->col_date("d", (const char *[]){ "2024-01-01", "2024-02-29", "2024-03-01", NULL, "1970-01-02" }, 5)
        ->$$;
}

/* Evaluates against the frame; numeric results are compared with `want`
 * (NaN = NA expected). */
static void check_num(DataFrame *df, const char *src, const double *want)
{
    cc_vec v;
    char err[200] = "";
    if (cc_eval_aes(df, src, &v, err, sizeof err) != 0) {
        CHECK_STR_EQ(err, "");
        return;
    }
    CHECK_EQ_INT(v.kind, CC_VEC_NUM);
    if (v.kind == CC_VEC_NUM)
        for (int i = 0; i < 5; i++) {
            if (want[i] != want[i]) CHECK(v.num[i] != v.num[i]);
            else if (isinf(want[i])) CHECK(v.num[i] == want[i]);
            else CHECK_NEAR(v.num[i], want[i], 1e-12 * fabs(want[i]));
        }
    cc_vec_free(&v);
}

/* Discrete results: the label of each row ("NA" for NA), comma-separated,
 * then " | " and the levels. */
static void check_disc(DataFrame *df, const char *src, const char *want)
{
    cc_vec v;
    char err[200] = "", got[400] = "";
    if (cc_eval_aes(df, src, &v, err, sizeof err) != 0) {
        CHECK_STR_EQ(err, "");
        return;
    }
    CHECK_EQ_INT(v.kind, CC_VEC_DISC);
    if (v.kind == CC_VEC_DISC) {
        for (int i = 0; i < v.n; i++) {
            const char *l = cc_vec_label(&v, i);
            strcat(got, i ? "," : "");
            strcat(got, l ? l : "NA");
        }
        strcat(got, " |");
        for (int k = 0; k < v.nlevels; k++) {
            strcat(got, " ");
            strcat(got, v.levels[k]);
        }
    }
    CHECK_STR_EQ(got, want);
    cc_vec_free(&v);
}

static void check_eval_error(DataFrame *df, const char *src, const char *want)
{
    cc_vec v;
    char err[200] = "";
    CHECK(cc_eval_aes(df, src, &v, err, sizeof err) == -1);
    CHECK_STR_EQ(err, want);
}

/* Expected values: R 4.6 on the same data. */
static void test_eval_arithmetic(void)
{
    DataFrame *df = frame();
    check_num(df, "x * 2 + 1", (double[]){ -9, 1, 6, NAN, 21 });
    check_num(df, "-x^2", (double[]){ -25, 0, -6.25, NAN, -100 });
    check_num(df, "x / 0", (double[]){ -INFINITY, NAN, INFINITY, NAN, INFINITY });
    check_num(df, "x %% 3", (double[]){ 1, 0, 2.5, NAN, 1 });
    check_num(df, "x %% -3", (double[]){ -2, 0, -0.5, NAN, -2 });
    check_num(df, "x %/% 3", (double[]){ -2, 0, 0, NAN, 3 });
    check_num(df, "x %/% 0", (double[]){ -INFINITY, NAN, INFINITY, NAN, INFINITY });
    check_num(df, "x^0", (double[]){ 1, 1, 1, 1, 1 });           /* NA^0 is 1 */
    check_num(df, "1^x", (double[]){ 1, 1, 1, 1, 1 });           /* 1^NA is 1 */
    check_num(df, "2^-1 * (x - 1)", (double[]){ -3, -0.5, 0.75, NAN, 4.5 });
    check_num(df, "(x > 0) + 0", (double[]){ 0, 0, 1, NAN, 1 }); /* logicals count as 0 / 1 */
    check_num(df, "pi", (double[]){ PI_, PI_, PI_, PI_, PI_ });
    check_num(df, "3", (double[]){ 3, 3, 3, 3, 3 });
    df_free(df);
}

static void test_eval_dates(void)
{
    DataFrame *df = frame();
    cc_vec v;
    char err[200];
    /* a date plus days stays a date; a difference of dates does not */
    REQUIRE(cc_eval_aes(df, "d + 1", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.time_kind, 1);
    CHECK_NEAR(v.num[4], 2, 0);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(df, "d - d", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.time_kind, 0);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(df, "d * 2", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.time_kind, 0);
    cc_vec_free(&v);
    df_free(df);
}

static void test_eval_comparisons(void)
{
    DataFrame *df = frame();
    /* logical results are discrete with levels FALSE, TRUE (those present) */
    check_disc(df, "x > 0", "FALSE,FALSE,TRUE,NA,TRUE | FALSE TRUE");
    check_disc(df, "x >= 0 & x <= 5", "FALSE,TRUE,TRUE,NA,FALSE | FALSE TRUE");
    check_disc(df, "x < 0 | x > 5", "TRUE,FALSE,FALSE,NA,TRUE | FALSE TRUE");
    check_disc(df, "!(x == 0)", "TRUE,FALSE,TRUE,NA,TRUE | FALSE TRUE");
    check_disc(df, "x != 2.5", "TRUE,TRUE,FALSE,NA,TRUE | FALSE TRUE");
    /* NA & FALSE is FALSE, NA | TRUE is TRUE */
    check_disc(df, "x > 0 & FALSE", "FALSE,FALSE,FALSE,FALSE,FALSE | FALSE");
    check_disc(df, "x > 0 | TRUE", "TRUE,TRUE,TRUE,TRUE,TRUE | TRUE");
    check_disc(df, "x > 0 && x < 5", "FALSE,FALSE,TRUE,NA,FALSE | FALSE TRUE");
    /* strings: == exactly; < by collation (lower case first); numbers
     * compare as strings against them */
    check_disc(df, "s == \"b\"", "TRUE,FALSE,FALSE,NA,FALSE | FALSE TRUE");
    check_disc(df, "s < \"b\"", "FALSE,FALSE,TRUE,NA,TRUE | FALSE TRUE");
    check_disc(df, "s < 'B'", "TRUE,FALSE,TRUE,NA,TRUE | FALSE TRUE");
    check_disc(df, "s == 1", "FALSE,FALSE,FALSE,NA,TRUE | FALSE TRUE");
    check_disc(df, "f == 'lo'", "TRUE,FALSE,TRUE,FALSE,NA | FALSE TRUE");
    check_disc(df, "f != s", "TRUE,TRUE,TRUE,NA,NA | TRUE");
    df_free(df);
}

static void test_eval_values(void)
{
    DataFrame *df = frame();
    /* a string column stays discrete; a factor keeps its levels; a string
     * constant is one level */
    check_disc(df, "(s)", "b,B,a,NA,1 | 1 a b B");
    check_disc(df, "(f)", "lo,hi,lo,mid,NA | lo mid hi");
    check_disc(df, "\"fixed\"", "fixed,fixed,fixed,fixed,fixed | fixed");
    check_disc(df, "TRUE", "TRUE,TRUE,TRUE,TRUE,TRUE | TRUE");
    check_disc(df, "NA", "NA,NA,NA,NA,NA |");
    df_free(df);
}

static void test_eval_errors(void)
{
    DataFrame *df = frame();
    check_eval_error(df, "s + 1", "non-numeric argument to binary operator (character + numeric)");
    check_eval_error(df, "f * x", "non-numeric argument to binary operator (factor * numeric)");
    check_eval_error(df, "f < 'b'", "'<' is not meaningful for factors");
    check_eval_error(df, "s & TRUE", "operations are possible only for numeric or logical types (character in &)");
    check_eval_error(df, "-s", "invalid argument to unary operator (character)");
    check_eval_error(df, "!f", "invalid argument type (factor) to !");
    check_eval_error(df, "y + 1", "column \"y\" not found in the data");
    check_eval_error(df, "nope(x)", "could not find function \"nope\"");
    check_eval_error(df, "NULL", "the expression is NULL");
    check_eval_error(df, "x +", "unexpected end of the expression at position 4 in \"x +\"");
    df_free(df);
}

TEST_MAIN(TEST_CASE(test_deparse_like_r),
          TEST_CASE(test_precedence),
          TEST_CASE(test_literals_and_calls),
          TEST_CASE(test_parse_errors),
          TEST_CASE(test_eval_arithmetic),
          TEST_CASE(test_eval_dates),
          TEST_CASE(test_eval_comparisons),
          TEST_CASE(test_eval_values),
          TEST_CASE(test_eval_errors))
