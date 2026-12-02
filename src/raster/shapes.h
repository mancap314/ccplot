/*
 * Plotting symbols: R's pch 0..25.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_SHAPES_H
#define CY_RASTER_SHAPES_H

#include "raster/canvas.h"

/*
 * Draws plotting symbol `pch` (0..25) centred at (x, y) in user space.
 *
 *  size  symbol size in user units, as passed to R's GESymbol(). For
 *        ggplot2 it is the point's fontsize, (size * .pt + stroke * .stroke / 2)
 *        points, converted to pixels. The basic radius is 0.375 * size.
 *  lwd   line width for outlines and borders, in user units.
 *  col   line/border colour; also the fill of pch 15..20.
 *  fill  fill colour of pch 21..25.
 *
 * As in R, pch 0..14 are outlines, 15..18 are filled without a border, 19
 * and 20 are filled with a border, and 21..25 have a border and a separate
 * fill. Returns -1 for an unsupported pch (nothing is drawn).
 */
int cy_canvas_point(CyCanvas *cv, int pch, double x, double y, double size, double lwd,
                    cy_rgba col, cy_rgba fill);

/*
 * Raster canvases draw symbols from sprites: the coverage of the symbol's
 * fill, border and lines, rasterised once per (pch, size, lwd) at each
 * sub-pixel offset that is a multiple of 1 / CY_SPRITE_STEPS pixel, built
 * on first use. A symbol is composited from the four offsets around its
 * centre, blended bilinearly: on those offsets it equals the symbol drawn
 * from its paths, between them it differs by less than two levels in 255.
 * Symbols that the clip would cut, larger ones, or ones drawn under a
 * transform other than a translation are drawn from their paths, as are all
 * symbols when CyCanvas.exact_points is set. Recording canvases store the
 * symbol as one operation.
 */
#define CY_SPRITE_STEPS 64

void cy_sprites_free(struct cy_sprites *s);
void cy_sprites_set_simd(struct cy_sprites *s, int level);

#endif /* CY_RASTER_SHAPES_H */
