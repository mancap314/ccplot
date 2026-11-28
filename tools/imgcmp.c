/* SPDX-License-Identifier: MIT */
#include "imgcmp.h"

#include <stdlib.h>

#include "stb_image.h"
#include "stb_image_write.h"

static int absdiff(int x, int y) { return x > y ? x - y : y - x; }

int imgcmp_compare(const imgcmp_image *a, const imgcmp_image *b, int tol,
                   imgcmp_result *res, uint8_t *diff)
{
    if (a->width != b->width || a->height != b->height) return -1;

    imgcmp_result r = { 0, (long long)a->width * a->height, 0 };
    for (int y = 0; y < a->height; y++) {
        const uint8_t *pa = a->pixels + (size_t)y * a->stride;
        const uint8_t *pb = b->pixels + (size_t)y * b->stride;
        uint8_t *pd = diff ? diff + (size_t)y * a->width * 4 : NULL;
        for (int x = 0; x < a->width; x++, pa += 4, pb += 4) {
            int d = 0;
            for (int c = 0; c < 4; c++) {
                int dc = absdiff(pa[c], pb[c]);
                if (dc > d) d = dc;
            }
            if (d > r.max_delta) r.max_delta = d;
            int bad = d > tol;
            if (bad) r.differing++;
            if (pd) {
                if (bad) {
                    pd[0] = 255; pd[1] = 0; pd[2] = 0; pd[3] = 255;
                } else {
                    /* faded luma of a, so the image is recognisable behind the red */
                    int luma = (pa[0] * 77 + pa[1] * 150 + pa[2] * 29) >> 8;
                    uint8_t v = (uint8_t)(160 + luma * 95 / 255);
                    pd[0] = v; pd[1] = v; pd[2] = v; pd[3] = 255;
                }
                pd += 4;
            }
        }
    }
    if (res) *res = r;
    return 0;
}

int imgcmp_load_png(const char *path, imgcmp_image *out)
{
    int w, h, n;
    unsigned char *px = stbi_load(path, &w, &h, &n, 4);
    if (!px) return -1;
    out->width = w;
    out->height = h;
    out->stride = w * 4;
    out->pixels = px;
    return 0;
}

int imgcmp_save_png(const char *path, const imgcmp_image *img)
{
    return stbi_write_png(path, img->width, img->height, 4, img->pixels,
                          img->stride) ? 0 : -1;
}

void imgcmp_free(imgcmp_image *img)
{
    stbi_image_free(img->pixels);
    img->pixels = NULL;
}
