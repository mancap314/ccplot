/*
 * Aesthetic expressions: tokenizer, parser (precedence climbing) and
 * deparser. See expr.h for the grammar.
 * SPDX-License-Identifier: MIT
 */
#include "grammar/expr.h"
#include "data/datetime.h"
#include "data/frame.h"
#include "scale/format.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Tokens                                                                    */
/* ------------------------------------------------------------------------ */

typedef enum {
    T_END, T_NUM, T_STR, T_NAME, T_OP, T_LPAREN, T_RPAREN, T_COMMA, T_ASSIGN
} tok_kind;

typedef struct {
    tok_kind kind;
    cy_op op;      /* T_OP */
    double num;    /* T_NUM */
    int integer;   /* T_NUM with L suffix */
    char *text;    /* T_STR / T_NAME (owned), NULL otherwise */
    size_t pos;    /* offset in the source, for messages */
} token;

typedef struct {
    const char *src;
    size_t i;
    token tok;      /* current token */
    char *err;
    size_t errsz;
    int failed;
} parser;

static void fail(parser *p, size_t pos, const char *fmt, ...)
{
    if (p->failed) return;
    p->failed = 1;
    char msg[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    snprintf(p->err, p->errsz, "%s at position %u in \"%s\"", msg, (unsigned)pos + 1, p->src);
}

static char *dup_range(const char *s, size_t n)
{
    char *r = malloc(n + 1);
    if (!r) return NULL;
    memcpy(r, s, n);
    r[n] = 0;
    return r;
}

static int ident_start(int c) { return isalpha(c) || c == '.' || c == '_'; }
static int ident_char(int c) { return isalnum(c) || c == '.' || c == '_'; }

/* Reads the next token into p->tok (the previous text is freed). */
static void next(parser *p)
{
    free(p->tok.text);
    memset(&p->tok, 0, sizeof p->tok);
    const char *s = p->src;
    while (s[p->i] == ' ' || s[p->i] == '\t' || s[p->i] == '\n' || s[p->i] == '\r') p->i++;
    size_t st = p->i;
    token *t = &p->tok;
    t->pos = st;
    int c = (unsigned char)s[st];
    if (!c) {
        t->kind = T_END;
        return;
    }
    /* numbers: 12, 1.5, .5, 1e-3, 2L */
    if (isdigit(c) || (c == '.' && isdigit((unsigned char)s[st + 1]))) {
        char *end;
        t->num = strtod(s + st, &end);
        p->i = (size_t)(end - s);
        if (s[p->i] == 'L') t->integer = 1, p->i++;
        if (ident_char((unsigned char)s[p->i])) fail(p, p->i, "unexpected '%c'", s[p->i]);
        t->kind = T_NUM;
        return;
    }
    if (ident_start(c)) {
        size_t j = st + 1;
        while (ident_char((unsigned char)s[j])) j++;
        p->i = j;
        /* ..name.. (ggplot2's old after_stat notation) reads as name */
        if (j - st > 4 && !strncmp(s + st, "..", 2) && !strncmp(s + j - 2, "..", 2))
            t->text = dup_range(s + st + 2, j - st - 4);
        else
            t->text = dup_range(s + st, j - st);
        t->kind = T_NAME;
        if (!t->text) fail(p, st, "out of memory");
        return;
    }
    if (c == '`' || c == '"' || c == '\'') {
        /* quoted names and strings, with R's backslash escapes */
        size_t j = st + 1, n = 0;
        char *buf = malloc(strlen(s + st) + 1);
        if (!buf) {
            fail(p, st, "out of memory");
            return;
        }
        while (s[j] && s[j] != c) {
            char ch = s[j++];
            if (ch == '\\' && s[j]) {
                char e = s[j++];
                ch = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == '0' ? '\0' : e;
            }
            buf[n++] = ch;
        }
        buf[n] = 0;
        if (s[j] != c) {
            free(buf);
            fail(p, st, c == '`' ? "unterminated `name`" : "unterminated string");
            return;
        }
        p->i = j + 1;
        t->text = buf;
        t->kind = c == '`' ? T_NAME : T_STR;
        return;
    }
    p->i = st + 1;
    t->kind = T_OP;
    char c1 = s[st + 1];
    switch (c) {
    case '(': t->kind = T_LPAREN; return;
    case ')': t->kind = T_RPAREN; return;
    case ',': t->kind = T_COMMA; return;
    case '+': t->op = CY_OP_ADD; return;
    case '-': t->op = CY_OP_SUB; return;
    case '*': t->op = CY_OP_MUL; return;
    case '/': t->op = CY_OP_DIV; return;
    case '^': t->op = CY_OP_POW; return;
    case '=':
        if (c1 == '=') p->i++, t->op = CY_OP_EQ;
        else t->kind = T_ASSIGN;
        return;
    case '!':
        if (c1 == '=') p->i++, t->op = CY_OP_NE;
        else t->op = CY_OP_NOT;
        return;
    case '<':
        if (c1 == '=') p->i++, t->op = CY_OP_LE;
        else t->op = CY_OP_LT;
        return;
    case '>':
        if (c1 == '=') p->i++, t->op = CY_OP_GE;
        else t->op = CY_OP_GT;
        return;
    case '&':
        if (c1 == '&') p->i++, t->op = CY_OP_AND2;
        else t->op = CY_OP_AND;
        return;
    case '|':
        if (c1 == '|') p->i++, t->op = CY_OP_OR2;
        else t->op = CY_OP_OR;
        return;
    case '%':
        if (c1 == '%') {
            p->i = st + 2, t->op = CY_OP_MOD;
            return;
        }
        if (c1 == '/' && s[st + 2] == '%') {
            p->i = st + 3, t->op = CY_OP_IDIV;
            return;
        }
        break;
    default:
        break;
    }
    fail(p, st, "unexpected '%c'", c);
    t->kind = T_END;
}

/* ------------------------------------------------------------------------ */
/* Parser                                                                    */
/* ------------------------------------------------------------------------ */

static cy_expr *node(parser *p, cy_ex_kind k)
{
    cy_expr *e = calloc(1, sizeof *e);
    if (!e) fail(p, p->tok.pos, "out of memory");
    else e->kind = k;
    return e;
}

/* Appends an argument (and its name, or NULL) to a node. */
static int add_arg(parser *p, cy_expr *e, cy_expr *a, char *name)
{
    cy_expr **na = realloc(e->args, (size_t)(e->nargs + 1) * sizeof *na);
    if (na) e->args = na;
    char **nn = na ? realloc(e->argnames, (size_t)(e->nargs + 1) * sizeof *nn) : NULL;
    if (nn) e->argnames = nn;
    if (!na || !nn) {
        fail(p, p->tok.pos, "out of memory");
        cy_expr_free(a);
        free(name);
        return -1;
    }
    e->args[e->nargs] = a;
    e->argnames[e->nargs] = name;
    e->nargs++;
    return 0;
}

/* Binding power of a binary operator (0: not binary). */
static int lbp(cy_op op)
{
    switch (op) {
    case CY_OP_OR: case CY_OP_OR2: return 1;
    case CY_OP_AND: case CY_OP_AND2: return 2;
    case CY_OP_EQ: case CY_OP_NE: case CY_OP_LT: case CY_OP_GT: case CY_OP_LE: case CY_OP_GE: return 4;
    case CY_OP_ADD: case CY_OP_SUB: return 5;
    case CY_OP_MUL: case CY_OP_DIV: return 6;
    case CY_OP_MOD: case CY_OP_IDIV: return 7;
    case CY_OP_POW: return 9;
    default: return 0;
    }
}

static cy_expr *parse_expr(parser *p, int minbp);

static cy_expr *parse_primary(parser *p)
{
    token *t = &p->tok;
    cy_expr *e = NULL;
    switch (t->kind) {
    case T_NUM:
        if ((e = node(p, CY_EX_NUM))) e->num = t->num, e->integer = t->integer;
        next(p);
        return e;
    case T_STR:
        if ((e = node(p, CY_EX_STR))) e->str = t->text, t->text = NULL;
        next(p);
        return e;
    case T_NAME: {
        char *name = t->text;
        t->text = NULL;
        next(p);
        if (t->kind != T_LPAREN) {
            static const struct { const char *name; cy_ex_kind kind; double num; } lit[] = {
                { "TRUE", CY_EX_BOOL, 1 },   { "FALSE", CY_EX_BOOL, 0 }, { "NA", CY_EX_NA, 0 },
                { "NA_real_", CY_EX_NUM, NAN }, { "NA_integer_", CY_EX_NUM, NAN },
                { "NA_character_", CY_EX_STR, 0 }, { "Inf", CY_EX_NUM, INFINITY },
                { "NaN", CY_EX_NUM, NAN },   { "NULL", CY_EX_NULL, 0 },
            };
            for (size_t k = 0; k < sizeof lit / sizeof *lit; k++)
                if (!strcmp(name, lit[k].name)) {
                    if ((e = node(p, lit[k].kind))) e->num = lit[k].num, e->str = NULL;
                    if (e && lit[k].kind == CY_EX_STR) e->num = NAN; /* NA string */
                    if (e && lit[k].kind == CY_EX_NUM) e->str = name, name = NULL; /* keeps the spelling */
                    free(name);
                    return e;
                }
            if ((e = node(p, CY_EX_NAME))) e->str = name;
            else free(name);
            return e;
        }
        /* a call: name(arg, name = arg, ...) */
        if (!(e = node(p, CY_EX_CALL))) {
            free(name);
            return NULL;
        }
        e->str = name;
        next(p);
        if (t->kind == T_RPAREN) {
            next(p);
            return e;
        }
        for (;;) {
            char *an = NULL;
            if (t->kind == T_NAME || t->kind == T_STR) { /* name = value ? */
                size_t save_i = p->i;
                token save = *t;
                char *txt = t->text;
                t->text = NULL;
                next(p);
                if (t->kind == T_ASSIGN) {
                    an = txt;
                    next(p);
                } else { /* not a name: rewind */
                    free(t->text);
                    p->i = save_i;
                    *t = save;
                    t->text = txt;
                }
            }
            cy_expr *a = parse_expr(p, 0);
            if (!a || add_arg(p, e, a, an)) {
                if (a == NULL) free(an);
                cy_expr_free(e);
                return NULL;
            }
            if (t->kind == T_COMMA) {
                next(p);
                continue;
            }
            if (t->kind == T_RPAREN) {
                next(p);
                return e;
            }
            fail(p, t->pos, "expected ',' or ')'");
            cy_expr_free(e);
            return NULL;
        }
    }
    case T_LPAREN: {
        next(p);
        cy_expr *in = parse_expr(p, 0);
        if (!in) return NULL;
        if (t->kind != T_RPAREN) {
            fail(p, t->pos, "expected ')'");
            cy_expr_free(in);
            return NULL;
        }
        next(p);
        if (!(e = node(p, CY_EX_PAREN)) || add_arg(p, e, in, NULL)) {
            if (!e) cy_expr_free(in);
            cy_expr_free(e);
            return NULL;
        }
        return e;
    }
    case T_OP:
        if (t->op == CY_OP_SUB || t->op == CY_OP_ADD || t->op == CY_OP_NOT) {
            /* prefix: - and + bind tighter than everything but ^; ! looser
             * than comparisons */
            cy_op op = t->op == CY_OP_SUB ? CY_OP_NEG : t->op == CY_OP_ADD ? CY_OP_POS : CY_OP_NOT;
            next(p);
            cy_expr *in = parse_expr(p, op == CY_OP_NOT ? 3 : 8);
            if (!in) return NULL;
            if (!(e = node(p, CY_EX_UNARY)) || add_arg(p, e, in, NULL)) {
                if (!e) cy_expr_free(in);
                cy_expr_free(e);
                return NULL;
            }
            e->op = op;
            return e;
        }
        break;
    case T_END:
        if (!p->failed) fail(p, t->pos, "unexpected end of the expression");
        return NULL;
    default:
        break;
    }
    fail(p, t->pos, "unexpected '%c'", p->src[t->pos]);
    return NULL;
}

/* Precedence climbing: operators binding tighter than minbp. */
static cy_expr *parse_expr(parser *p, int minbp)
{
    cy_expr *left = parse_primary(p);
    while (left && !p->failed && p->tok.kind == T_OP) {
        cy_op op = p->tok.op;
        int bp = lbp(op);
        if (bp == 0 || bp <= minbp) break;
        next(p);
        /* ^ is right-associative */
        cy_expr *right = parse_expr(p, op == CY_OP_POW ? bp - 1 : bp);
        cy_expr *e = right ? node(p, CY_EX_BINARY) : NULL;
        if (!e) {
            cy_expr_free(left);
            cy_expr_free(right);
            return NULL;
        }
        if (add_arg(p, e, left, NULL)) { /* add_arg frees what it fails to add */
            cy_expr_free(right);
            cy_expr_free(e);
            return NULL;
        }
        if (add_arg(p, e, right, NULL)) {
            cy_expr_free(e);
            return NULL;
        }
        e->op = op;
        left = e;
    }
    if (p->failed) {
        cy_expr_free(left);
        return NULL;
    }
    return left;
}

int cy_expr_parse(const char *src, cy_expr **out, char *err, size_t errsz)
{
    *out = NULL;
    parser p = { .src = src ? src : "", .err = err, .errsz = errsz };
    next(&p);
    cy_expr *e = p.failed ? NULL : parse_expr(&p, 0);
    if (e && p.tok.kind != T_END) {
        fail(&p, p.tok.pos, p.tok.kind == T_RPAREN ? "unexpected ')'" : "unexpected '%c'", p.src[p.tok.pos]);
        cy_expr_free(e);
        e = NULL;
    }
    free(p.tok.text);
    if (!e) {
        if (!p.failed) snprintf(err, errsz, "invalid expression \"%s\"", p.src);
        return -1;
    }
    *out = e;
    return 0;
}

void cy_expr_free(cy_expr *e)
{
    if (!e) return;
    for (int i = 0; i < e->nargs; i++) {
        cy_expr_free(e->args[i]);
        if (e->argnames) free(e->argnames[i]);
    }
    free(e->args);
    free(e->argnames);
    free(e->str);
    free(e);
}

/* ------------------------------------------------------------------------ */
/* Deparse                                                                   */
/* ------------------------------------------------------------------------ */

typedef struct {
    char *buf;
    size_t size, len;
} sbuf;

static void put(sbuf *b, const char *s)
{
    size_t n = strlen(s);
    if (b->len < b->size) {
        size_t room = b->size - b->len - 1;
        memcpy(b->buf + b->len, s, n < room ? n : room);
        b->buf[b->len + (n < room ? n : room)] = 0;
    }
    b->len += n;
}

static int syntactic(const char *s)
{
    if (!s[0] || !ident_start((unsigned char)s[0])) return 0;
    if (s[0] == '.' && isdigit((unsigned char)s[1])) return 0;
    if (s[0] == '_') return 0;
    for (const char *c = s; *c; c++)
        if (!ident_char((unsigned char)*c)) return 0;
    return 1;
}

static void put_name(sbuf *b, const char *s)
{
    if (syntactic(s)) {
        put(b, s);
        return;
    }
    put(b, "`");
    put(b, s);
    put(b, "`");
}

static void put_string(sbuf *b, const char *s)
{
    put(b, "\"");
    for (const char *c = s; *c; c++) {
        char t[3] = { *c, 0, 0 };
        if (*c == '"' || *c == '\\') t[0] = '\\', t[1] = *c;
        else if (*c == '\n') t[0] = '\\', t[1] = 'n';
        else if (*c == '\t') t[0] = '\\', t[1] = 't';
        put(b, t);
    }
    put(b, "\"");
}

static const char *op_text(cy_op op)
{
    switch (op) {
    case CY_OP_ADD: return " + ";
    case CY_OP_SUB: return " - ";
    case CY_OP_MUL: return " * ";
    case CY_OP_DIV: return "/";
    case CY_OP_POW: return "^";
    case CY_OP_MOD: return "%%";
    case CY_OP_IDIV: return "%/%";
    case CY_OP_EQ: return " == ";
    case CY_OP_NE: return " != ";
    case CY_OP_LT: return " < ";
    case CY_OP_GT: return " > ";
    case CY_OP_LE: return " <= ";
    case CY_OP_GE: return " >= ";
    case CY_OP_AND: return " & ";
    case CY_OP_OR: return " | ";
    case CY_OP_AND2: return " && ";
    case CY_OP_OR2: return " || ";
    case CY_OP_NOT: return "!";
    case CY_OP_NEG: return "-";
    case CY_OP_POS: return "+";
    default: return "?";
    }
}

static void dep(sbuf *b, const cy_expr *e)
{
    char num[64];
    switch (e->kind) {
    case CY_EX_NUM:
        if (e->str) put(b, e->str); /* Inf, NaN, NA_real_ as written */
        else {
            cy_format_number(e->num, num);
            put(b, num);
            if (e->integer) put(b, "L");
        }
        return;
    case CY_EX_STR:
        if (!e->str) put(b, "NA_character_");
        else put_string(b, e->str);
        return;
    case CY_EX_NAME: put_name(b, e->str); return;
    case CY_EX_BOOL: put(b, e->num != 0 ? "TRUE" : "FALSE"); return;
    case CY_EX_NA: put(b, "NA"); return;
    case CY_EX_NULL: put(b, "NULL"); return;
    case CY_EX_PAREN:
        put(b, "(");
        dep(b, e->args[0]);
        put(b, ")");
        return;
    case CY_EX_UNARY:
        put(b, op_text(e->op));
        dep(b, e->args[0]);
        return;
    case CY_EX_BINARY:
        dep(b, e->args[0]);
        put(b, op_text(e->op));
        dep(b, e->args[1]);
        return;
    case CY_EX_CALL:
        put_name(b, e->str);
        put(b, "(");
        for (int i = 0; i < e->nargs; i++) {
            if (i) put(b, ", ");
            if (e->argnames[i]) {
                put_name(b, e->argnames[i]);
                put(b, " = ");
            }
            dep(b, e->args[i]);
        }
        put(b, ")");
        return;
    }
}

int cy_expr_each_name(const cy_expr *e, int (*fn)(void *ctx, const char *name), void *ctx)
{
    if (!e) return 0;
    if (e->kind == CY_EX_NAME) return fn(ctx, e->str);
    for (int i = 0; i < e->nargs; i++) {
        int r = cy_expr_each_name(e->args[i], fn, ctx);
        if (r) return r;
    }
    return 0;
}

size_t cy_expr_deparse(const cy_expr *e, char *buf, size_t size)
{
    sbuf b = { buf, size, 0 };
    if (size) buf[0] = 0;
    if (e) dep(&b, e);
    return b.len;
}

/* ------------------------------------------------------------------------ */
/* Evaluation                                                                */
/* ------------------------------------------------------------------------ */

typedef enum { V_NULL, V_NUM, V_LGL, V_STR, V_FAC } vkind;

/* An R value: length 1 (recycled) or the row count. */
typedef struct {
    vkind k;
    int n;
    double *num;     /* NUM, LGL (0 / 1, NaN = NA) */
    char **str;      /* STR: owned, NULL = NA */
    int *code;       /* FAC: level index, -1 = NA */
    char **levels;   /* FAC: owned */
    int nlevels;
    int time_kind;   /* NUM: 1 dates, 2 date-times */
} val;

typedef struct {
    int n;
    cy_expr_lookup look;
    void *ctx;
    char *err;
    size_t errsz;
} evalctx;

static void val_free(val *v)
{
    free(v->num);
    if (v->str)
        for (int i = 0; i < v->n; i++) free(v->str[i]);
    free(v->str);
    free(v->code);
    if (v->levels)
        for (int k = 0; k < v->nlevels; k++) free(v->levels[k]);
    free(v->levels);
    memset(v, 0, sizeof *v);
}

static int eval_fail(evalctx *c, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->err, c->errsz, fmt, ap);
    va_end(ap);
    return -1;
}

