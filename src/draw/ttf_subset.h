/*
 * TrueType subsetting for PDF embedding: the font keeps its glyph indices
 * (so a PDF can address glyphs directly, CIDToGIDMap /Identity), but only
 * the used glyphs (and the components of composite ones) keep outlines.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DRAW_TTF_SUBSET_H
#define CY_DRAW_TTF_SUBSET_H

#include <stddef.h>

/* Metrics read from a TrueType font (font units). */
typedef struct {
    int units_per_em;
    int num_glyphs;
    int bbox[4];       /* xMin, yMin, xMax, yMax (head) */
    int ascent, descent; /* hhea */
    int cap_height;    /* OS/2 (version 2+), else the ascent */
    double italic_angle; /* post */
} cy_ttf_info;

/* Reads the metrics. 0, or -1 for data that is not a usable TrueType font. */
int cy_ttf_info_read(const unsigned char *font, size_t len, cy_ttf_info *info);

/*
 * A TrueType file holding the glyph outlines of used[g] != 0 (glyph 0 and
 * composite components are added; `used` has num_glyphs entries and is
 * updated). Tables kept: cmap, cvt, fpgm, glyf, head, hhea, hmtx, loca,
 * maxp, name, OS/2, post (as format 3), prep. Returns a buffer to free(),
 * or NULL; *out_len gets its size.
 */
unsigned char *cy_ttf_subset(const unsigned char *font, size_t len, unsigned char *used, size_t *out_len);

#endif /* CY_DRAW_TTF_SUBSET_H */
