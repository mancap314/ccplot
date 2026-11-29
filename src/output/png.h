/*
 * PNG encoding (stb_image_write).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_OUTPUT_PNG_H
#define CC_OUTPUT_PNG_H

/* PNG file bytes of a w x h RGBA8 image (rows of w * 4 bytes, top first);
 * free() the result. NULL when out of memory. */
unsigned char *cc_png_encode(const unsigned char *rgba, int w, int h, int *len);

/* zlib (deflate) stream of n bytes; free() the result. NULL when out of
 * memory. */
unsigned char *cc_zlib_compress(const unsigned char *data, int n, int *len);

#endif /* CC_OUTPUT_PNG_H */
