/* SPDX-License-Identifier: MIT */
#include "ccplot.h"

#include <stdlib.h>

CcImage *cc_image_new(int width, int height)
{
    if (width <= 0 || height <= 0 || width > (1 << 15) || height > (1 << 15))
        return NULL;
    CcImage *img = malloc(sizeof *img);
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

void cc_image_free(CcImage *img)
{
    if (!img) return;
    free(img->pixels);
    free(img);
}
