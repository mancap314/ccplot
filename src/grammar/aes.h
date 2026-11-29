/*
 * Aesthetics: identifiers, mapping copies, merging.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_GRAMMAR_AES_H
#define CC_GRAMMAR_AES_H

#include "ccplot.h"

typedef enum {
    CC_A_X, CC_A_Y,
    CC_A_COLOUR, CC_A_FILL, CC_A_SIZE, CC_A_SHAPE, CC_A_ALPHA,
    CC_A_LINETYPE, CC_A_LINEWIDTH, CC_A_GROUP, CC_A_LABEL, CC_A_WEIGHT,
    CC_A_XMIN, CC_A_XMAX, CC_A_YMIN, CC_A_YMAX, CC_A_XEND, CC_A_YEND,
    CC_A_XINTERCEPT, CC_A_YINTERCEPT, CC_A_INTERCEPT, CC_A_SLOPE,
    CC_A_LOWER, CC_A_MIDDLE, CC_A_UPPER, CC_A_Z,
    /* internal (not in CcAes): geom_boxplot's whisker-or-outlier extent,
     * which trains the y scale as in ggplot2 */
    CC_A_YMIN_FINAL, CC_A_YMAX_FINAL,
    CC_A_COUNT
} cc_aes_id;

/* Aesthetics below this id can be mapped (have a CcAes field). */
#define CC_A_MAPPABLE CC_A_YMIN_FINAL

/* ggplot2 name of an aesthetic ("x", "colour", ...). */
const char *cc_aes_name(cc_aes_id id);

/* The mapping string for `id` in `a` (colour also checks the `color`
 * alias), or NULL. */
const char *cc_aes_get(const CcAes *a, cc_aes_id id);

/* Deep copy with all strings duplicated; `color` folded into `colour`. */
CcAes cc_aes_copy(const CcAes *a);
void cc_aes_free(CcAes *a);

/* Layer mapping combined with the plot mapping (layer entries win), as
 * ggplot2 does when inherit.aes = TRUE. The result borrows the strings. */
CcAes cc_aes_merge(const CcAes *plot, const CcAes *layer, int inherit);

/*
 * Staged mappings (ggplot2's after_stat() / after_scale()):
 *   after_stat(expr), stat(expr), or any expression using after_stat() or
 *   ..name..: evaluated on the variables the stat computes, e.g.
 *   after_stat(count / max(count)) or ..density.. * 100
 *   after_scale(aes), after_scale(alpha(aes, a))  another aesthetic's scaled
 *                                                 colour, optionally with alpha
 */
typedef enum { CC_STAGE_START, CC_STAGE_AFTER_STAT, CC_STAGE_AFTER_SCALE } cc_stage_kind;
typedef struct {
    cc_stage_kind kind;
    char expr[256]; /* after_stat: the expression, after_stat() removed */
    cc_aes_id src;  /* after_scale: CC_A_COLOUR or CC_A_FILL */
    double alpha;   /* after_scale: NaN = keep */
} cc_stage;

/* Classifies a mapping string. 0, or -1 with `err` set for an
 * after_scale() form outside the supported subset. */
int cc_stage_parse(const char *expr, cc_stage *st, char *err, size_t errsz);

/* The default axis or legend title of a mapping (ggplot2's make_labels()):
 * after_stat() / after_scale() and ..dots.. removed, then deparsed; the
 * aesthetic's name for a constant; a column name of `df` as written. */
void cc_aes_label(const char *expr, cc_aes_id a, const CcDataFrame *df, char *out, size_t size);

/* True for the x-like / y-like position aesthetics. */
int cc_aes_is_x(cc_aes_id id);
int cc_aes_is_y(cc_aes_id id);

#endif /* CC_GRAMMAR_AES_H */
