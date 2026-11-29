/* SPDX-License-Identifier: MIT */
#include "grammar/expr.h"
#include "grammar/vec.h"
#include "test.h"

#include <math.h>
#include <stdio.h>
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
    if (!strstr(want, " |")) got[strcspn(got, "|") - 1] = 0; /* rows only */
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

/* Expected values: R 4.6 / ggplot2 4.0.4 */
static void test_functions_math(void)
{
    DataFrame *df = frame();
    check_num(df, "log(x)", (double[]){ NAN, -INFINITY, 0.916290731874155, NAN, 2.30258509299405 });
    check_num(df, "log(x + 6, 10)", (double[]){ 0, 0.778151250383644, 0.929418925714293, NAN, 1.20411998265592 });
    check_num(df, "log(base = 2, x = abs(x) + 6)", (double[]){ 3.4594316186373, 2.58496250072116, 3.08746284125034, NAN, 4 });
    check_num(df, "sqrt(x)", (double[]){ NAN, 0, 1.58113883008419, NAN, 3.16227766016838 });
    check_num(df, "exp(x / 10)", (double[]){ 0.606530659712633, 1, 1.28402541668774, NAN, 2.71828182845905 });
    check_num(df, "abs(x)", (double[]){ 5, 0, 2.5, NAN, 10 });
    check_num(df, "log10(abs(x)) + log2(8) + floor(-0.5) + ceiling(0.2)",
              (double[]){ 3.69897000433602, -INFINITY, 3.39794000867204, NAN, 4 });
    check_num(df, "round(x / 4)", (double[]){ -1, 0, 1, NAN, 2 }); /* -1.25, 0.625, 2.5: halves to even */
    check_num(df, "round(x / 3, 2)", (double[]){ -1.67, 0, 0.83, NAN, 3.33 });
    check_num(df, "seq_along(x)", (double[]){ 1, 2, 3, 4, 5 });
    check_num(df, "x - mean(x, na.rm = TRUE)", (double[]){ -6.875, -1.875, 0.625, NAN, 8.125 });
    check_num(df, "x / max(x, na.rm = TRUE) + min(1, 2) + sum(c(1, 2))", (double[]){ 3.5, 4, 4.25, NAN, 5 });
    check_num(df, "max(x) + x", (double[]){ NAN, NAN, NAN, NAN, NAN });
    check_num(df, "ifelse(x > 0, x, -x)", (double[]){ 5, 0, 2.5, NAN, 10 });
    check_num(df, "as.numeric(f)", (double[]){ 1, 3, 1, 2, NAN });
    check_num(df, "as.numeric(s)", (double[]){ NAN, NAN, NAN, NAN, 1 });
    check_num(df, "as.numeric(x > 0)", (double[]){ 0, 0, 1, NAN, 1 });
    df_free(df);
}

static void test_functions_factor(void)
{
    DataFrame *df = frame();
    check_disc(df, "factor(x)", "-5,0,2.5,NA,10 | -5 0 2.5 10");
    check_disc(df, "factor(s)", "b,B,a,NA,1 | 1 a b B");
    check_disc(df, "factor(f == 'lo')", "TRUE,FALSE,TRUE,FALSE,NA | FALSE TRUE");
    check_disc(df, "factor(ifelse(f == 'mid', NA, f))", "1,3,1,NA,NA | 1 3"); /* ifelse gives codes */
    check_disc(df, "factor(s, levels = c('B', 'b'))", "b,B,NA,NA,NA | B b");
    check_disc(df, "factor(x > 0, levels = c(TRUE, FALSE), labels = c('pos', 'not'))",
               "not,not,pos,NA,pos | pos not");
    check_disc(df, "as.factor(d)",
               "2024-01-01,2024-02-29,2024-03-01,NA,1970-01-02 | 1970-01-02 2024-01-01 2024-02-29 2024-03-01");
    check_disc(df, "as.character(d + 1)", "2024-01-02,2024-03-01,2024-03-02,NA,1970-01-03");
    check_disc(df, "as.character(x * 1)", "-5,0,2.5,NA,10");
    check_disc(df, "ifelse(x > 0, 'pos', 'neg')", "neg,neg,pos,NA,pos | neg pos");
    check_disc(df, "paste('a', x)", "a -5,a 0,a 2.5,a NA,a 10");
    check_disc(df, "paste(f, s, sep = '-')", "lo-b,hi-B,lo-a,mid-NA,NA-1");
    check_disc(df, "paste0('n=', seq_along(x))", "n=1,n=2,n=3,n=4,n=5");
    check_disc(df, "is.na(x) | is.na(s)", "FALSE,FALSE,FALSE,TRUE,FALSE | FALSE TRUE");
    df_free(df);

    /* factor() of a factor drops unused levels (no special case any more) */
    DataFrame *g = df_new()
                       ->col_f("f", (const char *[]){ "z", "x", "z" }, 3,
                               .levels = (const char *[]){ "z", "y", "x" }, .nlevels = 3)
                       ->$$;
    check_disc(g, "factor(f)", "z,x,z | z x");
    check_disc(g, " factor( f ) ", "z,x,z | z x");
    check_disc(g, "f", "z,x,z | z y x");
    df_free(g);
}

