/*
 * Plotting symbols: R's pch 0..25.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RASTER_SHAPES_H
#define CC_RASTER_SHAPES_H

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
int cc_canvas_point(CcCanvas *cv, int pch, double x, double y, double size, double lwd,
                    cc_rgba col, cc_rgba fill);

#endif /* CC_RASTER_SHAPES_H */
