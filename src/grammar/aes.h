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

/* True for the x-like / y-like position aesthetics. */
int cc_aes_is_x(cc_aes_id id);
int cc_aes_is_y(cc_aes_id id);

#endif /* CC_GRAMMAR_AES_H */