static void check_levels(const cc_vec *v, const char *const *want, int n)
{
    CHECK_EQ_INT(v->nlevels, n);
    for (int k = 0; k < n && k < v->nlevels; k++) CHECK_STR_EQ(v->levels[k], want[k]);
}

static void test_functions_cut_width(void)
{
    DataFrame *mpg_df = mpg;
    cc_vec v;
    char err[200];
    REQUIRE(cc_eval_aes(mpg_df, "cut_width(displ, 1)", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.kind, CC_VEC_DISC);
    check_levels(&v, (const char *[]){ "[1.5,2.5]", "(2.5,3.5]", "(3.5,4.5]", "(4.5,5.5]", "(5.5,6.5]", "(6.5,7.5]" }, 6);
    const char *first[] = { "[1.5,2.5]", "[1.5,2.5]", "[1.5,2.5]", "[1.5,2.5]",
                            "(2.5,3.5]", "(2.5,3.5]", "(2.5,3.5]", "[1.5,2.5]" };
    for (int i = 0; i < 8; i++) CHECK_STR_EQ(cc_vec_label(&v, i), first[i]);
    cc_vec_free(&v);

    REQUIRE(cc_eval_aes(mpg_df, "cut_width(displ, 0.5, boundary = 0)", &v, err, sizeof err) == 0);
    check_levels(&v, (const char *[]){ "[1.5,2]", "(2,2.5]", "(2.5,3]", "(3,3.5]", "(3.5,4]", "(4,4.5]",
                                       "(4.5,5]", "(5,5.5]", "(5.5,6]", "(6,6.5]", "(6.5,7]" }, 11);
    cc_vec_free(&v);

    REQUIRE(cc_eval_aes(mpg_df, "cut_width(displ, 1, center = 0, closed = 'left')", &v, err, sizeof err) == 0);
    check_levels(&v, (const char *[]){ "[1.5,2.5)", "[2.5,3.5)", "[3.5,4.5)", "[4.5,5.5)", "[5.5,6.5)", "[6.5,7.5]" }, 6);
    cc_vec_free(&v);

    REQUIRE(cc_eval_aes(mpg_df, "cut_width(hwy, 5)", &v, err, sizeof err) == 0);
    check_levels(&v, (const char *[]){ "[7.5,12.5]", "(12.5,17.5]", "(17.5,22.5]", "(22.5,27.5]",
                                       "(27.5,32.5]", "(32.5,37.5]", "(37.5,42.5]", "(42.5,47.5]" }, 8);
    cc_vec_free(&v);
    df_free(mpg_df);

    /* label digits grow until neighbours differ; %g notation */
    DataFrame *df = df_new()
                        ->col_d("small", (double[]){ 0.001, 0.0123, 0.0456 }, 3)
                        ->col_d("big", (double[]){ 1000, 25000, 123456 }, 3)
                        ->$$;
    REQUIRE(cc_eval_aes(df, "cut_width(small, 0.01)", &v, err, sizeof err) == 0);
    check_levels(&v, (const char *[]){ "[-0.005,0.005]", "(0.005,0.015]", "(0.015,0.025]",
                                       "(0.025,0.035]", "(0.035,0.045]", "(0.045,0.055]" }, 6);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(df, "cut_width(big, 20000)", &v, err, sizeof err) == 0);
    check_levels(&v, (const char *[]){ "[-1e+04,1e+04]", "(1e+04,3e+04]", "(3e+04,5e+04]", "(5e+04,7e+04]",
                                       "(7e+04,9e+04]", "(9e+04,1.1e+05]", "(1.1e+05,1.3e+05]" }, 7);
    cc_vec_free(&v);
    df_free(df);
}

