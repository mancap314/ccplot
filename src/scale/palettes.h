/*
 * Default palettes of ggplot2's non-position scales.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_PALETTES_H
#define CC_SCALE_PALETTES_H

#include "raster/color.h"

/* scales::hue_pal()(n): n hues from 15 degrees, c = 100, l = 65. */
cc_rgba cc_pal_hue(int i, int n);

/* Colour between `low` and `high` at t in [0,1], interpolated in CIE Lab,
 * as scales::seq_gradient_pal() does. */
cc_rgba cc_pal_gradient(cc_rgba low, cc_rgba high, double t);

/* ggplot2's default continuous colour scale: "#132B43" to "#56B1F7". */
cc_rgba cc_pal_gradient_default(double t);

/* scales::colour_ramp(): n colours at equal steps over [0, 1], linear in
 * CIE Lab (alpha linear too). NaN or t outside [0, 1]: na. */
cc_rgba cc_pal_ramp(const cc_rgba *cols, int n, double t, cc_rgba na);

/* ColorBrewer (brewer.c): a palette's name from a name or a 1-based index
 * within type "seq", "div" or "qual" (NULL if unknown), and the n colours
 * pal_brewer(type, palette, direction)(n) gives (NA beyond the palette's
 * maximum). Returns n, or 0 for an unknown name. */
const char *cc_brewer_name(const char *palette, const char *type);
int cc_brewer_colours(const char *name, int n, int direction, cc_rgba na, cc_rgba *out);

/* viridis family (viridis.c): option index 0..7 from "A".."H" or a name
 * ("magma", "inferno", "plasma", "viridis", "cividis", "rocket", "mako",
 * "turbo"; NULL: viridis), -1 if unknown; and viridisLite::viridis(n,
 * begin, end, direction, option) as 8-bit colours. Returns n. */
int cc_viridis_option(const char *name);
int cc_viridis_colours(int option, int n, double begin, double end, int direction, cc_rgba *out);

/* scales::area_pal(range): range[0] + sqrt(t) * (range[1] - range[0]). */
double cc_pal_area(double t, double lo, double hi);

/* scale_size_ordinal: sqrt of n areas evenly spaced between lo^2 and hi^2. */
double cc_pal_size_ordinal(int i, int n, double lo, double hi);

/* scales::shape_pal()(n): 16, 17, 15, 3, 7, 8 (NaN beyond 6). */
double cc_pal_shape(int i);

/* scales::linetype_pal()(n), as R line type strings ("solid", "22", ...).
 * NULL beyond 13. */
const char *cc_pal_linetype(int i);

/* scales::rescale(): (v - lo) / (hi - lo); 0.5 for a zero range. */
double cc_rescale(double v, double lo, double hi);

#endif /* CC_SCALE_PALETTES_H */