static int oom(evalctx *c) { return eval_fail(c, "out of memory evaluating the expression"); }

static char *dupstr(const char *s) { return s ? dup_range(s, strlen(s)) : NULL; }

static int val_num(val *v, vkind k, int n)
{
    memset(v, 0, sizeof *v);
    v->k = k;
    v->n = n;
    v->num = malloc((size_t)(n > 0 ? n : 1) * sizeof *v->num);
    return v->num ? 0 : -1;
}

static int val_str(val *v, int n)
{
    memset(v, 0, sizeof *v);
    v->k = V_STR;
    v->n = n;
    v->str = calloc((size_t)(n > 0 ? n : 1), sizeof *v->str);
    return v->str ? 0 : -1;
}

/* Value from an evaluated aesthetic vector (characters as strings). */
static int val_from_vec(val *v, const cy_vec *x)
{
    memset(v, 0, sizeof *v);
    if (x->kind == CY_VEC_NUM) {
        if (val_num(v, V_NUM, x->n)) return -1;
        memcpy(v->num, x->num, (size_t)x->n * sizeof *v->num);
        v->time_kind = x->time_kind;
        return 0;
    }
    if (x->kind == CY_VEC_DISC && !x->is_factor) {
        if (val_str(v, x->n)) return -1;
        for (int i = 0; i < x->n; i++)
            if (x->code[i] >= 0 && !(v->str[i] = dupstr(x->levels[x->code[i]]))) return -1;
        return 0;
    }
    if (x->kind == CY_VEC_DISC) {
        v->k = V_FAC;
        v->n = x->n;
        v->nlevels = x->nlevels;
        v->code = malloc((size_t)(x->n > 0 ? x->n : 1) * sizeof *v->code);
        v->levels = calloc((size_t)(x->nlevels > 0 ? x->nlevels : 1), sizeof *v->levels);
        if (!v->code || !v->levels) return -1;
        memcpy(v->code, x->code, (size_t)x->n * sizeof *v->code);
        for (int k = 0; k < x->nlevels; k++)
            if (!(v->levels[k] = dupstr(x->levels[k]))) return -1;
        return 0;
    }
    v->k = V_NULL;
    return 0;
}