static void test_function_errors(void)
{
    DataFrame *df = frame();
    check_eval_error(df, "sqrt(s)", "sqrt(): non-numeric argument (character)");
    check_eval_error(df, "sqrt()", "sqrt(): argument \"x\" is missing, with no default");
    check_eval_error(df, "sqrt(x, 2)", "sqrt(): unused argument (2)");
    check_eval_error(df, "log(x, bse = 2)", "log(): unused argument (bse = ...)");
    check_eval_error(df, "log(x, base = 2, base = 3)",
                     "log(): formal argument \"base\" matched by multiple actual arguments");
    check_eval_error(df, "cut_width(x)", "cut_width(): argument \"width\" is missing, with no default");
    check_eval_error(df, "cut_width(x, 1, center = 0, boundary = 0)",
                     "cut_width(): only one of boundary and center may be specified");
    check_eval_error(df, "cut_width(x, -1)", "cut_width(): width must be a positive number");
    check_eval_error(df, "cut_width(x, 1, closed = 'both')",
                     "cut_width(): closed must be \"right\" or \"left\", not \"both\"");
    check_eval_error(df, "factor(s, levels = c('a', 'a'))", "factor level [2] is duplicated");
    check_eval_error(df, "x + c(1, 2)", "'+': lengths differ (5 and 2)");
    check_eval_error(df, "c(1, 2)", "the expression has 2 values for 5 rows");
    check_eval_error(df, "ifelse(s, 1, 2)", "ifelse(): the test must be logical, not character");
    df_free(df);
}

/* ------------------------------------------------------------------------ */
/* R reference: tools/expr_reference.R                                       */
/* ------------------------------------------------------------------------ */

typedef struct {
    const char *data, *expr;
    int kind, n;
    const double *num;
    const char *labels, *levels;
} expr_ref;

static const expr_ref EXPR_REF[] = {
#include "expr_reference.inc"
};

/* The i-th field of a \037-separated list into out ("\036" = NA). */
static void field(const char *list, int i, char *out, size_t sz)
{
    const char *p = list;
    for (int k = 0; k < i && p; k++) {
        p = strchr(p, '\037');
        if (p) p++;
    }
    if (!p) {
        snprintf(out, sz, "<missing>");
        return;
    }
    size_t n = strcspn(p, "\037");
    if (n >= sz) n = sz - 1;
    memcpy(out, p, n);
    out[n] = 0;
}

static int count_fields(const char *list)
{
    if (!*list) return 0;
    int n = 1;
    for (const char *p = list; *p; p++) n += *p == '\037';
    return n;
}

static void test_r_reference(void)
{
    DataFrame *small = frame(), *mt = mtcars;
    char err[200], want[128];
    for (size_t t = 0; t < sizeof EXPR_REF / sizeof *EXPR_REF; t++) {
        const expr_ref *r = &EXPR_REF[t];
        DataFrame *df = !strcmp(r->data, "mtcars") ? mt : small;
        cc_vec v;
        if (cc_eval_aes(df, r->expr, &v, err, sizeof err) != 0) {
            CHECK_STR_EQ(r->expr, err); /* shows the expression and the error */
            continue;
        }
        int ok = v.n == r->n && (int)v.kind == r->kind;
        if (ok && r->kind == 1) {
            for (int i = 0; i < r->n && ok; i++) {
                double a = v.num[i], b = r->num[i];
                if (b != b) ok = a != a;
                else if (isinf(b)) ok = a == b;
                else ok = fabs(a - b) <= 1e-13 * fmax(1, fabs(b));
                if (!ok) printf("  %s row %d: %.17g, R %.17g\n", r->expr, i + 1, a, b);
            }
        } else if (ok) {
            for (int i = 0; i < r->n && ok; i++) {
                field(r->labels, i, want, sizeof want);
                const char *got = cc_vec_label(&v, i);
                ok = !strcmp(want, "\036") ? got == NULL : got && !strcmp(got, want);
                if (!ok) printf("  %s row %d: \"%s\", R \"%s\"\n", r->expr, i + 1, got ? got : "NA", want);
            }
            int nl = count_fields(r->levels);
            ok = ok && v.nlevels == nl;
            for (int k = 0; k < nl && ok; k++) {
                field(r->levels, k, want, sizeof want);
                ok = !strcmp(v.levels[k], want);
                if (!ok) printf("  %s level %d: \"%s\", R \"%s\"\n", r->expr, k + 1, v.levels[k], want);
            }
        }
        if (!ok) printf("  mismatch: %s (kind %d/%d, n %d/%d)\n", r->expr, (int)v.kind, r->kind, v.n, r->n);
        CHECK(ok);
        cc_vec_free(&v);
    }
    df_free(small);
    df_free(mt);
}

