/*
 * Stroking: turns polylines into fillable outlines.
 * SPDX-License-Identifier: MIT
 *
 * A stroke is emitted as a union of simple pieces: one quad per segment, plus
 * join and cap pieces. All pieces get the same winding, so a non-zero fill
 * yields their exact union. Overlaps are never painted twice, so
 * semi-transparent strokes stay uniform.
 */
#ifndef CC_RASTER_STROKE_H
#define CC_RASTER_STROKE_H

#include "raster/canvas.h"

/* The defaults are R/grid's: round caps and round joins, mitre limit 10. */
typedef enum { CC_CAP_ROUND = 0, CC_CAP_BUTT, CC_CAP_SQUARE } cc_line_cap;
typedef enum { CC_JOIN_ROUND = 0, CC_JOIN_MITER, CC_JOIN_BEVEL } cc_line_join;

#define CC_MAX_DASHES 16

typedef struct {
    double width;        /* user-space line width */
    cc_line_cap cap;
    cc_line_join join;
    double miter_limit;  /* mitre length / line width; <= 0 means 10 */
    double dashes[CC_MAX_DASHES]; /* on/off lengths in user units */
    int ndash;           /* 0 = solid */
    double dash_offset;
} cc_stroke_style;

/* A solid style with the given width and R defaults. */
cc_stroke_style cc_stroke_style_default(double width);

/* Strokes the device-space contours of `in` with device-space `width`,
 * appending closed pieces to `out`. Ignores the dash fields. */
void cc_stroke_polyset(const cc_polyset *in, double width, cc_line_cap cap,
                       cc_line_join join, double miter_limit, cc_polyset *out);

/* Strokes a user-space path with the current transform and clip. */
void cc_canvas_stroke_path(CcCanvas *cv, const CcPath *p, const cc_stroke_style *st,
                           cc_rgba c);

#endif /* CC_RASTER_STROKE_H */