/* The string of element i (factor label; NULL = NA). Numbers as R's
 * as.character() into buf. */
static const char *str_at(const val *v, int i, char buf[CY_NUMBUF])
{
    int j = v->n == 1 ? 0 : i;
    switch (v->k) {
    case V_STR: return v->str[j];
    case V_FAC: return v->code[j] >= 0 ? v->levels[v->code[j]] : NULL;
    case V_LGL:
        if (v->num[j] != v->num[j]) return NULL;
        return v->num[j] != 0 ? "TRUE" : "FALSE";
    case V_NUM:
        if (v->num[j] != v->num[j]) return NULL;
        if (v->time_kind && isfinite(v->num[j])) /* as.character(<Date>) */
            cy_format_time(v->num[j], v->time_kind == 2,
                           v->time_kind == 2 ? "%Y-%m-%d %H:%M:%S" : "%Y-%m-%d", buf, CY_NUMBUF);
        else
            cy_format_number(v->num[j], buf);
        return buf;
    default: return NULL;
    }
}

static double num_at(const val *v, int i) { return v->num[v->n == 1 ? 0 : i]; }

static const char *kind_name(vkind k)
{
    switch (k) {
    case V_NUM: return "numeric";
    case V_LGL: return "logical";
    case V_STR: return "character";
    case V_FAC: return "factor";
    default: return "NULL";
    }
}

/* The operator without its surrounding spaces, into buf */
static const char *op_name(cy_op op, char buf[8])
{
    const char *t = op_text(op);
    while (*t == ' ') t++;
    snprintf(buf, 8, "%s", t);
    buf[strcspn(buf, " ")] = 0;
    return buf;
}

static int eval_node(evalctx *c, const cy_expr *e, val *out);

static int is_textual(const val *v) { return v->k == V_STR || v->k == V_FAC; }

