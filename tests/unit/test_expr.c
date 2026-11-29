/* SPDX-License-Identifier: MIT */
#include "grammar/expr.h"
#include "test.h"

#include <math.h>
#include <string.h>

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

TEST_MAIN(TEST_CASE(test_deparse_like_r),
          TEST_CASE(test_precedence),
          TEST_CASE(test_literals_and_calls),
          TEST_CASE(test_parse_errors))
