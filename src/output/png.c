/* SPDX-License-Identifier: MIT */
#include "ccplot.h"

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
