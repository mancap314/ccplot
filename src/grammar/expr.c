/*
 * Aesthetic expressions: tokenizer, parser (precedence climbing) and
 * deparser. See expr.h for the grammar.
 * SPDX-License-Identifier: MIT
 */
#include "grammar/expr.h"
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
    cc_expr_lookup look;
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
static int val_from_vec(val *v, const cc_vec *x)
{
    memset(v, 0, sizeof *v);
    if (x->kind == CC_VEC_NUM) {
        if (val_num(v, V_NUM, x->n)) return -1;
        memcpy(v->num, x->num, (size_t)x->n * sizeof *v->num);
        v->time_kind = x->time_kind;
        return 0;
    }
    if (x->kind == CC_VEC_DISC && !x->is_factor) {
        if (val_str(v, x->n)) return -1;
        for (int i = 0; i < x->n; i++)
            if (x->code[i] >= 0 && !(v->str[i] = dupstr(x->levels[x->code[i]]))) return -1;
        return 0;
    }
    if (x->kind == CC_VEC_DISC) {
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
static const char *str_at(const val *v, int i, char buf[CC_NUMBUF])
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
        cc_format_number(v->num[j], buf);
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
static const char *op_name(cc_op op, char buf[8])
{
    const char *t = op_text(op);
    while (*t == ' ') t++;
    snprintf(buf, 8, "%s", t);
    buf[strcspn(buf, " ")] = 0;
    return buf;
}

static int eval_node(evalctx *c, const cc_expr *e, val *out);

static int is_textual(const val *v) { return v->k == V_STR || v->k == V_FAC; }

/* R's %%: the result takes the sign of the divisor */
static double r_mod(double a, double b)
{
    if (b == 0) return NAN;
    double r = fmod(a, b);
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

static int eval_arith(evalctx *c, cc_op op, const val *a, const val *b, val *out)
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
        case CC_OP_ADD: r = x + y; break;
        case CC_OP_SUB: r = x - y; break;
        case CC_OP_MUL: r = x * y; break;
        case CC_OP_DIV: r = x / y; break;
        case CC_OP_POW: r = (x == 1 || y == 0) ? 1 : pow(x, y); break; /* 1^NA, NA^0 */
        case CC_OP_MOD: r = r_mod(x, y); break;
        default: r = floor(x / y); break; /* %/% */
        }
        out->num[i] = r;
    }
    /* a date plus or minus a number stays a date */
    int ta = a->k == V_NUM ? a->time_kind : 0, tb = b->k == V_NUM ? b->time_kind : 0;
    if (op == CC_OP_ADD && (ta != 0) != (tb != 0)) out->time_kind = ta ? ta : tb;
    if (op == CC_OP_SUB && ta && !tb) out->time_kind = ta;
    return 0;
}

