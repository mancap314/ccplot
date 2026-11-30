/*
 * Rendering: layout and drawing of a built plot.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_LAYOUT_RENDER_H
#define CC_LAYOUT_RENDER_H

#include "draw/dlist.h"
#include "grammar/plot.h"

/* Builds and draws `p` at width x height pixels and `dpi` (point and
 * millimetre sizes scale with it). Returns a new image, or NULL with `err`
 * set. */
CcImage *cc_plot_render(const cc_plot_impl *p, int width, int height, double dpi, char *err,
                        size_t errsz);

/* Builds `p` and records its drawing into `dl` (initialised with the
 * device size in pixels); text is laid out with `fs`, which replaying the
 * list needs too. Returns 0, or -1 with `err` set. */
/* As cc_plot_record(), with the stats on the threads of `pool` (NULL:
 * none). */
struct cc_pool;
int cc_plot_record_pool(const cc_plot_impl *p, double dpi, cc_fontset *fs, cc_dlist *dl, struct cc_pool *pool,
                        char *err, size_t errsz);

int cc_plot_record(const cc_plot_impl *p, double dpi, cc_fontset *fs, cc_dlist *dl, char *err,
                   size_t errsz);

#endif /* CC_LAYOUT_RENDER_H */
