/*
 * Aesthetics: identifiers, mapping copies, merging.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_GRAMMAR_AES_H
#define CY_GRAMMAR_AES_H

#include "cyplot.h"

typedef enum {
    CY_A_X, CY_A_Y,
    CY_A_COLOUR, CY_A_FILL, CY_A_SIZE, CY_A_SHAPE, CY_A_ALPHA,
    CY_A_LINETYPE, CY_A_LINEWIDTH, CY_A_GROUP, CY_A_LABEL, CY_A_WEIGHT,
    CY_A_XMIN, CY_A_XMAX, CY_A_YMIN, CY_A_YMAX, CY_A_XEND, CY_A_YEND,
    CY_A_XINTERCEPT, CY_A_YINTERCEPT, CY_A_INTERCEPT, CY_A_SLOPE,
    CY_A_LOWER, CY_A_MIDDLE, CY_A_UPPER, CY_A_Z, CY_A_SUBGROUP,
    /* internal (not in CyAes): geom_boxplot's whisker-or-outlier extent,
     * which trains the y scale as in ggplot2 */
    CY_A_YMIN_FINAL, CY_A_YMAX_FINAL,
    CY_A_COUNT
} cy_aes_id;

/* Aesthetics below this id can be mapped (have a CyAes field). */
#define CY_A_MAPPABLE CY_A_YMIN_FINAL

/* ggplot2 name of an aesthetic ("x", "colour", ...). */
const char *cy_aes_name(cy_aes_id id);

/* The mapping string for `id` in `a` (colour also checks the `color`
 * alias), or NULL. */
const char *cy_aes_get(const CyAes *a, cy_aes_id id);

/* Deep copy with all strings duplicated; `color` folded into `colour`. */
CyAes cy_aes_copy(const CyAes *a);
void cy_aes_free(CyAes *a);

/* Layer mapping combined with the plot mapping (layer entries win), as
 * ggplot2 does when inherit.aes = TRUE. The result borrows the strings. */
CyAes cy_aes_merge(const CyAes *plot, const CyAes *layer, int inherit);

/*
 * Staged mappings (ggplot2's after_stat() / after_scale()):
 *   after_stat(expr), stat(expr), or any expression using after_stat() or
 *   ..name..: evaluated on the variables the stat computes, e.g.
 *   after_stat(count / max(count)) or ..density.. * 100
 *   after_scale(aes), after_scale(alpha(aes, a))  another aesthetic's scaled
 *                                                 colour, optionally with alpha
 */
typedef enum { CY_STAGE_START, CY_STAGE_AFTER_STAT, CY_STAGE_AFTER_SCALE } cy_stage_kind;
typedef struct {
    cy_stage_kind kind;
    char expr[256]; /* after_stat: the expression, after_stat() removed */
    cy_aes_id src;  /* after_scale: CY_A_COLOUR or CY_A_FILL */
    double alpha;   /* after_scale: NaN = keep */
} cy_stage;

/* Classifies a mapping string. 0, or -1 with `err` set for an
 * after_scale() form outside the supported subset. */
int cy_stage_parse(const char *expr, cy_stage *st, char *err, size_t errsz);

/* The default axis or legend title of a mapping (ggplot2's make_labels()):
 * after_stat() / after_scale() and ..dots.. removed, then deparsed; the
 * aesthetic's name for a constant; a column name of `df` as written. */
void cy_aes_label(const char *expr, cy_aes_id a, const CyDataFrame *df, char *out, size_t size);

/* True for the x-like / y-like position aesthetics. */
int cy_aes_is_x(cy_aes_id id);
int cy_aes_is_y(cy_aes_id id);

#endif /* CY_GRAMMAR_AES_H */
