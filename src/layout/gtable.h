/*
 * A small grid layout (R's gtable): rows and columns with fixed sizes or
 * flexible "null" weights, plus text cells sized like ggplot2's titleGrob.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_LAYOUT_GTABLE_H
#define CY_LAYOUT_GTABLE_H

#include "raster/text.h"
#include "theme/theme.h"

typedef struct { double x0, y0, x1, y1; } cy_box;

#define CY_GT_MAX 48

typedef struct {
    double size[CY_GT_MAX];   /* fixed size in px, or weight when null */
    int null[CY_GT_MAX];      /* 1: flexible track */
    double pos[CY_GT_MAX + 1];/* computed start positions */
    int n;
} cy_tracks;

typedef struct {
    cy_tracks rows, cols;
    /* > 0: flexible tracks keep this height per unit row weight over width
     * per unit column weight (grid's respect), the table centred */
    double respect;
} cy_gtable;

void cy_gt_init(cy_gtable *g);
/* Add a track and return its index. */
int cy_gt_add_row(cy_gtable *g, double size_px);
int cy_gt_add_col(cy_gtable *g, double size_px);
int cy_gt_add_null_row(cy_gtable *g, double weight);
int cy_gt_add_null_col(cy_gtable *g, double weight);
/* Lays the table out in the box; null tracks share what fixed tracks leave
 * (never negative). Returns 0, or -1 if the fixed tracks do not fit. */
int cy_gt_layout(cy_gtable *g, cy_box area);
/* Box spanning rows t..b and columns l..r (inclusive). */
cy_box cy_gt_cell(const cy_gtable *g, int t, int l, int b, int r);

/* --- text cells (ggplot2's titleGrob) ------------------------------------ */

/* Width and height in px of a text element cell (text extents after
 * rotation, plus the font descent and the element margins), or 0 x 0 when
 * the element is blank or the string empty. `pt` is px per point. */
typedef struct { double w, h; } cy_size;
cy_size cy_text_cell(cy_fontset *fs, const cy_text_el *el, const char *s, double pt);

/* Draws text inside a cell the way titleGrob does: the anchor is placed at
 * rotate_just(angle, hjust, vjust) within the cell's content area. */
void cy_text_in_cell(CyCanvas *cv, cy_fontset *fs, const cy_text_el *el, const char *s, double pt,
                     cy_box cell);

/* ggplot2's rotate_just(): justification of a rotated text box within its
 * cell. */
void cy_rotate_just(double angle, double hjust, double vjust, double *hnew, double *vnew);

/* Line / rectangle theme elements in px (`lw` is px per linewidth unit). */
void cy_draw_line_el(CyCanvas *cv, const cy_line_el *el, double lw, double x0, double y0, double x1,
                     double y1);
void cy_draw_rect_el(CyCanvas *cv, const cy_rect_el *el, double lw, cy_box b);

#endif /* CY_LAYOUT_GTABLE_H */
