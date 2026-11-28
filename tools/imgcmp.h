/*
 * Image comparison shared by the imgdiff tool and golden-image tests.
 * SPDX-License-Identifier: MIT
 */
#ifndef CCPLOT_IMGCMP_H
#define CCPLOT_IMGCMP_H

#include <stdint.h>

typedef struct {
    int width, height;
    int stride;       /* bytes per row */
    uint8_t *pixels;  /* RGBA8 */
} imgcmp_image;

typedef struct {
    long long differing; /* pixels where any channel differs by more than tol */
    long long total;     /* width * height */
    int max_delta;       /* largest per-channel difference seen (0..255) */
} imgcmp_result;

/*
 * Compares two RGBA8 images of equal size, per channel, with tolerance `tol`.
 * If `diff` is non-NULL it must hold width*height*4 bytes. It receives a
 * visualisation: matching pixels as a faded grayscale of `a`, differing pixels
 * in red. Returns 0 on success, -1 if the sizes differ.
 */
int imgcmp_compare(const imgcmp_image *a, const imgcmp_image *b, int tol,
                   imgcmp_result *res, uint8_t *diff);

/* Loads a PNG as RGBA8. Returns 0 on success. Free with imgcmp_free(). */
int imgcmp_load_png(const char *path, imgcmp_image *out);

/* Writes RGBA8 pixels as a PNG. Returns 0 on success. */
int imgcmp_save_png(const char *path, const imgcmp_image *img);

void imgcmp_free(imgcmp_image *img);

#endif /* CCPLOT_IMGCMP_H */
