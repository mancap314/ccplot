/* SPDX-License-Identifier: MIT */
#include "ccplot.h"
#include "output/png.h"

/* Static stb copy: never clashes with a user's own stb_image_write. */
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

int cc_image_save_png(const CcImage *img, const char *path)
{
    if (!img || !img->pixels || !path) return -1;
    return stbi_write_png(path, img->width, img->height, 4, img->pixels,
                          img->stride) ? 0 : -1;
}

unsigned char *cc_png_encode(const unsigned char *rgba, int w, int h, int *len)
{
    if (!rgba || w <= 0 || h <= 0) return NULL;
    return stbi_write_png_to_mem(rgba, w * 4, w, h, 4, len);
}

unsigned char *cc_zlib_compress(const unsigned char *data, int n, int *len)
{
    if (!data || n < 0) return NULL;
    return stbi_zlib_compress((unsigned char *)data, n, len, 8);
}