static int eval_compare(evalctx *c, cc_op op, const val *a, const val *b, val *out)
{
    if (a->k == V_NULL || b->k == V_NULL) return eval_fail(c, "NULL in a comparison");
    int text = is_textual(a) || is_textual(b);
    if (text && (a->k == V_FAC || b->k == V_FAC) && op != CC_OP_EQ && op != CC_OP_NE) {
        char o[8];
        return eval_fail(c, "'%s' is not meaningful for factors", op_name(op, o));
    }
    int n = a->n > b->n ? a->n : b->n;
    if (val_num(out, V_LGL, n)) return oom(c);
    for (int i = 0; i < n; i++) {
        int cmp;
        if (text) { /* R compares as strings when either side is one */
            char ba[CC_NUMBUF], bb[CC_NUMBUF];
            const char *x = str_at(a, i, ba), *y = str_at(b, i, bb);
            if (!x || !y) {
                out->num[i] = NAN;
                continue;
            }
            if (op == CC_OP_EQ || op == CC_OP_NE) {
                cmp = strcmp(x, y);
            } else {
                cmp = cc_collate(x, y);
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
        case CC_OP_EQ: r = cmp == 0; break;
        case CC_OP_NE: r = cmp != 0; break;
        case CC_OP_LT: r = cmp < 0; break;
        case CC_OP_GT: r = cmp > 0; break;
        case CC_OP_LE: r = cmp <= 0; break;
        default: r = cmp >= 0; break;
        }
        out->num[i] = r;
    }
    return 0;
}

/* & and | (and && ||, element-wise) with R's three-valued logic */
static int eval_logic(evalctx *c, cc_op op, const val *a, const val *b, val *out)
{
    const val *s[2] = { a, b };
    char o[8];
    for (int k = 0; k < 2; k++)
        if (s[k]->k != V_NUM && s[k]->k != V_LGL)
            return eval_fail(c, "operations are possible only for numeric or logical types (%s in %s)",
                             kind_name(s[k]->k), op_name(op, o));
    int n = a->n > b->n ? a->n : b->n;
    if (val_num(out, V_LGL, n)) return oom(c);
    int is_and = op == CC_OP_AND || op == CC_OP_AND2;
    for (int i = 0; i < n; i++) {
        double x = num_at(a, i), y = num_at(b, i);
        int xn = x != x, yn = y != y, xt = !xn && x != 0, yt = !yn && y != 0;
        if (is_and) out->num[i] = (!xn && !xt) || (!yn && !yt) ? 0 : (xn || yn) ? NAN : 1;
        else out->num[i] = xt || yt ? 1 : (xn || yn) ? NAN : 0;
    }
    return 0;
}

static int eval_unary(evalctx *c, const cc_expr *e, val *out)
{
    val a;
    if (eval_node(c, e->args[0], &a)) return -1;
    int rc = 0;
    if (a.k != V_NUM && a.k != V_LGL) {
        rc = e->op == CC_OP_NOT ? eval_fail(c, "invalid argument type (%s) to !", kind_name(a.k))
                                : eval_fail(c, "invalid argument to unary operator (%s)", kind_name(a.k));
    } else if (val_num(out, e->op == CC_OP_NOT ? V_LGL : V_NUM, a.n)) {
        rc = oom(c);
    } else {
        for (int i = 0; i < a.n; i++) {
            double x = a.num[i];
            out->num[i] = e->op == CC_OP_NEG ? -x : e->op == CC_OP_POS ? x : (x != x ? NAN : x == 0);
        }
        if (e->op == CC_OP_POS && a.k == V_NUM) out->time_kind = a.time_kind;
    }
    val_free(&a);
    if (rc) val_free(out);
    return rc;
}

static int eval_call(evalctx *c, const cc_expr *e, val *out);

static int eval_node(evalctx *c, const cc_expr *e, val *out)
{
    memset(out, 0, sizeof *out);
    switch (e->kind) {
    case CC_EX_NUM:
        if (val_num(out, V_NUM, 1)) return oom(c);
        out->num[0] = e->num;
        return 0;
    case CC_EX_BOOL:
    case CC_EX_NA:
        if (val_num(out, V_LGL, 1)) return oom(c);
        out->num[0] = e->kind == CC_EX_NA ? NAN : e->num;
        return 0;
    case CC_EX_STR:
        if (val_str(out, 1)) return oom(c);
        if (e->str && !(out->str[0] = dupstr(e->str))) {
            val_free(out);
            return oom(c);
        }
        return 0;
    case CC_EX_NULL:
        out->k = V_NULL;
        return 0;
    case CC_EX_PAREN: return eval_node(c, e->args[0], out);
    case CC_EX_NAME: {
        cc_vec v;
        memset(&v, 0, sizeof v);
        int rc = c->look ? c->look(c->ctx, e->str, &v) : 1;
        if (rc < 0) return oom(c);
        if (rc == 0) {
            int bad = v.n != c->n || val_from_vec(out, &v);
            cc_vec_free(&v);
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
    case CC_EX_UNARY: return eval_unary(c, e, out);
    case CC_EX_CALL: return eval_call(c, e, out);
    case CC_EX_BINARY: {
        val a, b;
        if (eval_node(c, e->args[0], &a)) return -1;
        if (eval_node(c, e->args[1], &b)) {
            val_free(&a);
            return -1;
        }
        int rc;
        switch (e->op) {
        case CC_OP_EQ: case CC_OP_NE: case CC_OP_LT: case CC_OP_GT: case CC_OP_LE: case CC_OP_GE:
            rc = eval_compare(c, e->op, &a, &b, out);
            break;
        case CC_OP_AND: case CC_OP_OR: case CC_OP_AND2: case CC_OP_OR2:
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

static int eval_call(evalctx *c, const cc_expr *e, val *out)
{
    memset(out, 0, sizeof *out);
    return eval_fail(c, "could not find function \"%s\"", e->str);
}

/* ------------------------------------------------------------------------ */
/* Result                                                                    */
/* ------------------------------------------------------------------------ */

/* The final value as an aesthetic vector of n rows. */
static int to_vec(evalctx *c, const val *v, cc_vec *out)
{
    int n = c->n;
    memset(out, 0, sizeof *out);
    if (v->k == V_NUM) {
        if (cc_vec_new_num(out, n)) return oom(c);
        for (int i = 0; i < n; i++) out->num[i] = num_at(v, i);
        out->time_kind = v->time_kind;
        return 0;
    }
    if (v->k == V_FAC) {
        out->kind = CC_VEC_DISC;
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
        char buf[CC_NUMBUF];
        for (int i = 0; i < n; i++) s[i] = str_at(v, i, buf); /* strings or TRUE / FALSE */
        int rc = cc_vec_from_strings(s, n, out);
        free(s);
        if (rc) return oom(c);
        out->is_factor = v->k == V_LGL; /* FALSE before TRUE */
        return 0;
    }
    return eval_fail(c, "the expression is NULL");
fail:
    cc_vec_free(out);
    return oom(c);
}

int cc_expr_eval(const cc_expr *e, int n, cc_expr_lookup look, void *ctx, cc_vec *out, char *err,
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
