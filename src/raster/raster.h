/*
 * Anti-aliased scanline rasterizer (coverage accumulation).
 * SPDX-License-Identifier: MIT
 *
 * Every edge adds its signed area contribution to an accumulation buffer.
 * A running sum along each row then gives the exact area coverage of each
 * pixel, weighted by winding number. The non-zero rule clamps |sum| to 1.
 * The even-odd rule folds it with a triangle wave. Overlapping same-direction
 * pieces therefore union cleanly under non-zero, which the stroker relies on.
 */
#ifndef CC_RASTER_RASTER_H
#define CC_RASTER_RASTER_H

#include <stddef.h>

#include "raster/path.h"

typedef enum { CC_FILL_NONZERO = 0, CC_FILL_EVENODD = 1 } cc_fill_rule;

/* Coverage mask over the integer pixel box [x0, x0+w) x [y0, y0+h). */
typedef struct {
    int x0, y0, w, h;
    int stride;    /* floats per row (w + 2) */
    float *cov;    /* coverage in [0,1], row-major with `stride` */
    size_t cap;    /* allocated floats; the buffer is reused between calls */
    int simd;      /* the raster/simd.h level used for it (0: the reference) */
    /* device rows [win_y0, win_y1) to compute, when win_y1 > win_y0 (a
     * band of a canvas); other rows are left out. The rows computed are
     * the same as without the window. */
    int win_y0, win_y1;
} cc_mask;

void cc_mask_init(cc_mask *m);
void cc_mask_free(cc_mask *m);

/*
 * Rasterizes the closed contours of `s` (device space; open contours are
 * closed implicitly) restricted to `clip`, whose edges may be fractional.
 * Returns 1 if the mask may contain non-zero coverage, 0 if it is empty,
 * and -1 on allocation failure.
 */
int cc_raster_coverage(const cc_polyset *s, cc_rect clip, cc_fill_rule rule, cc_mask *m);

#endif /* CC_RASTER_RASTER_H */
