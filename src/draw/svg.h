/*
 * SVG backend: writes a display list as an SVG 1.1 document.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DRAW_SVG_H
#define CY_DRAW_SVG_H

#include <stddef.h>

#include "draw/dlist.h"

typedef struct {
    int text_as_paths; /* glyph outlines instead of <text> (exact, not selectable) */
    double width_pt, height_pt; /* document size; <= 0: the list's pixels as px */
} cy_svg_opts;

/*
 * The SVG of `dl`: paths in device coordinates (transforms applied, stroke
 * widths and dashes scaled), clip rectangles as clipPaths, text as <text>
 * in Liberation Sans laid out with `fs` (the raster backend's metrics), and
 * rasters as embedded PNG images. Returns a NUL-terminated string to free(),
 * or NULL when out of memory; *len (if given) gets its length.
 */
char *cy_svg_write(const cy_dlist *dl, cy_fontset *fs, const cy_svg_opts *o, size_t *len);

#endif /* CY_DRAW_SVG_H */
