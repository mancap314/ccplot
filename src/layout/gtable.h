/*
 * A small grid layout (R's gtable): rows and columns with fixed sizes or
 * flexible "null" weights, plus text cells sized like ggplot2's titleGrob.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_LAYOUT_GTABLE_H
#define CC_LAYOUT_GTABLE_H

#include "raster/text.h"
#include "theme/theme.h"

typedef struct { double x0, y0, x1, y1; } cc_box;

#define CC_GT_MAX 48

typedef struct {
    double size[CC_GT_MAX];   /* fixed size in px, or weight when null */
    int null[CC_GT_MAX];      /* 1: flexible track */
    double pos[CC_GT_MAX + 1];/* computed start positions */
    int n;
} cc_tracks;

typedef struct {
    cc_tracks rows, cols;
    /* > 0: flexible tracks keep this height per unit row weight over width
     * per unit column weight (grid's respect), the table centred */
    double respect;
} cc_gtable;

void cc_gt_init(cc_gtable *g);
/* Add a track and return its index. */
int cc_gt_add_row(cc_gtable *g, double size_px);
int cc_gt_add_col(cc_gtable *g, double size_px);
int cc_gt_add_null_row(cc_gtable *g, double weight);
int cc_gt_add_null_col(cc_gtable *g, double weight);
/* Lays the table out in the box; null tracks share what fixed tracks leave
 * (never negative). Returns 0, or -1 if the fixed tracks do not fit. */
int cc_gt_layout(cc_gtable *g, cc_box area);
/* Box spanning rows t..b and columns l..r (inclusive). */
cc_box cc_gt_cell(const cc_gtable *g, int t, int l, int b, int r);

/* --- text cells (ggplot2's titleGrob) ------------------------------------ */

/* Width and height in px of a text element cell (text extents after
 * rotation, plus the font descent and the element margins), or 0 x 0 when
 * the element is blank or the string empty. `pt` is px per point. */
typedef struct { double w, h; } cc_size;
cc_size cc_text_cell(cc_fontset *fs, const cc_text_el *el, const char *s, double pt);

/* Draws text inside a cell the way titleGrob does: the anchor is placed at
 * rotate_just(angle, hjust, vjust) within the cell's content area. */
void cc_text_in_cell(CcCanvas *cv, cc_fontset *fs, const cc_text_el *el, const char *s, double pt,
                     cc_box cell);

/* ggplot2's rotate_just(): justification of a rotated text box within its
 * cell. */
void cc_rotate_just(double angle, double hjust, double vjust, double *hnew, double *vnew);

/* Line / rectangle theme elements in px (`lw` is px per linewidth unit). */
void cc_draw_line_el(CcCanvas *cv, const cc_line_el *el, double lw, double x0, double y0, double x1,
                     double y1);
void cc_draw_rect_el(CcCanvas *cv, const cc_rect_el *el, double lw, cc_box b);

#endif /* CC_LAYOUT_GTABLE_H */