/* ------------------------------------------------------------------------ */
/* Robustness                                                                */
/* ------------------------------------------------------------------------ */

static unsigned fuzz_next(unsigned *st)
{
    *st = *st * 1103515245u + 12345u;
    return *st >> 16;
}

/* A random well-formed expression (operands, operators, known calls). */
static void fuzz_gen(unsigned *st, int depth, char *out, size_t sz)
{
    static const char *const leaves[] = { "x", "s", "f", "d", "1", "2.5", "0", "-1", "'a'", "\"b\"", "TRUE",
                                          "NA", "Inf", "pi", "NULL", "y", "..x..", "`x`" };
    static const char *const ops[] = { " + ", " - ", " * ", " / ", "^", " %% ", " %/% ", " == ", " != ",
                                       " < ", " >= ", " & ", " | " };
    static const char *const fn1[] = { "log", "sqrt", "abs", "factor", "is.na", "as.numeric", "as.character",
                                       "round", "max", "seq_along", "paste", "c", "exp", "floor", "nope" };
    char a[256], b[256];
    unsigned r = fuzz_next(st) % 10;
    if (depth <= 0 || r < 3) {
        snprintf(out, sz, "%s", leaves[fuzz_next(st) % (sizeof leaves / sizeof *leaves)]);
    } else if (r < 6) {
        fuzz_gen(st, depth - 1, a, sizeof a);
        fuzz_gen(st, depth - 1, b, sizeof b);
        snprintf(out, sz, "%.250s%s%.250s", a, ops[fuzz_next(st) % (sizeof ops / sizeof *ops)], b);
    } else if (r == 6) {
        fuzz_gen(st, depth - 1, a, sizeof a);
        snprintf(out, sz, "%s(%.250s)", fuzz_next(st) % 2 ? "-" : "!", a);
    } else if (r == 7) {
        fuzz_gen(st, depth - 1, a, sizeof a);
        snprintf(out, sz, "(%.250s)", a);
    } else if (r == 8) {
        fuzz_gen(st, depth - 1, a, sizeof a);
        snprintf(out, sz, "%s(%.250s)", fn1[fuzz_next(st) % (sizeof fn1 / sizeof *fn1)], a);
    } else {
        fuzz_gen(st, depth - 1, a, sizeof a);
        fuzz_gen(st, depth - 1, b, sizeof b);
        switch (fuzz_next(st) % 5) {
        case 0: snprintf(out, sz, "ifelse(%.250s, %.250s, x)", a, b); break;
        case 1: snprintf(out, sz, "cut_width(%.250s, %.250s)", a, b); break;
        case 2: snprintf(out, sz, "factor(%.250s, levels = c(%.250s, 'a'))", a, b); break;
        case 3: snprintf(out, sz, "log(%.250s, base = %.250s)", a, b); break;
        default: snprintf(out, sz, "paste(%.250s, %.250s, sep = '-')", a, b); break;
        }
    }
}

/* Random expressions (a fixed LCG): half well-formed trees, half token
 * soup. Parsing and evaluating must succeed or fail with a message, never
 * crash or leak (CI runs this under ASan and UBSan). */
static void test_fuzz(void)
{
    static const char *const toks[] = {
        "x", "s", "f", "d", "y", "1", "2.5", "0", "-", "+", "*", "/", "^", "%%", "%/%", "(", ")",
        ",", "==", "!=", "<", ">=", "&", "|", "!", "'a'", "\"b\"", "TRUE", "NA", "NULL", "Inf",
        "log(", "factor(", "cut_width(", "ifelse(", "paste(", "c(", "max(", "round(", "is.na(",
        "as.numeric(", "seq_along(", "levels =", "width =", "na.rm =", "..x..", "`x`", "pi", "=",
        "'", "\"", "`", "%", "$", "1e", ".5", "x.y", "_x",
    };
    const int ntok = (int)(sizeof toks / sizeof *toks);
    DataFrame *df = frame();
    unsigned st = 12345;
    int parsed = 0, evaluated = 0;
    for (int iter = 0; iter < 4000; iter++) {
        char src[600] = "";
        if (iter % 2) {
            fuzz_gen(&st, 1 + (int)(fuzz_next(&st) % 5), src, sizeof src);
        } else {
            int len = 1 + (int)(fuzz_next(&st) % 12);
            for (int k = 0; k < len; k++) {
                const char *t = toks[fuzz_next(&st) % (unsigned)ntok];
                if (strlen(src) + strlen(t) + 2 >= sizeof src) break;
                strcat(src, t);
                if (fuzz_next(&st) % 2) strcat(src, " ");
            }
        }
        cc_expr *e;
        char err[200] = "";
        if (cc_expr_parse(src, &e, err, sizeof err) == 0) {
            parsed++;
            char dep[700];
            cc_expr_deparse(e, dep, sizeof dep);
            /* the deparsed text parses again to the same text */
            cc_expr *e2;
            char dep2[700] = "";
            if (cc_expr_parse(dep, &e2, err, sizeof err) == 0) {
                cc_expr_deparse(e2, dep2, sizeof dep2);
                cc_expr_free(e2);
            }
            CHECK_STR_EQ(dep2, dep);
            cc_expr_free(e);
        } else {
            CHECK(err[0] != 0);
        }
        cc_vec v;
        err[0] = 0;
        if (cc_eval_aes(df, src, &v, err, sizeof err) == 0) {
            evaluated++;
            CHECK_EQ_INT(v.n, 5);
            cc_vec_free(&v);
        } else {
            CHECK(err[0] != 0); /* a failure always explains itself */
        }
    }
    printf("  fuzz: %d parsed, %d evaluated of 4000\n", parsed, evaluated);
    CHECK(parsed > 2000);
    CHECK(evaluated > 400);
    df_free(df);
}

