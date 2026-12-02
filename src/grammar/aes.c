/* SPDX-License-Identifier: MIT */
#include "grammar/aes.h"
#include "grammar/expr.h"
#include "data/frame.h"

#include <stddef.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *name;
    size_t offset;
} AES[CY_A_COUNT] = {
    [CY_A_X] = { "x", offsetof(CyAes, x) },
    [CY_A_Y] = { "y", offsetof(CyAes, y) },
    [CY_A_COLOUR] = { "colour", offsetof(CyAes, colour) },
    [CY_A_FILL] = { "fill", offsetof(CyAes, fill) },
    [CY_A_SIZE] = { "size", offsetof(CyAes, size) },
    [CY_A_SHAPE] = { "shape", offsetof(CyAes, shape) },
    [CY_A_ALPHA] = { "alpha", offsetof(CyAes, alpha) },
    [CY_A_LINETYPE] = { "linetype", offsetof(CyAes, linetype) },
    [CY_A_LINEWIDTH] = { "linewidth", offsetof(CyAes, linewidth) },
    [CY_A_GROUP] = { "group", offsetof(CyAes, group) },
    [CY_A_LABEL] = { "label", offsetof(CyAes, label) },
    [CY_A_WEIGHT] = { "weight", offsetof(CyAes, weight) },
    [CY_A_XMIN] = { "xmin", offsetof(CyAes, xmin) },
    [CY_A_XMAX] = { "xmax", offsetof(CyAes, xmax) },
    [CY_A_YMIN] = { "ymin", offsetof(CyAes, ymin) },
    [CY_A_YMAX] = { "ymax", offsetof(CyAes, ymax) },
    [CY_A_XEND] = { "xend", offsetof(CyAes, xend) },
    [CY_A_YEND] = { "yend", offsetof(CyAes, yend) },
    [CY_A_XINTERCEPT] = { "xintercept", offsetof(CyAes, xintercept) },
    [CY_A_YINTERCEPT] = { "yintercept", offsetof(CyAes, yintercept) },
    [CY_A_INTERCEPT] = { "intercept", offsetof(CyAes, intercept) },
    [CY_A_SLOPE] = { "slope", offsetof(CyAes, slope) },
    [CY_A_LOWER] = { "lower", offsetof(CyAes, lower) },
    [CY_A_MIDDLE] = { "middle", offsetof(CyAes, middle) },
    [CY_A_UPPER] = { "upper", offsetof(CyAes, upper) },
    [CY_A_Z] = { "z", offsetof(CyAes, z) },
    [CY_A_SUBGROUP] = { "subgroup", offsetof(CyAes, subgroup) },
    [CY_A_YMIN_FINAL] = { "ymin_final", 0 },
    [CY_A_YMAX_FINAL] = { "ymax_final", 0 },
};

static const char **slot(CyAes *a, cy_aes_id id) { return (const char **)((char *)a + AES[id].offset); }
static const char *const *cslot(const CyAes *a, cy_aes_id id)
{
    return (const char *const *)((const char *)a + AES[id].offset);
}

const char *cy_aes_name(cy_aes_id id) { return id < CY_A_COUNT ? AES[id].name : "?"; }

const char *cy_aes_get(const CyAes *a, cy_aes_id id)
{
    if (!a || id >= CY_A_MAPPABLE) return NULL;
    const char *s = *cslot(a, id);
    if (!s && id == CY_A_COLOUR) s = a->color;
    return s && *s ? s : NULL;
}

