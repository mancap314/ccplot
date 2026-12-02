/*
 * PDF backend: writes a display list as a one-page PDF 1.4 document.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DRAW_PDF_H
#define CY_DRAW_PDF_H

#include <stddef.h>

#include "draw/dlist.h"

typedef struct {
    double width_pt, height_pt; /* page size; <= 0: the list's pixels at 96 dpi */
} cy_pdf_opts;

/*
 * The PDF of `dl`: a Flate-compressed content stream with paths in device
 * coordinates under one scaling to points, transparency through ExtGState
 * (/ca, /CA), clip rectangles, text as real text in the embedded Liberation
 * Sans faces (TrueType subsets, CIDFontType2 with Identity-H encoding and a
 * ToUnicode map, glyphs placed with cyplot's layout and kerning) and rasters
 * as images with a soft mask. Returns the bytes to free(), or NULL when out
 * of memory; *len gets their count.
 */
unsigned char *cy_pdf_write(const cy_dlist *dl, cy_fontset *fs, const cy_pdf_opts *o, size_t *len);

#endif /* CY_DRAW_PDF_H */
