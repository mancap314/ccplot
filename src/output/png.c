/* SPDX-License-Identifier: MIT */
#include "ccplot.h"
#include "output/png.h"

#include <stdio.h>
#include <string.h>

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

static unsigned long crc32_png(const unsigned char *d, size_t n)
{
    unsigned long c = 0xFFFFFFFFul;
    for (size_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320ul & (0ul - (c & 1ul)));
    }
    return c ^ 0xFFFFFFFFul;
}

static void be32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

int cc_image_save_png_dpi(const CcImage *img, const char *path, double dpi)
{
    if (!img || !img->pixels || !path) return -1;
    int len = 0;
    unsigned char *png = stbi_write_png_to_mem(img->pixels, img->stride, img->width, img->height, 4, &len);
    if (!png) return -1;
    FILE *f = fopen(path, "wb");
    int ok = f != NULL;
    if (ok && dpi > 0 && len > 33) {
        /* the signature and IHDR (8 + 25 bytes), then pHYs: pixels per metre */
        unsigned char chunk[21];
        unsigned long ppm = (unsigned long)(dpi / 0.0254 + 0.5);
        be32(chunk, 9);
        memcpy(chunk + 4, "pHYs", 4);
        be32(chunk + 8, ppm);
        be32(chunk + 12, ppm);
        chunk[16] = 1; /* metre */
        be32(chunk + 17, crc32_png(chunk + 4, 13));
        ok = fwrite(png, 1, 33, f) == 33 && fwrite(chunk, 1, 21, f) == 21 &&
             fwrite(png + 33, 1, (size_t)len - 33, f) == (size_t)len - 33;
    } else if (ok) {
        ok = fwrite(png, 1, (size_t)len, f) == (size_t)len;
    }
    if (f && fclose(f)) ok = 0;
    STBIW_FREE(png);
    return ok ? 0 : -1;
}