static char *dupstr(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

CyAes cy_aes_copy(const CyAes *a)
{
    CyAes r;
    memset(&r, 0, sizeof r);
    if (!a) return r;
    for (int id = 0; id < CY_A_MAPPABLE; id++) *slot(&r, (cy_aes_id)id) = dupstr(cy_aes_get(a, (cy_aes_id)id));
    return r;
}

void cy_aes_free(CyAes *a)
{
    for (int id = 0; id < CY_A_MAPPABLE; id++) free((char *)*slot(a, (cy_aes_id)id));
    free((char *)a->color);
    memset(a, 0, sizeof *a);
}

CyAes cy_aes_merge(const CyAes *plot, const CyAes *layer, int inherit)
{
    CyAes r;
    memset(&r, 0, sizeof r);
    for (int id = 0; id < CY_A_MAPPABLE; id++) {
        const char *s = cy_aes_get(layer, (cy_aes_id)id);
        if (!s && inherit) s = cy_aes_get(plot, (cy_aes_id)id);
        *slot(&r, (cy_aes_id)id) = s;
    }
    return r;
}

int cy_aes_is_x(cy_aes_id id)
{
    return id == CY_A_X || id == CY_A_XMIN || id == CY_A_XMAX || id == CY_A_XEND ||
           id == CY_A_XINTERCEPT;
}

int cy_aes_is_y(cy_aes_id id)
{
    return id == CY_A_Y || id == CY_A_YMIN || id == CY_A_YMAX || id == CY_A_YEND ||
           id == CY_A_YINTERCEPT || id == CY_A_LOWER || id == CY_A_MIDDLE || id == CY_A_UPPER ||
           id == CY_A_YMIN_FINAL || id == CY_A_YMAX_FINAL;
}

/* Copies the identifier at s (letters, digits, '_', '.') into out;
 * returns its length (0 if none or too long). */
static size_t ident(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    while (s[n] && (isalnum((unsigned char)s[n]) || s[n] == '_' || s[n] == '.')) n++;
    if (n == 0 || n >= cap) return 0;
    memcpy(out, s, n);
    out[n] = 0;
    return n;
}

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

/* "name(" at s, after spaces: returns the text after "(" or NULL. */
static const char *call_open(const char *s, const char *name)
{
    s = skip_ws(s);
    size_t n = strlen(name);
    if (strncmp(s, name, n) != 0) return NULL;
    s = skip_ws(s + n);
    return *s == '(' ? s + 1 : NULL;
}

/* ")" then the end of the string. */
static int closes(const char *s)
{
    s = skip_ws(s);
    if (*s != ')') return 0;
    return *skip_ws(s + 1) == 0;
}

/* Replaces after_stat(x) / stat(x) calls by x (after_scale too when
 * `scale`); counts the after_stat ones. */
static void strip_stage(cy_expr *e, int scale, int *nstat)
{
    for (int i = 0; i < e->nargs; i++) {
        cy_expr *a = e->args[i];
        int stat = a->kind == CY_EX_CALL && a->nargs == 1 && !a->argnames[0] &&
                   (!strcmp(a->str, "after_stat") || !strcmp(a->str, "stat"));
        int scl = scale && a->kind == CY_EX_CALL && a->nargs == 1 && !strcmp(a->str, "after_scale");
        if (stat || scl) {
            if (stat) (*nstat)++;
            e->args[i] = a->args[0];
            a->nargs = 0; /* the argument moved up */
            cy_expr_free(a);
            i--;
            continue;
        }
        strip_stage(a, scale, nstat);
    }
}

/* ..name.. somewhere in the text (outside strings) */
static int has_dots(const char *s)
{
    char q = 0;
    for (const char *c = s; *c; c++) {
        if (q) {
            if (*c == '\\' && c[1]) c++;
            else if (*c == q) q = 0;
            continue;
        }
        if (*c == '"' || *c == '\'' || *c == '`') {
            q = *c;
            continue;
        }
        if (c[0] == '.' && c[1] == '.' && (c == s || !(isalnum((unsigned char)c[-1]) || c[-1] == '_' || c[-1] == '.')) &&
            (isalpha((unsigned char)c[2]) || c[2] == '_')) {
            const char *d = c + 2;
            while (isalnum((unsigned char)*d) || *d == '_' || *d == '.') d++;
            if (d - c > 4 && d[-1] == '.' && d[-2] == '.') return 1;
        }
    }
    return 0;
}

/* The expression with the after_stat() wrappers removed, wrapped in a
 * dummy call so that the top level can be replaced too. */
static cy_expr *parse_stripped(const char *expr, int scale, int *nstat)
{
    cy_expr *e;
    char err[8];
    if (cy_expr_parse(expr, &e, err, sizeof err)) return NULL;
    cy_expr *box = calloc(1, sizeof *box);
    cy_expr **args = malloc(sizeof *args);
    char **names = calloc(1, sizeof *names);
    if (!box || !args || !names) {
        free(box), free(args), free(names);
        cy_expr_free(e);
        return NULL;
    }
    box->kind = CY_EX_CALL;
    box->nargs = 1, box->args = args, box->argnames = names;
    args[0] = e;
    *nstat = 0;
    strip_stage(box, scale, nstat);
    return box;
}

void cy_aes_label(const char *expr, cy_aes_id a, const CyDataFrame *df, char *out, size_t size)
{
    if (expr && df && cy_df_find(df, expr) >= 0) {
        snprintf(out, size, "%s", expr);
        return;
    }
    int nstat;
    cy_expr *box = expr ? parse_stripped(expr, 1, &nstat) : NULL;
    if (!box) { /* not an expression: as written */
        snprintf(out, size, "%s", expr ? expr : cy_aes_name(a));
        return;
    }
    const cy_expr *e = box->args[0];
    if (e->kind == CY_EX_NUM || e->kind == CY_EX_STR || e->kind == CY_EX_BOOL || e->kind == CY_EX_NA ||
        e->kind == CY_EX_NULL)
        snprintf(out, size, "%s", cy_aes_name(a)); /* a constant */
    else
        cy_expr_deparse(e, out, size);
    cy_expr_free(box);
}

int cy_stage_parse(const char *expr, cy_stage *st, char *err, size_t errsz)
{
    memset(st, 0, sizeof *st);
    st->alpha = NAN;
    if (!expr) return 0;
    const char *s = skip_ws(expr), *a;
    if ((a = call_open(s, "after_scale"))) {
        char name[32];
        const char *in = call_open(a, "alpha");
        const char *p = skip_ws(in ? in : a);
        size_t n = ident(p, name, sizeof name);
        if (!n) goto bad_scale;
        if (strcmp(name, "colour") == 0 || strcmp(name, "color") == 0) st->src = CY_A_COLOUR;
        else if (strcmp(name, "fill") == 0) st->src = CY_A_FILL;
        else goto bad_scale;
        p = skip_ws(p + n);
        if (in) {
            if (*p != ',') goto bad_scale;
            char *end;
            st->alpha = strtod(p + 1, &end);
            if (end == p + 1) goto bad_scale;
            p = skip_ws(end);
            if (*p != ')') goto bad_scale;
            p++;
        }
        if (!closes(p)) goto bad_scale;
        st->kind = CY_STAGE_AFTER_SCALE;
        return 0;
    }
    /* after_stat() anywhere, or ..name.. (ggplot2 < 3.3): computed; the
     * parser reads ..name.. as name */
    if (strstr(s, "stat(") || has_dots(s)) {
        int nstat;
        cy_expr *box = parse_stripped(s, 0, &nstat);
        if (box && (nstat > 0 || has_dots(s))) {
            st->kind = CY_STAGE_AFTER_STAT;
            if (cy_expr_deparse(box->args[0], st->expr, sizeof st->expr) >= sizeof st->expr) {
                cy_expr_free(box);
                snprintf(err, errsz, "after_stat(): the expression is too long");
                return -1;
            }
        }
        cy_expr_free(box);
    }
    return 0;
bad_scale:
    snprintf(err, errsz, "after_scale() supports colour, fill or alpha(colour|fill, value) for now");
    return -1;
}
