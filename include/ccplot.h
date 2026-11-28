/*
 * ccplot — a ggplot2-style grammar-of-graphics plotting library in pure C11.
 * SPDX-License-Identifier: MIT
 */
#ifndef CCPLOT_H
#define CCPLOT_H

#include <stdint.h>

#define CCPLOT_VERSION_MAJOR 0
#define CCPLOT_VERSION_MINOR 0
#define CCPLOT_VERSION_PATCH 1
#define CCPLOT_VERSION_STRING "0.0.1"

#ifdef __cplusplus
extern "C" {
#endif

/* Library version as "MAJOR.MINOR.PATCH". */
const char *ccplot_version(void);

/* ------------------------------------------------------------------------ */
/* Fluent-object runtime                                                     */
/* ------------------------------------------------------------------------ */

/*
 * Every chainable object (plot, data frame, ...) starts with this header.
 * Its fields are private. Methods are function pointers that take no `self`.
 * They act on the type's *current* object, which is tracked per thread.
 */
struct cc_type;
typedef struct CcObj {
    unsigned int magic_;       /* type tag, 0 once destroyed */
    int refs_;                 /* 0 = ephemeral (owned by the chain) */
    int failed_;               /* sticky error flag */
    int on_stack_;             /* currently in its type's self stack */
    struct CcObj *prev_self_;  /* next object down the self stack */
    const struct cc_type *type_;
} CcObj;

/* ------------------------------------------------------------------------ */
/* Images                                                                    */
/* ------------------------------------------------------------------------ */

/*
 * An RGBA8 raster: 4 bytes per pixel in R,G,B,A byte order, sRGB, straight
 * (non-premultiplied) alpha. Rows are `stride` bytes apart. With SDL3, use
 * SDL_PIXELFORMAT_RGBA32. With OpenGL, use GL_RGBA + GL_UNSIGNED_BYTE.
 */
typedef struct CcImage {
    int width;
    int height;
    int stride;       /* bytes per row (>= width * 4) */
    uint8_t *pixels;
} CcImage;

/* New image filled with transparent black. Returns NULL on failure. */
CcImage *cc_image_new(int width, int height);

/* Frees the image and its pixels. NULL is allowed. */
void cc_image_free(CcImage *img);

/* Writes the image as a PNG file. Returns 0 on success, -1 on failure. */
int cc_image_save_png(const CcImage *img, const char *path);

/* ------------------------------------------------------------------------ */
/* Short names (define CCPLOT_NO_SHORT_NAMES to disable)                     */
/* ------------------------------------------------------------------------ */
#ifndef CCPLOT_NO_SHORT_NAMES
typedef CcImage Image;
#define image_new      cc_image_new
#define image_free     cc_image_free
#define image_save_png cc_image_save_png
#endif

#ifdef __cplusplus
}
#endif

#endif /* CCPLOT_H */
