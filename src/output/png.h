/*
 * PNG encoding.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_OUTPUT_PNG_H
#define CC_OUTPUT_PNG_H

#include <stddef.h>
#include <stdint.h>

/* PNG file bytes of a w x h RGBA8 image (rows of `stride` bytes, top
 * first), recording dpi when > 0, at zlib level 0..9 (< 0: the default);
 * free() the result. NULL when out of memory. */
uint8_t *cc_png_encode(const uint8_t *rgba, int w, int h, int stride, double dpi, int level, size_t *len);

/* The same, filtering rows and compressing parts on the threads of `pool`
 * (or NULL): the same bytes. */
struct cc_pool;
uint8_t *cc_png_encode_pool(const uint8_t *rgba, int w, int h, int stride, double dpi, int level,
                            struct cc_pool *pool, size_t *len);

/* cc_image_save_png_level() on `threads` threads (runtime/thread.h:
 * 0 is one per processor). */
struct CcImage;
int cc_image_save_png_threads(const struct CcImage *img, const char *path, double dpi, int level, int threads);

/* zlib (deflate) stream of n bytes at the default level; free() the
 * result. NULL when out of memory. */
unsigned char *cc_zlib_compress(const unsigned char *data, int n, int *len);

#endif /* CC_OUTPUT_PNG_H */