/* R's %%: the result takes the sign of the divisor */
static double r_mod(double a, double b)
{
    if (b == 0) return NAN;
    double r = fmod(a, b);
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

static int eval_arith(evalctx *c, cy_op op, const val *a, const val *b, val *out)
{
    if (a->k == V_NULL || b->k == V_NULL) return eval_fail(c, "NULL in arithmetic");
    if (is_textual(a) || is_textual(b)) {
        char o[8];
        return eval_fail(c, "non-numeric argument to binary operator (%s %s %s)", kind_name(a->k),
                         op_name(op, o), kind_name(b->k));
    }
    int n = a->n > b->n ? a->n : b->n;
    if (val_num(out, V_NUM, n)) return oom(c);
    for (int i = 0; i < n; i++) {
        double x = num_at(a, i), y = num_at(b, i), r;
        switch (op) {
        case CY_OP_ADD: r = x + y; break;
        case CY_OP_SUB: r = x - y; break;
        case CY_OP_MUL: r = x * y; break;
        case CY_OP_DIV: r = x / y; break;
        case CY_OP_POW: r = (x == 1 || y == 0) ? 1 : pow(x, y); break; /* 1^NA, NA^0 */
        case CY_OP_MOD: r = r_mod(x, y); break;
        default: r = floor(x / y); break; /* %/% */
        }
        out->num[i] = r;
    }
    /* a date plus or minus a number stays a date */
    int ta = a->k == V_NUM ? a->time_kind : 0, tb = b->k == V_NUM ? b->time_kind : 0;
    if (op == CY_OP_ADD && (ta != 0) != (tb != 0)) out->time_kind = ta ? ta : tb;
    if (op == CY_OP_SUB && ta && !tb) out->time_kind = ta;
    return 0;
}

static int eval_compare(evalctx *c, cy_op op, const val *a, const val *b, val *out)
{
    if (a->k == V_NULL || b->k == V_NULL) return eval_fail(c, "NULL in a comparison");
    int text = is_textual(a) || is_textual(b);
    if (text && (a->k == V_FAC || b->k == V_FAC) && op != CY_OP_EQ && op != CY_OP_NE) {
        char o[8];
        return eval_fail(c, "'%s' is not meaningful for factors", op_name(op, o));
    }
    int n = a->n > b->n ? a->n : b->n;
    if (val_num(out, V_LGL, n)) return oom(c);
    for (int i = 0; i < n; i++) {
        int cmp;
        if (text) { /* R compares as strings when either side is one */
            char ba[CY_NUMBUF], bb[CY_NUMBUF];
            const char *x = str_at(a, i, ba), *y = str_at(b, i, bb);
            if (!x || !y) {
                out->num[i] = NAN;
                continue;
            }
            if (op == CY_OP_EQ || op == CY_OP_NE) {
                cmp = strcmp(x, y);
            } else {
                cmp = cy_collate(x, y);
                if (cmp == 0) cmp = strcmp(x, y);
            }
        } else {
            double x = num_at(a, i), y = num_at(b, i);
            if (x != x || y != y) {
                out->num[i] = NAN;
                continue;
            }
            cmp = x < y ? -1 : x > y ? 1 : 0;
        }
        int r;
        switch (op) {
        case CY_OP_EQ: r = cmp == 0; break;
        case CY_OP_NE: r = cmp != 0; break;
        case CY_OP_LT: r = cmp < 0; break;
        case CY_OP_GT: r = cmp > 0; break;
        case CY_OP_LE: r = cmp <= 0; break;
        default: r = cmp >= 0; break;
        }
        out->num[i] = r;
    }
    return 0;
}

/* & and | (and && ||, element-wise) with R's three-valued logic */
static int eval_logic(evalctx *c, cy_op op, const val *a, const val *b, val *out)
{
    const val *s[2] = { a, b };
    char o[8];
    for (int k = 0; k < 2; k++)
        if (s[k]->k != V_NUM && s[k]->k != V_LGL)
            return eval_fail(c, "operations are possible only for numeric or logical types (%s in %s)",
                             kind_name(s[k]->k), op_name(op, o));
    int n = a->n > b->n ? a->n : b->n;
    if (val_num(out, V_LGL, n)) return oom(c);
    int is_and = op == CY_OP_AND || op == CY_OP_AND2;
    for (int i = 0; i < n; i++) {
        double x = num_at(a, i), y = num_at(b, i);
        int xn = x != x, yn = y != y, xt = !xn && x != 0, yt = !yn && y != 0;
        if (is_and) out->num[i] = (!xn && !xt) || (!yn && !yt) ? 0 : (xn || yn) ? NAN : 1;
        else out->num[i] = xt || yt ? 1 : (xn || yn) ? NAN : 0;
    }
    return 0;
}

static int eval_unary(evalctx *c, const cy_expr *e, val *out)
{
    val a;
    if (eval_node(c, e->args[0], &a)) return -1;
    int rc = 0;
    if (a.k != V_NUM && a.k != V_LGL) {
        rc = e->op == CY_OP_NOT ? eval_fail(c, "invalid argument type (%s) to !", kind_name(a.k))
                                : eval_fail(c, "invalid argument to unary operator (%s)", kind_name(a.k));
    } else if (val_num(out, e->op == CY_OP_NOT ? V_LGL : V_NUM, a.n)) {
        rc = oom(c);
    } else {
        for (int i = 0; i < a.n; i++) {
            double x = a.num[i];
            out->num[i] = e->op == CY_OP_NEG ? -x : e->op == CY_OP_POS ? x : (x != x ? NAN : x == 0);
        }
        if (e->op == CY_OP_POS && a.k == V_NUM) out->time_kind = a.time_kind;
    }
    val_free(&a);
    if (rc) val_free(out);
    return rc;
}

static int eval_call(evalctx *c, const cy_expr *e, val *out);

static int eval_node(evalctx *c, const cy_expr *e, val *out)
{
    memset(out, 0, sizeof *out);
    switch (e->kind) {
    case CY_EX_NUM:
        if (val_num(out, V_NUM, 1)) return oom(c);
        out->num[0] = e->num;
        return 0;
    case CY_EX_BOOL:
    case CY_EX_NA:
        if (val_num(out, V_LGL, 1)) return oom(c);
        out->num[0] = e->kind == CY_EX_NA ? NAN : e->num;
        return 0;
    case CY_EX_STR:
        if (val_str(out, 1)) return oom(c);
        if (e->str && !(out->str[0] = dupstr(e->str))) {
            val_free(out);
            return oom(c);
        }
        return 0;
    case CY_EX_NULL:
        out->k = V_NULL;
        return 0;
    case CY_EX_PAREN: return eval_node(c, e->args[0], out);
    case CY_EX_NAME: {
        cy_vec v;
        memset(&v, 0, sizeof v);
        int rc = c->look ? c->look(c->ctx, e->str, &v) : 1;
        if (rc < 0) return oom(c);
        if (rc == 0) {
            int bad = v.n != c->n || val_from_vec(out, &v);
            cy_vec_free(&v);
            if (bad) {
                val_free(out);
                return oom(c);
            }
            return 0;
        }
        /* base R constants, unless the data has such a column */
        if (!strcmp(e->str, "pi")) {
            if (val_num(out, V_NUM, 1)) return oom(c);
            out->num[0] = 3.14159265358979323846;
            return 0;
        }
        if (!strcmp(e->str, "T") || !strcmp(e->str, "F")) {
            if (val_num(out, V_LGL, 1)) return oom(c);
            out->num[0] = e->str[0] == 'T';
            return 0;
        }
        return eval_fail(c, "column \"%s\" not found in the data", e->str);
    }
    case CY_EX_UNARY: return eval_unary(c, e, out);
    case CY_EX_CALL: return eval_call(c, e, out);
    case CY_EX_BINARY: {
        val a, b;
        if (eval_node(c, e->args[0], &a)) return -1;
        if (eval_node(c, e->args[1], &b)) {
            val_free(&a);
            return -1;
        }
        int rc;
        if (a.n != b.n && a.n != 1 && b.n != 1) {
            char o[8];
            eval_fail(c, "'%s': lengths differ (%d and %d)", op_name(e->op, o), a.n, b.n);
            val_free(&a);
            val_free(&b);
            return -1;
        }
        switch (e->op) {
        case CY_OP_EQ: case CY_OP_NE: case CY_OP_LT: case CY_OP_GT: case CY_OP_LE: case CY_OP_GE:
            rc = eval_compare(c, e->op, &a, &b, out);
            break;
        case CY_OP_AND: case CY_OP_OR: case CY_OP_AND2: case CY_OP_OR2:
            rc = eval_logic(c, e->op, &a, &b, out);
            break;
        default: rc = eval_arith(c, e->op, &a, &b, out); break;
        }
        val_free(&a);
        val_free(&b);
        if (rc) val_free(out);
        return rc;
    }
    }
    return eval_fail(c, "cannot evaluate this expression");
}

/* ------------------------------------------------------------------------ */
/* Functions                                                                 */
/* ------------------------------------------------------------------------ */

#define MAX_PARAMS 6
#define MAX_DOTS 32

/* R's argument matching: named arguments bind to parameters by exact name,
 * the rest fill the unbound parameters in order; "..." takes every
 * remaining positional argument (and unknown names). */
typedef struct {
    const cy_expr *arg[MAX_PARAMS];
    const cy_expr *dots[MAX_DOTS];
    const char *dotname[MAX_DOTS];
    int ndots;
} bound;

static int bind_args(evalctx *c, const cy_expr *e, const char *const *params, bound *b)
{
    memset(b, 0, sizeof *b);
    int np = 0, has_dots = 0;
    while (np < MAX_PARAMS && params[np]) has_dots |= !strcmp(params[np], "..."), np++;
    int used[MAX_PARAMS] = { 0 };
    char dep_buf[80];
    for (int i = 0; i < e->nargs; i++) {
        const char *nm = e->argnames[i];
        if (!nm) continue;
        int k = 0;
        while (k < np && strcmp(params[k], nm) != 0) k++;
        if (k < np && strcmp(nm, "...") != 0) {
            if (used[k]) return eval_fail(c, "%s(): formal argument \"%s\" matched by multiple actual arguments", e->str, nm);
            used[k] = 1;
            b->arg[k] = e->args[i];
        } else if (has_dots && b->ndots < MAX_DOTS) {
            b->dotname[b->ndots] = nm;
            b->dots[b->ndots++] = e->args[i];
        } else {
            return eval_fail(c, "%s(): unused argument (%s = ...)", e->str, nm);
        }
    }
    int k = 0;
    for (int i = 0; i < e->nargs; i++) {
        if (e->argnames[i]) continue;
        while (k < np && used[k]) k++;
        if (k < np && !strcmp(params[k], "...")) {
            if (b->ndots >= MAX_DOTS) return eval_fail(c, "%s(): too many arguments", e->str);
            b->dots[b->ndots++] = e->args[i];
            continue;
        }
        if (k >= np) {
            cy_expr_deparse(e->args[i], dep_buf, sizeof dep_buf);
            return eval_fail(c, "%s(): unused argument (%s)", e->str, dep_buf);
        }
        used[k] = 1;
        b->arg[k++] = e->args[i];
    }
    return 0;
}

static int need(evalctx *c, const cy_expr *call, const cy_expr *a, const char *param)
{
    if (a) return 0;
    return eval_fail(c, "%s(): argument \"%s\" is missing, with no default", call->str, param);
}

/* Numeric view of a value (logicals as 0 / 1); error for text. */
static int want_numeric(evalctx *c, const cy_expr *call, const val *v)
{
    if (v->k == V_NUM || v->k == V_LGL) return 0;
    return eval_fail(c, "%s(): non-numeric argument (%s)", call->str, kind_name(v->k));
}

/* A numeric scalar argument (default when missing). */
static int scalar_arg(evalctx *c, const cy_expr *call, const cy_expr *a, double dflt, double *out)
{
    *out = dflt;
    if (!a) return 0;
    val v;
    if (eval_node(c, a, &v)) return -1;
    int rc = 0;
    if (v.k == V_NULL) *out = dflt;
    else if ((v.k != V_NUM && v.k != V_LGL) || v.n != 1)
        rc = eval_fail(c, "%s(): expected a single number", call->str);
    else *out = v.num[0];
    val_free(&v);
    return rc;
}

static int string_arg(evalctx *c, const cy_expr *call, const cy_expr *a, const char *dflt, char *out,
                      size_t sz)
{
    snprintf(out, sz, "%s", dflt);
    if (!a) return 0;
    val v;
    if (eval_node(c, a, &v)) return -1;
    int rc = 0;
    if (v.k != V_STR || v.n != 1 || !v.str[0]) rc = eval_fail(c, "%s(): expected a single string", call->str);
    else snprintf(out, sz, "%s", v.str[0]);
    val_free(&v);
    return rc;
}

/* one-argument math functions (an index into math_names) */
static const char *const math_names[] = { "sqrt", "exp", "abs", "log10", "log2", "log1p", "expm1",
                                          "floor", "ceiling", "trunc", "sin", "cos", "tan" };

static double math_apply(int f, double x)
{
    switch (f) {
    case 0: return sqrt(x);
    case 1: return exp(x);
    case 2: return fabs(x);
    case 3: return log10(x);
    case 4: return log2(x);
    case 5: return log1p(x);
    case 6: return expm1(x);
    case 7: return floor(x);
    case 8: return ceil(x);
    case 9: return trunc(x);
    case 10: return sin(x);
    case 11: return cos(x);
    default: return tan(x);
    }
}

static int fn_math(evalctx *c, const cy_expr *e, int f, val *out)
{
    static const char *const params[] = { "x", NULL };
    bound b;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || eval_node(c, b.arg[0], &x)) return -1;
    int rc = want_numeric(c, e, &x);
    if (!rc && val_num(out, V_NUM, x.n)) rc = oom(c);
    if (!rc)
        for (int i = 0; i < x.n; i++) out->num[i] = x.num[i] != x.num[i] ? x.num[i] : math_apply(f, x.num[i]);
    val_free(&x);
    return rc;
}

