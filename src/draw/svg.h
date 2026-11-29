/*
 * SVG backend: writes a display list as an SVG 1.1 document.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_DRAW_SVG_H
#define CC_DRAW_SVG_H

#include <stddef.h>

#include "draw/dlist.h"

typedef struct {
    int text_as_paths; /* glyph outlines instead of <text> (exact, not selectable) */
    double width_pt, height_pt; /* document size; <= 0: the list's pixels as px */
} cc_svg_opts;

/*
 * The SVG of `dl`: paths in device coordinates (transforms applied, stroke
 * widths and dashes scaled), clip rectangles as clipPaths, text as <text>
 * in Liberation Sans laid out with `fs` (the raster backend's metrics), and
 * rasters as embedded PNG images. Returns a NUL-terminated string to free(),
 * or NULL when out of memory; *len (if given) gets its length.
 */
char *cc_svg_write(const cc_dlist *dl, cc_fontset *fs, const cc_svg_opts *o, size_t *len);

#endif /* CC_DRAW_SVG_H */
