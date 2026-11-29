/*
 * Aesthetic expressions: tokenizer, parser (precedence climbing) and
 * deparser. See expr.h for the grammar.
 * SPDX-License-Identifier: MIT
 */
#include "grammar/expr.h"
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
    cc_op op;      /* T_OP */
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
    case '+': t->op = CC_OP_ADD; return;
    case '-': t->op = CC_OP_SUB; return;
    case '*': t->op = CC_OP_MUL; return;
    case '/': t->op = CC_OP_DIV; return;
    case '^': t->op = CC_OP_POW; return;
    case '=':
        if (c1 == '=') p->i++, t->op = CC_OP_EQ;
        else t->kind = T_ASSIGN;
        return;
    case '!':
        if (c1 == '=') p->i++, t->op = CC_OP_NE;
        else t->op = CC_OP_NOT;
        return;
    case '<':
        if (c1 == '=') p->i++, t->op = CC_OP_LE;
        else t->op = CC_OP_LT;
        return;
    case '>':
        if (c1 == '=') p->i++, t->op = CC_OP_GE;
        else t->op = CC_OP_GT;
        return;
    case '&':
        if (c1 == '&') p->i++, t->op = CC_OP_AND2;
        else t->op = CC_OP_AND;
        return;
    case '|':
        if (c1 == '|') p->i++, t->op = CC_OP_OR2;
        else t->op = CC_OP_OR;
        return;
    case '%':
        if (c1 == '%') {
            p->i = st + 2, t->op = CC_OP_MOD;
            return;
        }
        if (c1 == '/' && s[st + 2] == '%') {
            p->i = st + 3, t->op = CC_OP_IDIV;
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

static cc_expr *node(parser *p, cc_ex_kind k)
{
    cc_expr *e = calloc(1, sizeof *e);
    if (!e) fail(p, p->tok.pos, "out of memory");
    else e->kind = k;
    return e;
}

/* Appends an argument (and its name, or NULL) to a node. */
static int add_arg(parser *p, cc_expr *e, cc_expr *a, char *name)
{
    cc_expr **na = realloc(e->args, (size_t)(e->nargs + 1) * sizeof *na);
    if (na) e->args = na;
    char **nn = na ? realloc(e->argnames, (size_t)(e->nargs + 1) * sizeof *nn) : NULL;
    if (nn) e->argnames = nn;
    if (!na || !nn) {
        fail(p, p->tok.pos, "out of memory");
        cc_expr_free(a);
        free(name);
        return -1;
    }
    e->args[e->nargs] = a;
    e->argnames[e->nargs] = name;
    e->nargs++;
    return 0;
}

/* Binding power of a binary operator (0: not binary). */
static int lbp(cc_op op)
{
    switch (op) {
    case CC_OP_OR: case CC_OP_OR2: return 1;
    case CC_OP_AND: case CC_OP_AND2: return 2;
    case CC_OP_EQ: case CC_OP_NE: case CC_OP_LT: case CC_OP_GT: case CC_OP_LE: case CC_OP_GE: return 4;
    case CC_OP_ADD: case CC_OP_SUB: return 5;
    case CC_OP_MUL: case CC_OP_DIV: return 6;
    case CC_OP_MOD: case CC_OP_IDIV: return 7;
    case CC_OP_POW: return 9;
    default: return 0;
    }
}

static cc_expr *parse_expr(parser *p, int minbp);

static cc_expr *parse_primary(parser *p)
{
    token *t = &p->tok;
    cc_expr *e = NULL;
    switch (t->kind) {
    case T_NUM:
        if ((e = node(p, CC_EX_NUM))) e->num = t->num, e->integer = t->integer;
        next(p);
        return e;
    case T_STR:
        if ((e = node(p, CC_EX_STR))) e->str = t->text, t->text = NULL;
        next(p);
        return e;
    case T_NAME: {
        char *name = t->text;
        t->text = NULL;
        next(p);
        if (t->kind != T_LPAREN) {
            static const struct { const char *name; cc_ex_kind kind; double num; } lit[] = {
                { "TRUE", CC_EX_BOOL, 1 },   { "FALSE", CC_EX_BOOL, 0 }, { "NA", CC_EX_NA, 0 },
                { "NA_real_", CC_EX_NUM, NAN }, { "NA_integer_", CC_EX_NUM, NAN },
                { "NA_character_", CC_EX_STR, 0 }, { "Inf", CC_EX_NUM, INFINITY },
                { "NaN", CC_EX_NUM, NAN },   { "NULL", CC_EX_NULL, 0 },
            };
            for (size_t k = 0; k < sizeof lit / sizeof *lit; k++)
                if (!strcmp(name, lit[k].name)) {
                    if ((e = node(p, lit[k].kind))) e->num = lit[k].num, e->str = NULL;
                    if (e && lit[k].kind == CC_EX_STR) e->num = NAN; /* NA string */
                    if (e && lit[k].kind == CC_EX_NUM) e->str = name, name = NULL; /* keeps the spelling */
                    free(name);
                    return e;
                }
            if ((e = node(p, CC_EX_NAME))) e->str = name;
            else free(name);
            return e;
        }
        /* a call: name(arg, name = arg, ...) */
        if (!(e = node(p, CC_EX_CALL))) {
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
            cc_expr *a = parse_expr(p, 0);
            if (!a || add_arg(p, e, a, an)) {
                if (a == NULL) free(an);
                cc_expr_free(e);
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
            cc_expr_free(e);
            return NULL;
        }
    }
    case T_LPAREN: {
        next(p);
        cc_expr *in = parse_expr(p, 0);
        if (!in) return NULL;
        if (t->kind != T_RPAREN) {
            fail(p, t->pos, "expected ')'");
            cc_expr_free(in);
            return NULL;
        }
        next(p);
        if (!(e = node(p, CC_EX_PAREN)) || add_arg(p, e, in, NULL)) {
            if (!e) cc_expr_free(in);
            cc_expr_free(e);
            return NULL;
        }
        return e;
    }
    case T_OP:
        if (t->op == CC_OP_SUB || t->op == CC_OP_ADD || t->op == CC_OP_NOT) {
            /* prefix: - and + bind tighter than everything but ^; ! looser
             * than comparisons */
            cc_op op = t->op == CC_OP_SUB ? CC_OP_NEG : t->op == CC_OP_ADD ? CC_OP_POS : CC_OP_NOT;
            next(p);
            cc_expr *in = parse_expr(p, op == CC_OP_NOT ? 3 : 8);
            if (!in) return NULL;
            if (!(e = node(p, CC_EX_UNARY)) || add_arg(p, e, in, NULL)) {
                if (!e) cc_expr_free(in);
                cc_expr_free(e);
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
static cc_expr *parse_expr(parser *p, int minbp)
{
    cc_expr *left = parse_primary(p);
    while (left && !p->failed && p->tok.kind == T_OP) {
        cc_op op = p->tok.op;
        int bp = lbp(op);
        if (bp == 0 || bp <= minbp) break;
        next(p);
        /* ^ is right-associative */
        cc_expr *right = parse_expr(p, op == CC_OP_POW ? bp - 1 : bp);
        cc_expr *e = right ? node(p, CC_EX_BINARY) : NULL;
        if (!e) {
            cc_expr_free(left);
            cc_expr_free(right);
            return NULL;
        }
        if (add_arg(p, e, left, NULL)) { /* add_arg frees what it fails to add */
            cc_expr_free(right);
            cc_expr_free(e);
            return NULL;
        }
        if (add_arg(p, e, right, NULL)) {
            cc_expr_free(e);
            return NULL;
        }
        e->op = op;
        left = e;
    }
    if (p->failed) {
        cc_expr_free(left);
        return NULL;
    }
    return left;
}

int cc_expr_parse(const char *src, cc_expr **out, char *err, size_t errsz)
{
    *out = NULL;
    parser p = { .src = src ? src : "", .err = err, .errsz = errsz };
    next(&p);
    cc_expr *e = p.failed ? NULL : parse_expr(&p, 0);
    if (e && p.tok.kind != T_END) {
        fail(&p, p.tok.pos, p.tok.kind == T_RPAREN ? "unexpected ')'" : "unexpected '%c'", p.src[p.tok.pos]);
        cc_expr_free(e);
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

void cc_expr_free(cc_expr *e)
{
    if (!e) return;
    for (int i = 0; i < e->nargs; i++) {
        cc_expr_free(e->args[i]);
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

static const char *op_text(cc_op op)
{
    switch (op) {
    case CC_OP_ADD: return " + ";
    case CC_OP_SUB: return " - ";
    case CC_OP_MUL: return " * ";
    case CC_OP_DIV: return "/";
    case CC_OP_POW: return "^";
    case CC_OP_MOD: return "%%";
    case CC_OP_IDIV: return "%/%";
    case CC_OP_EQ: return " == ";
    case CC_OP_NE: return " != ";
    case CC_OP_LT: return " < ";
    case CC_OP_GT: return " > ";
    case CC_OP_LE: return " <= ";
    case CC_OP_GE: return " >= ";
    case CC_OP_AND: return " & ";
    case CC_OP_OR: return " | ";
    case CC_OP_AND2: return " && ";
    case CC_OP_OR2: return " || ";
    case CC_OP_NOT: return "!";
    case CC_OP_NEG: return "-";
    case CC_OP_POS: return "+";
    default: return "?";
    }
}

static void dep(sbuf *b, const cc_expr *e)
{
    char num[64];
    switch (e->kind) {
    case CC_EX_NUM:
        if (e->str) put(b, e->str); /* Inf, NaN, NA_real_ as written */
        else {
            cc_format_number(e->num, num);
            put(b, num);
            if (e->integer) put(b, "L");
        }
        return;
    case CC_EX_STR:
        if (!e->str) put(b, "NA_character_");
        else put_string(b, e->str);
        return;
    case CC_EX_NAME: put_name(b, e->str); return;
    case CC_EX_BOOL: put(b, e->num != 0 ? "TRUE" : "FALSE"); return;
    case CC_EX_NA: put(b, "NA"); return;
    case CC_EX_NULL: put(b, "NULL"); return;
    case CC_EX_PAREN:
        put(b, "(");
        dep(b, e->args[0]);
        put(b, ")");
        return;
    case CC_EX_UNARY:
        put(b, op_text(e->op));
        dep(b, e->args[0]);
        return;
    case CC_EX_BINARY:
        dep(b, e->args[0]);
        put(b, op_text(e->op));
        dep(b, e->args[1]);
        return;
    case CC_EX_CALL:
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

size_t cc_expr_deparse(const cc_expr *e, char *buf, size_t size)
{
    sbuf b = { buf, size, 0 };
    if (size) buf[0] = 0;
    if (e) dep(&b, e);
    return b.len;
}
