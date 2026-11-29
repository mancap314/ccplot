/* SPDX-License-Identifier: MIT */
#include "grammar/aes.h"

#include <stddef.h>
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