/* log(x, base = exp(1)) */
static int fn_log(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", "base", NULL };
    bound b;
    double base;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") ||
        scalar_arg(c, e, b.arg[1], 2.718281828459045, &base) || eval_node(c, b.arg[0], &x))
        return -1;
    int rc = want_numeric(c, e, &x);
    if (!rc && val_num(out, V_NUM, x.n)) rc = oom(c);
    if (!rc)
        for (int i = 0; i < x.n; i++)
            out->num[i] = base == 2.718281828459045 ? log(x.num[i])
                          : base == 10             ? log10(x.num[i])
                          : base == 2              ? log2(x.num[i])
                                                   : log(x.num[i]) / log(base);
    val_free(&x);
    return rc;
}

/* round(x, digits = 0) as R 4 does: the closer of the two neighbouring
 * candidates with `digits` decimals, a true tie going to the even one */
static double r_round(double x, double digits)
{
    if (!isfinite(x) || x == 0) return x;
    if (digits == 0) return nearbyint(x);
    if (x < 0) return -r_round(-x, digits);
    double p = pow(10, digits), x10 = x * p, i10 = floor(x10);
    if (!isfinite(x10) || x10 >= 4503599627370496.0) return x; /* nothing to round */
    double xd = digits > 0 ? i10 / p : i10 * pow(10, -digits);
    double xu = digits > 0 ? ceil(x10) / p : ceil(x10) * pow(10, -digits);
    double dd = x - xd, du = xu - x;
    if (dd < du || (dd == du && fmod(i10, 2) == 0)) return xd;
    return xu;
}

/* round(x, digits = 0): halves to even, as R does */
static int fn_round(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", "digits", NULL };
    bound b;
    double d;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || scalar_arg(c, e, b.arg[1], 0, &d) ||
        eval_node(c, b.arg[0], &x))
        return -1;
    int rc = want_numeric(c, e, &x);
    if (!rc && val_num(out, V_NUM, x.n)) rc = oom(c);
    if (!rc)
        for (int i = 0; i < x.n; i++) {
            double v = x.num[i];
            out->num[i] = r_round(v, floor(d));
        }
    val_free(&x);
    return rc;
}

/* A string view (as.character) of every element */
static int to_str(evalctx *c, const val *v, val *out)
{
    if (val_str(out, v->n)) return oom(c);
    char buf[CY_NUMBUF];
    for (int i = 0; i < v->n; i++) {
        const char *s = str_at(v, i, buf);
        if (s && !(out->str[i] = dupstr(s))) {
            val_free(out);
            return oom(c);
        }
    }
    return 0;
}

/* Factor value from a cy_vec-producing helper */
static int fac_from_vec(evalctx *c, cy_vec *v, val *out)
{
    v->is_factor = 1;
    int rc = val_from_vec(out, v);
    cy_vec_free(v);
    if (rc) {
        val_free(out);
        return oom(c);
    }
    return 0;
}

