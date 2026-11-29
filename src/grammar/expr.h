/*
 * Aesthetic expressions: a small subset of R for aes() strings, such as
 * "displ * 2", "log(price)", "factor(cyl)", "hwy > 30",
 * "cut_width(displ, 1)" or "\"fixed label\"".
 *
 * Grammar (R's precedence, lowest first):
 *   ||  |        &&  &        ! (prefix)
 *   ==  !=  <  >  <=  >=      +  -       *  /       %%  %/%
 *   -  + (prefix)             ^ (right-associative)
 *   primary: number, "string" or 'string', name or `quoted name`, TRUE,
 *            FALSE, NA, Inf, NaN, NULL, ( expr ), name(arg, name = arg, ...)
 * ..name.. (old ggplot2 notation) reads as name. && and || work element-wise
 * (R 4.3 requires length-1 operands).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_EXPR_H
#define CC_GRAMMAR_EXPR_H

#include <stddef.h>

#include "grammar/vec.h"

typedef enum {
    CC_EX_NUM,    /* num */
    CC_EX_STR,    /* str: a string literal */
    CC_EX_NAME,   /* str: a variable */
    CC_EX_BOOL,   /* num: 0 or 1 */
    CC_EX_NA,     /* NA (logical) */
    CC_EX_NULL,   /* NULL */
    CC_EX_PAREN,  /* ( args[0] ) */
    CC_EX_UNARY,  /* op args[0] */
    CC_EX_BINARY, /* args[0] op args[1] */
    CC_EX_CALL    /* str(args...), argnames[i] or NULL */
} cc_ex_kind;

typedef enum {
    CC_OP_NONE = 0,
    CC_OP_ADD, CC_OP_SUB, CC_OP_MUL, CC_OP_DIV, CC_OP_POW, CC_OP_MOD, CC_OP_IDIV,
    CC_OP_EQ, CC_OP_NE, CC_OP_LT, CC_OP_GT, CC_OP_LE, CC_OP_GE,
    CC_OP_AND, CC_OP_OR, CC_OP_AND2, CC_OP_OR2, /* & | && || */
    CC_OP_NOT, CC_OP_NEG, CC_OP_POS
} cc_op;

typedef struct cc_expr {
    cc_ex_kind kind;
    cc_op op;
    double num;
    int integer; /* NUM written with an L suffix (1L) */
    char *str;
    int nargs;
    struct cc_expr **args;
    char **argnames;
} cc_expr;

/* Parses `src`. 0 with *out set (free with cc_expr_free), or -1 with a
 * message in `err`. */
int cc_expr_parse(const char *src, cc_expr **out, char *err, size_t errsz);
void cc_expr_free(cc_expr *e);

/* R's deparse() layout of the expression ("displ * 2", "x^2",
 * "f(a, b = 1)"), truncated to fit. Returns the full length. */
size_t cc_expr_deparse(const cc_expr *e, char *buf, size_t size);

/* Calls fn(ctx, name) for each variable of the expression (not function
 * or argument names), stopping at the first nonzero return, which it
 * returns. */
int cc_expr_each_name(const cc_expr *e, int (*fn)(void *ctx, const char *name), void *ctx);

/* Variable lookup for evaluation: 0 with `out` filled (n values), 1 when
 * the name is unknown, -1 when out of memory. */
typedef int (*cc_expr_lookup)(void *ctx, const char *name, cc_vec *out);

/*
 * Evaluates `e` for n rows, R-style: values are numeric, logical, character
 * or factor vectors, length-1 values recycle, NA propagates. The result is
 * numeric (keeping a date tag through + and -) or discrete: strings get
 * sorted levels, factors keep theirs, logicals become "FALSE" / "TRUE".
 * Returns 0, or -1 with a message in `err`.
 */
int cc_expr_eval(const cc_expr *e, int n, cc_expr_lookup look, void *ctx, cc_vec *out, char *err,
                 size_t errsz);

#endif /* CC_GRAMMAR_EXPR_H */
