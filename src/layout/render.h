/*
 * Rendering: layout and drawing of a built plot.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_LAYOUT_RENDER_H
#define CC_LAYOUT_RENDER_H

#include "grammar/plot.h"

/* Builds and draws `p` at width x height pixels and `dpi` (point and
 * millimetre sizes scale with it). Returns a new image, or NULL with `err`
 * set. */
CcImage *cc_plot_render(const cc_plot_impl *p, int width, int height, double dpi, char *err,
                        size_t errsz);

#endif /* CC_LAYOUT_RENDER_H */