/* factor() with default levels: sorted values; a factor drops unused
 * levels. */
static int default_factor(evalctx *c, const val *x, val *out)
{
    cy_vec v;
    memset(&v, 0, sizeof v);
    if (x->k == V_NUM) {
        if (cy_vec_factor_num(x->num, x->n, x->time_kind, &v)) return oom(c);
        return fac_from_vec(c, &v, out);
    }
    if (x->k == V_FAC) {
        memset(out, 0, sizeof *out);
        out->k = V_FAC;
        out->n = x->n;
        int *map = malloc((size_t)(x->nlevels > 0 ? x->nlevels : 1) * sizeof *map);
        out->code = malloc((size_t)(x->n > 0 ? x->n : 1) * sizeof *out->code);
        out->levels = calloc((size_t)(x->nlevels > 0 ? x->nlevels : 1), sizeof *out->levels);
        if (!map || !out->code || !out->levels) {
            free(map);
            val_free(out);
            return oom(c);
        }
        for (int k = 0; k < x->nlevels; k++) map[k] = -1;
        for (int i = 0; i < x->n; i++)
            if (x->code[i] >= 0) map[x->code[i]] = 0;
        for (int k = 0; k < x->nlevels; k++)
            if (map[k] == 0) {
                map[k] = out->nlevels;
                if (!(out->levels[out->nlevels++] = dupstr(x->levels[k]))) {
                    free(map);
                    val_free(out);
                    return oom(c);
                }
            }
        for (int i = 0; i < x->n; i++) out->code[i] = x->code[i] >= 0 ? map[x->code[i]] : -1;
        free(map);
        return 0;
    }
    /* strings and logicals: sorted unique strings */
    val s;
    if (to_str(c, x, &s)) return -1;
    int rc = cy_vec_from_strings((const char *const *)s.str, s.n, &v);
    val_free(&s);
    if (rc) return oom(c);
    return fac_from_vec(c, &v, out);
}

/* factor(x, levels, labels) */
static int fn_factor(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", "levels", "labels", NULL };
    bound b;
    if (bind_args(c, e, params, &b)) return -1;
    val x, lev, lab;
    memset(&lev, 0, sizeof lev);
    memset(&lab, 0, sizeof lab);
    if (need(c, e, b.arg[0], "x") || eval_node(c, b.arg[0], &x)) return -1;
    if (!b.arg[1] && !b.arg[2]) {
        int rc = default_factor(c, &x, out);
        val_free(&x);
        return rc;
    }
    int rc = 0;
    if (b.arg[1]) {
        val l0;
        if (eval_node(c, b.arg[1], &l0)) {
            val_free(&x);
            return -1;
        }
        rc = to_str(c, &l0, &lev);
        val_free(&l0);
    } else { /* labels without levels: the default levels */
        val f;
        rc = default_factor(c, &x, &f);
        if (!rc) {
            rc = val_str(&lev, f.nlevels) ? oom(c) : 0;
            for (int k = 0; !rc && k < f.nlevels; k++)
                if (!(lev.str[k] = dupstr(f.levels[k]))) rc = oom(c);
        }
        val_free(&f);
    }
    if (!rc && b.arg[2]) {
        val l0;
        rc = eval_node(c, b.arg[2], &l0);
        if (!rc) {
            rc = to_str(c, &l0, &lab);
            val_free(&l0);
        }
        if (!rc && lab.n != lev.n)
            rc = eval_fail(c, "factor(): invalid 'labels'; length %d should be 1 or %d", lab.n, lev.n);
    }
    for (int i = 0; !rc && i < lev.n; i++)
        for (int j = 0; j < i; j++)
            if (lev.str[i] && lev.str[j] && !strcmp(lev.str[i], lev.str[j]))
                rc = eval_fail(c, "factor level [%d] is duplicated", i + 1);
    if (!rc) {
        memset(out, 0, sizeof *out);
        out->k = V_FAC;
        out->n = x.n;
        out->nlevels = lev.n;
        out->code = malloc((size_t)(x.n > 0 ? x.n : 1) * sizeof *out->code);
        out->levels = calloc((size_t)(lev.n > 0 ? lev.n : 1), sizeof *out->levels);
        if (!out->code || !out->levels) rc = oom(c);
        const val *names = b.arg[2] ? &lab : &lev;
        for (int k = 0; !rc && k < lev.n; k++)
            if (!(out->levels[k] = dupstr(names->str[k] ? names->str[k] : "NA"))) rc = oom(c);
        char buf[CY_NUMBUF];
        for (int i = 0; !rc && i < x.n; i++) {
            const char *s = str_at(&x, i, buf);
            out->code[i] = -1;
            for (int k = 0; s && k < lev.n; k++)
                if (lev.str[k] && !strcmp(lev.str[k], s)) {
                    out->code[i] = k;
                    break;
                }
        }
        if (rc) val_free(out);
    }
    val_free(&x);
    val_free(&lev);
    val_free(&lab);
    return rc;
}

/* R's cut() labels: breaks printed with formatC(digits = d) for the
 * smallest d >= 3 that keeps neighbours apart */
static void cut_labels(const double *br, int nb, int right, char (*lab)[64])
{
    char s[2][28];
    int dig = 3;
    for (; dig <= 12; dig++) {
        int ok = 1;
        for (int i = 0; i + 1 < nb && ok; i++) {
            snprintf(s[0], sizeof s[0], "%.*g", dig, cy_tie_even(br[i], dig));
            snprintf(s[1], sizeof s[1], "%.*g", dig, cy_tie_even(br[i + 1], dig));
            ok = strcmp(s[0], s[1]) != 0;
        }
        if (ok) break;
    }
    if (dig > 12) dig = 12;
    for (int i = 0; i + 1 < nb; i++) {
        snprintf(s[0], sizeof s[0], "%.*g", dig, cy_tie_even(br[i], dig));
        snprintf(s[1], sizeof s[1], "%.*g", dig, cy_tie_even(br[i + 1], dig));
        /* include.lowest: the first (right) or last (left) interval closed */
        int lo_closed = right ? i == 0 : 1, hi_closed = right ? 1 : i + 2 == nb;
        snprintf(lab[i], 64, "%c%s,%s%c", lo_closed ? '[' : '(', s[0], s[1], hi_closed ? ']' : ')');
    }
}

/* cut_width(x, width, center = NULL, boundary = NULL, closed = "right"),
 * as ggplot2 defines it */