static void test_edge_cases(void)
{
    char err[200];
    cc_vec v;
    /* no rows: constants and columns give empty vectors */
    DataFrame *empty = df_new()->col_d("x", (double[]){ 0 }, 0)->$$;
    REQUIRE(cc_eval_aes(empty, "x * 2 + 1", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.n, 0);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(empty, "'a'", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.n, 0);
    CHECK_EQ_INT(v.kind, CC_VEC_DISC);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(empty, "factor(x)", &v, err, sizeof err) == 0);
    CHECK_EQ_INT(v.nlevels, 0);
    cc_vec_free(&v);
    CHECK(cc_eval_aes(empty, "max(x) + x", &v, err, sizeof err) == 0); /* -Inf recycled to nothing */
    cc_vec_free(&v);
    df_free(empty);

    DataFrame *df = frame();
    /* deep nesting and long expressions */
    char deep[2600] = "";
    for (int k = 0; k < 400; k++) strcat(deep, "(");
    strcat(deep, "x");
    for (int k = 0; k < 400; k++) strcat(deep, ")");
    REQUIRE(cc_eval_aes(df, deep, &v, err, sizeof err) == 0);
    CHECK_NEAR(v.num[0], -5, 0);
    cc_vec_free(&v);
    char longsum[4000] = "x";
    for (int k = 0; k < 500; k++) strcat(longsum, " + 1");
    REQUIRE(cc_eval_aes(df, longsum, &v, err, sizeof err) == 0);
    CHECK_NEAR(v.num[0], 495, 0);
    cc_vec_free(&v);
    /* a column name that is not R syntax is still used as written */
    DataFrame *odd = df_new()->col_d("a-b", (double[]){ 7 }, 1)->col_d("a", (double[]){ 1 }, 1)->col_d("b", (double[]){ 2 }, 1)->$$;
    REQUIRE(cc_eval_aes(odd, "a-b", &v, err, sizeof err) == 0);
    CHECK_NEAR(v.num[0], 7, 0);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(odd, "`a-b` * (a - b)", &v, err, sizeof err) == 0);
    CHECK_NEAR(v.num[0], -7, 0);
    cc_vec_free(&v);
    df_free(odd);
    /* a long string literal, unicode text */
    char lit[700] = "'";
    for (int k = 0; k < 600; k++) strcat(lit, "z");
    strcat(lit, "'");
    REQUIRE(cc_eval_aes(df, lit, &v, err, sizeof err) == 0);
    CHECK_EQ_INT((int)strlen(v.levels[0]), 600);
    cc_vec_free(&v);
    REQUIRE(cc_eval_aes(df, "paste('\xc3\xa9t\xc3\xa9', x > 0)", &v, err, sizeof err) == 0);
    CHECK_STR_EQ(cc_vec_label(&v, 2), "\xc3\xa9t\xc3\xa9 TRUE");
    cc_vec_free(&v);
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
          TEST_CASE(test_eval_errors),
          TEST_CASE(test_functions_math),
          TEST_CASE(test_functions_factor),
          TEST_CASE(test_functions_cut_width),
          TEST_CASE(test_function_errors),
          TEST_CASE(test_r_reference),
          TEST_CASE(test_fuzz),
          TEST_CASE(test_edge_cases))
