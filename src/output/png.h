/*
 * PNG encoding.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_OUTPUT_PNG_H
#define CY_OUTPUT_PNG_H

#include <stddef.h>
#include <stdint.h>

/* PNG file bytes of a w x h RGBA8 image (rows of `stride` bytes, top
 * first), recording dpi when > 0, at zlib level 0..9 (< 0: the default);
 * free() the result. NULL when out of memory. */
uint8_t *cy_png_encode(const uint8_t *rgba, int w, int h, int stride, double dpi, int level, size_t *len);

/* The same, filtering rows and compressing parts on the threads of `pool`
 * (or NULL): the same bytes. */
struct cy_pool;
uint8_t *cy_png_encode_pool(const uint8_t *rgba, int w, int h, int stride, double dpi, int level,
                            struct cy_pool *pool, size_t *len);

/* cy_image_save_png_level() on `threads` threads (runtime/thread.h:
 * 0 is one per processor). */
struct CyImage;
int cy_image_save_png_threads(const struct CyImage *img, const char *path, double dpi, int level, int threads);

/* zlib (deflate) stream of n bytes at the default level; free() the
 * result. NULL when out of memory. */
unsigned char *cy_zlib_compress(const unsigned char *data, int n, int *len);

#endif /* CY_OUTPUT_PNG_H */