static int fn_cut_width(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", "width", "center", "boundary", "closed", NULL };
    bound b;
    double width, center, boundary;
    char closed[16];
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || need(c, e, b.arg[1], "width") ||
        scalar_arg(c, e, b.arg[1], NAN, &width) || scalar_arg(c, e, b.arg[2], NAN, &center) ||
        scalar_arg(c, e, b.arg[3], NAN, &boundary) || string_arg(c, e, b.arg[4], "right", closed, sizeof closed))
        return -1;
    int right = !strcmp(closed, "right");
    if (!right && strcmp(closed, "left") != 0)
        return eval_fail(c, "cut_width(): closed must be \"right\" or \"left\", not \"%s\"", closed);
    if (!(width > 0) || !isfinite(width)) return eval_fail(c, "cut_width(): width must be a positive number");
    if (center == center && boundary == boundary)
        return eval_fail(c, "cut_width(): only one of boundary and center may be specified");
    val x;
    if (eval_node(c, b.arg[0], &x)) return -1;
    if (want_numeric(c, e, &x)) {
        val_free(&x);
        return -1;
    }
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < x.n; i++)
        if (isfinite(x.num[i])) lo = fmin(lo, x.num[i]), hi = fmax(hi, x.num[i]);
    if (!(lo <= hi)) { /* no finite values: unchanged */
        *out = x;
        return 0;
    }
    if (boundary != boundary) boundary = center == center ? center - width / 2 : width / 2;
    double min_x = boundary + floor((lo - boundary) / width) * width;
    double max_x = hi + (1 - 1e-08) * width;
    /* seq(min_x, max_x, width) */
    double n = (max_x - min_x) / width;
    int nb = (int)(n + 1e-10) + 1;
    if (nb > 100000) {
        val_free(&x);
        return eval_fail(c, "cut_width(): too many intervals");
    }
    double *br = malloc((size_t)nb * sizeof *br);
    char (*lab)[64] = malloc((size_t)(nb > 1 ? nb - 1 : 1) * sizeof *lab);
    int rc = 0;
    if (!br || !lab) rc = oom(c);
    if (!rc) {
        for (int i = 0; i < nb; i++) br[i] = fmin(min_x + i * width, max_x);
        if (nb < 2) rc = eval_fail(c, "cut_width(): invalid number of intervals");
    }
    if (!rc) {
        cut_labels(br, nb, right, lab);
        memset(out, 0, sizeof *out);
        out->k = V_FAC;
        out->n = x.n;
        out->nlevels = nb - 1;
        out->code = malloc((size_t)(x.n > 0 ? x.n : 1) * sizeof *out->code);
        out->levels = calloc((size_t)(nb - 1), sizeof *out->levels);
        if (!out->code || !out->levels) rc = oom(c);
        for (int k = 0; !rc && k < nb - 1; k++)
            if (!(out->levels[k] = dupstr(lab[k]))) rc = oom(c);
        for (int i = 0; !rc && i < x.n; i++) {
            double v = x.num[i];
            out->code[i] = -1;
            if (v != v) continue;
            /* right: (b[k], b[k+1]], the first closed below; left: [b[k],
             * b[k+1]), the last closed above */
            for (int k = 0; k < nb - 1; k++) {
                int in = right ? (v > br[k] || (k == 0 && v == br[0])) && v <= br[k + 1]
                               : v >= br[k] && (v < br[k + 1] || (k == nb - 2 && v == br[k + 1]));
                if (in) {
                    out->code[i] = k;
                    break;
                }
            }
        }
        if (rc) val_free(out);
    }
    free(br);
    free(lab);
    val_free(&x);
    return rc;
}

/* as.numeric(x): factors give their codes, strings are parsed */
static int fn_as_numeric(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", NULL };
    bound b;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || eval_node(c, b.arg[0], &x)) return -1;
    int rc = val_num(out, V_NUM, x.n) ? oom(c) : 0;
    for (int i = 0; !rc && i < x.n; i++) {
        double v = NAN;
        if (x.k == V_NUM || x.k == V_LGL) v = x.num[i];
        else if (x.k == V_FAC) v = x.code[i] >= 0 ? x.code[i] + 1 : NAN;
        else if (x.k == V_STR && x.str[i]) {
            char *end;
            const char *s = x.str[i];
            while (*s == ' ') s++;
            v = strtod(s, &end);
            while (*end == ' ') end++;
            if (end == s || *end) v = NAN;
        }
        out->num[i] = v;
    }
    val_free(&x);
    return rc;
}

static int fn_as_character(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", NULL };
    bound b;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || eval_node(c, b.arg[0], &x)) return -1;
    int rc = to_str(c, &x, out);
    val_free(&x);
    return rc;
}

static int fn_is_na(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "x", NULL };
    bound b;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "x") || eval_node(c, b.arg[0], &x)) return -1;
    int rc = val_num(out, V_LGL, x.n) ? oom(c) : 0;
    char buf[CY_NUMBUF];
    for (int i = 0; !rc && i < x.n; i++) out->num[i] = str_at(&x, i, buf) == NULL;
    val_free(&x);
    return rc;
}

static int lengths_ok(evalctx *c, const char *what, int a, int b)
{
    if (a == b || a == 1 || b == 1) return 0;
    return eval_fail(c, "%s: lengths differ (%d and %d)", what, a, b);
}

/* ifelse(test, yes, no): numeric when both are, else strings (factors
 * give their codes, as in R) */
static int fn_ifelse(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "test", "yes", "no", NULL };
    bound b;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "test") || need(c, e, b.arg[1], "yes") ||
        need(c, e, b.arg[2], "no"))
        return -1;
    val t, y, n;
    if (eval_node(c, b.arg[0], &t)) return -1;
    if (eval_node(c, b.arg[1], &y)) {
        val_free(&t);
        return -1;
    }
    if (eval_node(c, b.arg[2], &n)) {
        val_free(&t);
        val_free(&y);
        return -1;
    }
    int rc = 0;
    if (t.k != V_NUM && t.k != V_LGL) rc = eval_fail(c, "ifelse(): the test must be logical, not %s", kind_name(t.k));
    val *yn[2] = { &y, &n };
    for (int k = 0; k < 2 && !rc; k++)
        if (yn[k]->k == V_FAC) { /* codes */
            val v;
            if (val_num(&v, V_NUM, yn[k]->n)) rc = oom(c);
            for (int i = 0; !rc && i < v.n; i++) v.num[i] = yn[k]->code[i] >= 0 ? yn[k]->code[i] + 1 : NAN;
            if (!rc) {
                val_free(yn[k]);
                *yn[k] = v;
            }
        }
    int len = t.n;
    if (!rc) rc = lengths_ok(c, "ifelse()", t.n, y.n) || lengths_ok(c, "ifelse()", t.n, n.n);
    if (!rc) len = t.n > y.n ? (t.n > n.n ? t.n : n.n) : (y.n > n.n ? y.n : n.n);
    int text = !rc && (y.k == V_STR || n.k == V_STR);
    if (!rc && (y.k == V_NULL || n.k == V_NULL)) rc = eval_fail(c, "ifelse(): NULL branch");
    if (!rc && text) {
        if (val_str(out, len)) rc = oom(c);
        char buf[CY_NUMBUF];
        for (int i = 0; !rc && i < len; i++) {
            double tv = num_at(&t, i);
            if (tv != tv) continue;
            const char *s = str_at(tv != 0 ? &y : &n, i, buf);
            if (s && !(out->str[i] = dupstr(s))) rc = oom(c);
        }
    } else if (!rc) {
        int lgl = y.k == V_LGL && n.k == V_LGL;
        if (val_num(out, lgl ? V_LGL : V_NUM, len)) rc = oom(c);
        for (int i = 0; !rc && i < len; i++) {
            double tv = num_at(&t, i);
            out->num[i] = tv != tv ? NAN : tv != 0 ? num_at(&y, i) : num_at(&n, i);
        }
    }
    if (rc) val_free(out);
    val_free(&t);
    val_free(&y);
    val_free(&n);
    return rc;
}

/* paste(..., sep = " ") and paste0(...): element-wise, NA as "NA" */
static int fn_paste(evalctx *c, const cy_expr *e, int zero, val *out)
{
    static const char *const params[] = { "...", "sep", NULL };
    bound b;
    if (bind_args(c, e, params, &b)) return -1;
    char sep[64];
    if (zero) {
        sep[0] = 0;
        if (b.arg[1]) { /* paste0 has no sep: it is pasted as a value */
            if (b.ndots >= MAX_DOTS) return eval_fail(c, "paste0(): too many arguments");
            b.dots[b.ndots++] = b.arg[1];
        }
    } else if (string_arg(c, e, b.arg[1], " ", sep, sizeof sep)) {
        return -1;
    }
    val parts[MAX_DOTS];
    int np = 0, len = 0, rc = 0;
    for (int k = 0; k < b.ndots && !rc; k++) {
        if (eval_node(c, b.dots[k], &parts[np])) rc = -1;
        else if (parts[np].k == V_NULL) val_free(&parts[np]);
        else {
            if (parts[np].n > len) len = parts[np].n;
            np++;
        }
    }
    for (int k = 0; k < np && !rc; k++)
        if (parts[k].n != len && parts[k].n != 1) rc = eval_fail(c, "%s(): lengths differ", e->str);
    if (!rc && val_str(out, np ? len : 0)) rc = oom(c);
    for (int i = 0; !rc && i < (np ? len : 0); i++) {
        size_t total = 1;
        char buf[CY_NUMBUF];
        for (int k = 0; k < np; k++) {
            const char *s = str_at(&parts[k], i, buf);
            total += strlen(s ? s : "NA") + strlen(sep);
        }
        char *r = malloc(total);
        if (!r) {
            rc = oom(c);
            break;
        }
        r[0] = 0;
        for (int k = 0; k < np; k++) {
            const char *s = str_at(&parts[k], i, buf);
            if (k) strcat(r, sep);
            strcat(r, s ? s : "NA");
        }
        out->str[i] = r;
    }
    if (rc) val_free(out);
    for (int k = 0; k < np; k++) val_free(&parts[k]);
    return rc;
}

