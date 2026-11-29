/* SPDX-License-Identifier: MIT */
#include "grammar/aes.h"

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
} AES[CC_A_COUNT] = {
    [CC_A_X] = { "x", offsetof(CcAes, x) },
    [CC_A_Y] = { "y", offsetof(CcAes, y) },
    [CC_A_COLOUR] = { "colour", offsetof(CcAes, colour) },
    [CC_A_FILL] = { "fill", offsetof(CcAes, fill) },
    [CC_A_SIZE] = { "size", offsetof(CcAes, size) },
    [CC_A_SHAPE] = { "shape", offsetof(CcAes, shape) },
    [CC_A_ALPHA] = { "alpha", offsetof(CcAes, alpha) },
    [CC_A_LINETYPE] = { "linetype", offsetof(CcAes, linetype) },
    [CC_A_LINEWIDTH] = { "linewidth", offsetof(CcAes, linewidth) },
    [CC_A_GROUP] = { "group", offsetof(CcAes, group) },
    [CC_A_LABEL] = { "label", offsetof(CcAes, label) },
    [CC_A_WEIGHT] = { "weight", offsetof(CcAes, weight) },
    [CC_A_XMIN] = { "xmin", offsetof(CcAes, xmin) },
    [CC_A_XMAX] = { "xmax", offsetof(CcAes, xmax) },
    [CC_A_YMIN] = { "ymin", offsetof(CcAes, ymin) },
    [CC_A_YMAX] = { "ymax", offsetof(CcAes, ymax) },
    [CC_A_XEND] = { "xend", offsetof(CcAes, xend) },
    [CC_A_YEND] = { "yend", offsetof(CcAes, yend) },
    [CC_A_XINTERCEPT] = { "xintercept", offsetof(CcAes, xintercept) },
    [CC_A_YINTERCEPT] = { "yintercept", offsetof(CcAes, yintercept) },
    [CC_A_INTERCEPT] = { "intercept", offsetof(CcAes, intercept) },
    [CC_A_SLOPE] = { "slope", offsetof(CcAes, slope) },
    [CC_A_LOWER] = { "lower", offsetof(CcAes, lower) },
    [CC_A_MIDDLE] = { "middle", offsetof(CcAes, middle) },
    [CC_A_UPPER] = { "upper", offsetof(CcAes, upper) },
    [CC_A_Z] = { "z", offsetof(CcAes, z) },
    [CC_A_YMIN_FINAL] = { "ymin_final", 0 },
    [CC_A_YMAX_FINAL] = { "ymax_final", 0 },
};

static const char **slot(CcAes *a, cc_aes_id id) { return (const char **)((char *)a + AES[id].offset); }
static const char *const *cslot(const CcAes *a, cc_aes_id id)
{
    return (const char *const *)((const char *)a + AES[id].offset);
}

const char *cc_aes_name(cc_aes_id id) { return id < CC_A_COUNT ? AES[id].name : "?"; }

const char *cc_aes_get(const CcAes *a, cc_aes_id id)
{
    if (!a || id >= CC_A_MAPPABLE) return NULL;
    const char *s = *cslot(a, id);
    if (!s && id == CC_A_COLOUR) s = a->color;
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

CcAes cc_aes_copy(const CcAes *a)
{
    CcAes r;
    memset(&r, 0, sizeof r);
    if (!a) return r;
    for (int id = 0; id < CC_A_MAPPABLE; id++) *slot(&r, (cc_aes_id)id) = dupstr(cc_aes_get(a, (cc_aes_id)id));
    return r;
}

void cc_aes_free(CcAes *a)
{
    for (int id = 0; id < CC_A_MAPPABLE; id++) free((char *)*slot(a, (cc_aes_id)id));
    free((char *)a->color);
    memset(a, 0, sizeof *a);
}

CcAes cc_aes_merge(const CcAes *plot, const CcAes *layer, int inherit)
{
    CcAes r;
    memset(&r, 0, sizeof r);
    for (int id = 0; id < CC_A_MAPPABLE; id++) {
        const char *s = cc_aes_get(layer, (cc_aes_id)id);
        if (!s && inherit) s = cc_aes_get(plot, (cc_aes_id)id);
        *slot(&r, (cc_aes_id)id) = s;
    }
    return r;
}

int cc_aes_is_x(cc_aes_id id)
{
    return id == CC_A_X || id == CC_A_XMIN || id == CC_A_XMAX || id == CC_A_XEND ||
           id == CC_A_XINTERCEPT;
}

int cc_aes_is_y(cc_aes_id id)
{
    return id == CC_A_Y || id == CC_A_YMIN || id == CC_A_YMAX || id == CC_A_YEND ||
           id == CC_A_YINTERCEPT || id == CC_A_LOWER || id == CC_A_MIDDLE || id == CC_A_UPPER ||
           id == CC_A_YMIN_FINAL || id == CC_A_YMAX_FINAL;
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

int cc_stage_parse(const char *expr, cc_stage *st, char *err, size_t errsz)
{
    memset(st, 0, sizeof *st);
    st->alpha = NAN;
    if (!expr) return 0;
    const char *s = skip_ws(expr), *a;
    /* ..name.. (ggplot2 < 3.3) */
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len > 4 && strncmp(s, "..", 2) == 0 && strncmp(s + len - 2, "..", 2) == 0) {
        size_t n = len - 4;
        if (n >= sizeof st->var) goto bad_stat;
        memcpy(st->var, s + 2, n);
        st->var[n] = 0;
        for (size_t i = 0; i < n; i++)
            if (!(isalnum((unsigned char)st->var[i]) || st->var[i] == '_')) goto bad_stat;
        st->kind = CC_STAGE_AFTER_STAT;
        return 0;
    }
    if ((a = call_open(s, "after_stat")) || (a = call_open(s, "stat"))) {
        a = skip_ws(a);
        size_t n = ident(a, st->var, sizeof st->var);
        if (!n || !closes(a + n)) goto bad_stat;
        st->kind = CC_STAGE_AFTER_STAT;
        return 0;
    }
    if ((a = call_open(s, "after_scale"))) {
        char name[32];
        const char *in = call_open(a, "alpha");
        const char *p = skip_ws(in ? in : a);
        size_t n = ident(p, name, sizeof name);
        if (!n) goto bad_scale;
        if (strcmp(name, "colour") == 0 || strcmp(name, "color") == 0) st->src = CC_A_COLOUR;
        else if (strcmp(name, "fill") == 0) st->src = CC_A_FILL;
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
        st->kind = CC_STAGE_AFTER_SCALE;
        return 0;
    }
    return 0;
bad_stat:
    snprintf(err, errsz, "after_stat() takes the name of a computed variable for now, e.g. after_stat(count)");
    return -1;
bad_scale:
    snprintf(err, errsz, "after_scale() supports colour, fill or alpha(colour|fill, value) for now");
    return -1;
}
