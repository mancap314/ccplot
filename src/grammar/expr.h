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
#ifndef CY_GRAMMAR_EXPR_H
#define CY_GRAMMAR_EXPR_H

#include <stddef.h>

#include "grammar/vec.h"

typedef enum {
    CY_EX_NUM,    /* num */
    CY_EX_STR,    /* str: a string literal */
    CY_EX_NAME,   /* str: a variable */
    CY_EX_BOOL,   /* num: 0 or 1 */
    CY_EX_NA,     /* NA (logical) */
    CY_EX_NULL,   /* NULL */
    CY_EX_PAREN,  /* ( args[0] ) */
    CY_EX_UNARY,  /* op args[0] */
    CY_EX_BINARY, /* args[0] op args[1] */
    CY_EX_CALL    /* str(args...), argnames[i] or NULL */
} cy_ex_kind;

typedef enum {
    CY_OP_NONE = 0,
    CY_OP_ADD, CY_OP_SUB, CY_OP_MUL, CY_OP_DIV, CY_OP_POW, CY_OP_MOD, CY_OP_IDIV,
    CY_OP_EQ, CY_OP_NE, CY_OP_LT, CY_OP_GT, CY_OP_LE, CY_OP_GE,
    CY_OP_AND, CY_OP_OR, CY_OP_AND2, CY_OP_OR2, /* & | && || */
    CY_OP_NOT, CY_OP_NEG, CY_OP_POS
} cy_op;

typedef struct cy_expr {
    cy_ex_kind kind;
    cy_op op;
    double num;
    int integer; /* NUM written with an L suffix (1L) */
    char *str;
    int nargs;
    struct cy_expr **args;
    char **argnames;
} cy_expr;

/* Parses `src`. 0 with *out set (free with cy_expr_free), or -1 with a
 * message in `err`. */
int cy_expr_parse(const char *src, cy_expr **out, char *err, size_t errsz);
void cy_expr_free(cy_expr *e);

/* R's deparse() layout of the expression ("displ * 2", "x^2",
 * "f(a, b = 1)"), truncated to fit. Returns the full length. */
size_t cy_expr_deparse(const cy_expr *e, char *buf, size_t size);

/* Calls fn(ctx, name) for each variable of the expression (not function
 * or argument names), stopping at the first nonzero return, which it
 * returns. */
int cy_expr_each_name(const cy_expr *e, int (*fn)(void *ctx, const char *name), void *ctx);

/* Variable lookup for evaluation: 0 with `out` filled (n values), 1 when
 * the name is unknown, -1 when out of memory. */
typedef int (*cy_expr_lookup)(void *ctx, const char *name, cy_vec *out);

/*
 * Evaluates `e` for n rows, R-style: values are numeric, logical, character
 * or factor vectors, length-1 values recycle, NA propagates. The result is
 * numeric (keeping a date tag through + and -) or discrete: strings get
 * sorted levels, factors keep theirs, logicals become "FALSE" / "TRUE".
 * Returns 0, or -1 with a message in `err`.
 */
int cy_expr_eval(const cy_expr *e, int n, cy_expr_lookup look, void *ctx, cy_vec *out, char *err,
                 size_t errsz);

#endif /* CY_GRAMMAR_EXPR_H */