/* c(...): numbers (and logicals) stay numeric; anything textual makes
 * strings */
static int fn_c(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "...", NULL };
    bound b;
    if (bind_args(c, e, params, &b)) return -1;
    val parts[MAX_DOTS];
    int np = 0, len = 0, text = 0, all_lgl = 1, rc = 0;
    for (int k = 0; k < b.ndots && !rc; k++) {
        if (eval_node(c, b.dots[k], &parts[np])) rc = -1;
        else if (parts[np].k == V_NULL) val_free(&parts[np]);
        else {
            len += parts[np].n;
            text |= is_textual(&parts[np]);
            all_lgl &= parts[np].k == V_LGL;
            np++;
        }
    }
    if (!rc && np == 0) out->k = V_NULL;
    else if (!rc && text) {
        if (val_str(out, len)) rc = oom(c);
        int j = 0;
        char buf[CY_NUMBUF];
        for (int k = 0; k < np && !rc; k++)
            for (int i = 0; i < parts[k].n && !rc; i++, j++) {
                const char *s = str_at(&parts[k], i, buf);
                if (s && !(out->str[j] = dupstr(s))) rc = oom(c);
            }
    } else if (!rc) {
        if (val_num(out, all_lgl ? V_LGL : V_NUM, len)) rc = oom(c);
        int j = 0;
        for (int k = 0; k < np && !rc; k++)
            for (int i = 0; i < parts[k].n; i++) out->num[j++] = parts[k].num[i];
    }
    if (rc) val_free(out);
    for (int k = 0; k < np; k++) val_free(&parts[k]);
    return rc;
}

/* min, max, sum, mean (..., na.rm = FALSE): one number */
static int fn_summary(evalctx *c, const cy_expr *e, int which, val *out)
{
    static const char *const params[] = { "...", "na.rm", NULL };
    bound b;
    double narm;
    if (bind_args(c, e, params, &b) || scalar_arg(c, e, b.arg[1], 0, &narm)) return -1;
    double acc = which == 0 ? INFINITY : which == 1 ? -INFINITY : 0;
    int cnt = 0, na = 0, rc = 0;
    for (int k = 0; k < b.ndots && !rc; k++) {
        val v;
        if (eval_node(c, b.dots[k], &v)) return -1;
        if (v.k == V_NULL) continue;
        rc = want_numeric(c, e, &v);
        for (int i = 0; !rc && i < v.n; i++) {
            double x = v.num[i];
            if (x != x) {
                na = 1;
                continue;
            }
            cnt++;
            if (which == 0) acc = fmin(acc, x);
            else if (which == 1) acc = fmax(acc, x);
            else acc += x;
        }
        val_free(&v);
    }
    if (rc) return -1;
    if (val_num(out, V_NUM, 1)) return oom(c);
    if (na && narm == 0) out->num[0] = NAN;
    else if (which == 3) out->num[0] = cnt ? acc / cnt : NAN;
    else out->num[0] = acc;
    return 0;
}

/* seq_along(x): 1, 2, ..., length(x) */
static int fn_seq_along(evalctx *c, const cy_expr *e, val *out)
{
    static const char *const params[] = { "along.with", NULL };
    bound b;
    val x;
    if (bind_args(c, e, params, &b) || need(c, e, b.arg[0], "along.with") || eval_node(c, b.arg[0], &x))
        return -1;
    int n = x.k == V_NULL ? 0 : x.n;
    val_free(&x);
    if (val_num(out, V_NUM, n)) return oom(c);
    for (int i = 0; i < n; i++) out->num[i] = i + 1;
    return 0;
}

static int eval_call(evalctx *c, const cy_expr *e, val *out)
{
    memset(out, 0, sizeof *out);
    const char *f = e->str;
    for (size_t k = 0; k < sizeof math_names / sizeof *math_names; k++)
        if (!strcmp(f, math_names[k])) return fn_math(c, e, (int)k, out);
    if (!strcmp(f, "log")) return fn_log(c, e, out);
    if (!strcmp(f, "round")) return fn_round(c, e, out);
    if (!strcmp(f, "factor") || !strcmp(f, "as.factor")) {
        if (!strcmp(f, "as.factor") && e->nargs != 1) return eval_fail(c, "as.factor() takes one argument");
        return fn_factor(c, e, out);
    }
    if (!strcmp(f, "cut_width")) return fn_cut_width(c, e, out);
    if (!strcmp(f, "as.numeric") || !strcmp(f, "as.double")) return fn_as_numeric(c, e, out);
    if (!strcmp(f, "as.character")) return fn_as_character(c, e, out);
    if (!strcmp(f, "is.na")) return fn_is_na(c, e, out);
    if (!strcmp(f, "ifelse")) return fn_ifelse(c, e, out);
    if (!strcmp(f, "paste")) return fn_paste(c, e, 0, out);
    if (!strcmp(f, "paste0")) return fn_paste(c, e, 1, out);
    if (!strcmp(f, "c")) return fn_c(c, e, out);
    if (!strcmp(f, "min")) return fn_summary(c, e, 0, out);
    if (!strcmp(f, "max")) return fn_summary(c, e, 1, out);
    if (!strcmp(f, "sum")) return fn_summary(c, e, 2, out);
    if (!strcmp(f, "mean")) return fn_summary(c, e, 3, out);
    if (!strcmp(f, "seq_along")) return fn_seq_along(c, e, out);
    return eval_fail(c, "could not find function \"%s\"", f);
}

/* ------------------------------------------------------------------------ */
/* Result                                                                    */
/* ------------------------------------------------------------------------ */

/* The final value as an aesthetic vector of n rows. */
static int to_vec(evalctx *c, const val *v, cy_vec *out)
{
    int n = c->n;
    memset(out, 0, sizeof *out);
    if (v->k == V_NUM) {
        if (cy_vec_new_num(out, n)) return oom(c);
        for (int i = 0; i < n; i++) out->num[i] = num_at(v, i);
        out->time_kind = v->time_kind;
        return 0;
    }
    if (v->k == V_FAC) {
        out->kind = CY_VEC_DISC;
        out->n = n;
        out->is_factor = 1;
        out->nlevels = v->nlevels;
        out->code = malloc((size_t)(n > 0 ? n : 1) * sizeof *out->code);
        out->levels = calloc((size_t)(v->nlevels > 0 ? v->nlevels : 1), sizeof *out->levels);
        if (!out->code || !out->levels) goto fail;
        for (int i = 0; i < n; i++) out->code[i] = v->code[v->n == 1 ? 0 : i];
        for (int k = 0; k < v->nlevels; k++)
            if (!(out->levels[k] = dupstr(v->levels[k]))) goto fail;
        return 0;
    }
    if (v->k == V_STR || v->k == V_LGL) {
        const char **s = malloc((size_t)(n > 0 ? n : 1) * sizeof *s);
        if (!s) return oom(c);
        char buf[CY_NUMBUF];
        for (int i = 0; i < n; i++) s[i] = str_at(v, i, buf); /* strings or TRUE / FALSE */
        int rc = cy_vec_from_strings(s, n, out);
        free(s);
        if (rc) return oom(c);
        out->is_factor = v->k == V_LGL; /* FALSE before TRUE */
        return 0;
    }
    return eval_fail(c, "the expression is NULL");
fail:
    cy_vec_free(out);
    return oom(c);
}

int cy_expr_eval(const cy_expr *e, int n, cy_expr_lookup look, void *ctx, cy_vec *out, char *err,
                 size_t errsz)
{
    evalctx c = { n, look, ctx, err, errsz };
    memset(out, 0, sizeof *out);
    val v;
    if (eval_node(&c, e, &v)) return -1;
    int rc;
    if (v.k == V_NULL) rc = eval_fail(&c, "the expression is NULL");
    else if (v.n != 1 && v.n != n) rc = eval_fail(&c, "the expression has %d values for %d rows", v.n, n);
    else rc = to_vec(&c, &v, out);
    val_free(&v);
    return rc;
}
