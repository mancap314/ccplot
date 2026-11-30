/*
 * Text: font loading, measurement and drawing (glyph outlines as paths).
 * SPDX-License-Identifier: MIT
 *
 * Glyph outlines from stb_truetype are filled with ccplot's own rasterizer,
 * so text gets the same anti-aliasing as every other shape, with sub-pixel
 * positioning and arbitrary rotation. Outlines are cached per font.
 *
 * Sizes are font sizes in device pixels (the em size). A size of `pt` points
 * at `dpi` is pt * dpi / 72 pixels.
 *
 * Justification follows R's grid. hjust is a fraction of the text width.
 * vjust is a fraction of a font-wide box: from the last baseline up to the
 * ascent of "M" (plus the line steps of a multi-line block). 0 puts the
 * baseline on the anchor (descenders hang below), and all strings of one size
 * align the same way.
 */
#ifndef CC_RASTER_TEXT_H
#define CC_RASTER_TEXT_H

#include "raster/canvas.h"
#include "raster/fonts.h"

typedef struct cc_fontset cc_fontset;

/* A set of the embedded faces with glyph caches. Not thread-safe: use one
 * per render. Returns NULL if a font cannot be initialised. */
cc_fontset *cc_fontset_new(void);
void cc_fontset_free(cc_fontset *fs);

/* Font-wide vertical metrics in pixels at `size` (positive values). */
typedef struct {
    double ascent;   /* hhea ascender  */
    double descent;  /* hhea descender, as a positive distance */
    double line_gap;
} cc_font_vmetrics;

cc_font_vmetrics cc_font_metrics(cc_fontset *fs, cc_font_face face, double size);

/*
 * Metrics of a (possibly multi-line, '\n'-separated) UTF-8 string. Lines are
 * `lineheight * size` apart. The bottom reference is the last line's
 * baseline.
 */
typedef struct {
    double width;    /* advance width of the widest line, with kerning */
    double ascent;   /* ink extent above the last baseline (top of the block) */
    double descent;  /* ink extent below the last baseline (>= 0) */
    int nlines;
} cc_text_metrics;

cc_text_metrics cc_text_measure(cc_fontset *fs, cc_font_face face, double size,
                                double lineheight, const char *utf8);

/* Advance width of a single line (stops at '\n'). */
double cc_text_width(cc_fontset *fs, cc_font_face face, double size, const char *utf8);

/*
 * Draws text with anchor (x, y) in user space (the canvas transform and clip
 * apply), rotated by `angle` degrees counter-clockwise. Each line is
 * justified by `hjust` within its own width, as in grid.
 */
/* Loads the glyphs of utf8 into fs's cache now. Drawing text loads glyphs
 * on first use; after this, drawing utf8 only reads the cache, so several
 * threads may draw it at once. */
void cc_fontset_preload(cc_fontset *fs, cc_font_face face, const char *utf8);

void cc_canvas_text(CcCanvas *cv, cc_fontset *fs, cc_font_face face, double size,
                    double lineheight, const char *utf8, double x, double y, double hjust,
                    double vjust, double angle, cc_rgba col);

/* Appends the outline of a single line of text, with its baseline origin at
 * (0,0) in y-down pixel units, to `p`. Returns the advance width. */
double cc_text_path(cc_fontset *fs, cc_font_face face, double size, const char *utf8,
                    CcPath *p);

/* Font-wide text extents used for layout, as grid/ggplot2 measure them:
 * the ascent of "M" and the descent of "gjpqyQ" (both >= 0). */
double cc_text_m_ascent(cc_fontset *fs, cc_font_face face, double size);
double cc_text_g_descent(cc_fontset *fs, cc_font_face face, double size);

/* One glyph of a laid-out line (what cc_canvas_text() draws): the font's
 * glyph index, the code point it shows, and the pen position in pixels
 * from the line start (kerning included). */
typedef struct {
    int glyph;
    unsigned int cp;
    double x;
} cc_glyph_pos;

/* The glyphs of one line of `utf8` (up to '\n'); at most `max` are stored.
 * Returns the number of glyphs in the line. */
int cc_text_glyphs(cc_fontset *fs, cc_font_face face, double size, const char *utf8, cc_glyph_pos *out,
                   int max);

/* Font units per em, and a glyph's advance width in font units. */
int cc_font_units_per_em(cc_fontset *fs, cc_font_face face);
int cc_font_glyph_advance(cc_fontset *fs, cc_font_face face, int glyph);

/* Decodes one UTF-8 code point and advances *s. Invalid bytes give U+FFFD. */
unsigned int cc_utf8_next(const char **s);

#endif /* CC_RASTER_TEXT_H */
