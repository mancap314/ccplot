/*
 * Stroking: turns polylines into fillable outlines.
 * SPDX-License-Identifier: MIT
 *
 * A stroke is emitted as a union of simple pieces: one quad per segment, plus
 * join and cap pieces. All pieces get the same winding, so a non-zero fill
 * yields their exact union. Overlaps are never painted twice, so
 * semi-transparent strokes stay uniform.
 */
#ifndef CY_RASTER_STROKE_H
#define CY_RASTER_STROKE_H

#include "raster/canvas.h"

/* The defaults are R/grid's: round caps and round joins, mitre limit 10. */
typedef enum { CY_CAP_ROUND = 0, CY_CAP_BUTT, CY_CAP_SQUARE } cy_line_cap;
typedef enum { CY_JOIN_ROUND = 0, CY_JOIN_MITER, CY_JOIN_BEVEL } cy_line_join;

#define CY_MAX_DASHES 16

typedef struct {
    double width;        /* user-space line width */
    cy_line_cap cap;
    cy_line_join join;
    double miter_limit;  /* mitre length / line width; <= 0 means 10 */
    double dashes[CY_MAX_DASHES]; /* on/off lengths in user units */
    int ndash;           /* 0 = solid */
    double dash_offset;
} cy_stroke_style;

/* A solid style with the given width and R defaults. */
cy_stroke_style cy_stroke_style_default(double width);

/*
 * Sets the dash pattern from an R line type: "solid", "dashed", "dotted",
 * "dotdash", "longdash", "twodash", "blank", "0".."6", or a string of 2, 4, 6
 * or 8 hex digits giving on/off lengths ("44", "13", "F5"...). As in R, each
 * digit is a multiple of the line width, with a unit of at least 1.
 * Returns 0 on success, 1 for "blank" (draw nothing), -1 if invalid (the
 * style is left solid).
 */
int cy_stroke_set_linetype(cy_stroke_style *st, const char *lty);

/* Splits device-space contours into dashes (open contours appended to `out`).
 * `dashes` holds on/off lengths. The pattern restarts at each contour, shifted
 * by `offset`. */
void cy_dash_polyset(const cy_polyset *in, const double *dashes, int ndash, double offset,
                     cy_polyset *out);

/* Strokes the device-space contours of `in` with device-space `width`,
 * appending closed pieces to `out`. Ignores the dash fields. */
void cy_stroke_polyset(const cy_polyset *in, double width, cy_line_cap cap,
                       cy_line_join join, double miter_limit, cy_polyset *out);

/* Strokes a user-space path with the current transform and clip. */
void cy_canvas_stroke_path(CyCanvas *cv, const CyPath *p, const cy_stroke_style *st,
                           cy_rgba c);

#endif /* CY_RASTER_STROKE_H */
