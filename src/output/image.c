/* SPDX-License-Identifier: MIT */
#include "cyplot.h"

#include <stdlib.h>

CyImage *cy_image_new(int width, int height)
{
    if (width <= 0 || height <= 0 || width > (1 << 15) || height > (1 << 15))
        return NULL;
    CyImage *img = malloc(sizeof *img);
    if (!img) return NULL;
    img->width = width;
    img->height = height;
    img->stride = width * 4;
    img->pixels = calloc((size_t)height, (size_t)img->stride);
    if (!img->pixels) {
        free(img);
        return NULL;
    }
    return img;
}

void cy_image_free(CyImage *img)
{
    if (!img) return;
    free(img->pixels);
    free(img);
}

CyImage *cy_image_convert(const CyImage *src, int format)
{
    if (!src || !src->pixels) return NULL;
    int order = format & 0xFF, premul = (format & CY_PREMULTIPLIED) != 0;
    if ((format & ~(0xFF | CY_PREMULTIPLIED)) != 0 || order > CY_FMT_ABGR) return NULL;
    /* destination byte index of R, G, B, A for each order */
    static const int pos[4][4] = { { 0, 1, 2, 3 }, { 2, 1, 0, 3 }, { 1, 2, 3, 0 }, { 3, 2, 1, 0 } };
    CyImage *dst = cy_image_new(src->width, src->height);
    if (!dst) return NULL;
    const int *ps = pos[order];
    for (int y = 0; y < src->height; y++) {
        const uint8_t *s = src->pixels + (size_t)y * src->stride;
        uint8_t *d = dst->pixels + (size_t)y * dst->stride;
        for (int x = 0; x < src->width; x++, s += 4, d += 4) {
            uint8_t r = s[0], g = s[1], b = s[2], a = s[3];
            if (premul) { /* rounded r * a / 255 */
                r = (uint8_t)((r * a + 127) / 255);
                g = (uint8_t)((g * a + 127) / 255);
                b = (uint8_t)((b * a + 127) / 255);
            }
            d[ps[0]] = r;
            d[ps[1]] = g;
            d[ps[2]] = b;
            d[ps[3]] = a;
        }
    }
    return dst;
}
