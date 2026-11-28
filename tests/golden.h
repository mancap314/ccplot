/*
 * Golden-image testing for ccplot.
 * SPDX-License-Identifier: MIT
 *
 *   CHECK_GOLDEN("geom_point_basic", img->pixels, img->width, img->height, img->stride);
 *
 * - The actual image is always written to <build>/tests/output/<name>.png.
 * - It is compared with tests/golden/<name>.png (per-channel tolerance).
 * - On mismatch, <build>/tests/output/<name>.diff.png shows bad pixels in red.
 * - With environment variable CCPLOT_UPDATE_GOLDEN=1, every golden file is
 *   (re)written instead of compared; CCPLOT_UPDATE_GOLDEN=<name> rewrites only
 *   that one. Only do this after inspecting the output.
 *
 * Include test.h before this header.
 */
#ifndef CCPLOT_GOLDEN_H
#define CCPLOT_GOLDEN_H

#include <stddef.h>
#include <stdint.h>

#define GOLDEN_DEFAULT_TOL 2       /* max per-channel delta treated as equal */
#define GOLDEN_DEFAULT_MAX_PCT 0.0 /* % of pixels allowed to exceed tol      */

typedef enum {
    GOLDEN_MATCH = 0,
    GOLDEN_UPDATED,  /* update mode: golden written           */
    GOLDEN_MISSING,  /* no golden file                        */
    GOLDEN_MISMATCH, /* size or pixels differ beyond tolerance */
    GOLDEN_IO_ERROR
} golden_status;

/* Compares `rgba` with the golden image `name`. Fills `msg` with a readable
 * explanation. */
golden_status golden_check(const char *name, const uint8_t *rgba, int width,
                           int height, int stride, int tol, double max_pct,
                           char *msg, size_t msg_size);

/* True if any golden update is requested (CCPLOT_UPDATE_GOLDEN set, not 0). */
int golden_update_mode(void);

#define CHECK_GOLDEN_TOL(name, px, w, h, stride, tol, max_pct)                 \
    do {                                                                       \
        char cct_msg_[1024];                                                   \
        cct_checks++;                                                          \
        golden_status cct_st_ = golden_check((name), (px), (w), (h), (stride), \
                                             (tol), (max_pct), cct_msg_,       \
                                             sizeof cct_msg_);                 \
        if (cct_st_ == GOLDEN_UPDATED)                                         \
            printf("       %s\n", cct_msg_);                                  \
        else if (cct_st_ != GOLDEN_MATCH)                                      \
            CCT_FAIL_("golden '%s': %s", (name), cct_msg_);                    \
    } while (0)

#define CHECK_GOLDEN(name, px, w, h, stride)                                   \
    CHECK_GOLDEN_TOL(name, px, w, h, stride, GOLDEN_DEFAULT_TOL,               \
                     GOLDEN_DEFAULT_MAX_PCT)

#endif /* CCPLOT_GOLDEN_H */
