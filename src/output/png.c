/*
 * PNG writer (PNG specification, 2nd edition): 8-bit RGBA, each row with
 * the filter whose output has the smallest sum of absolute values (signed
 * bytes), compressed with output/deflate.c.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "output/png.h"
#include "output/deflate.h"
#include "runtime/thread.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline int paeth(int a, int b, int c)
{
    int p = a + b - c;
    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* Writes row `cur` (n bytes, 4 per pixel) with filter f into out[0..n). */
static void filter_row(int f, const uint8_t *cur, const uint8_t *prv, size_t n, uint8_t *out)
{
    switch (f) {
    case 0: memcpy(out, cur, n); break;
    case 1:
        for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(cur[i] - (i >= 4 ? cur[i - 4] : 0));
        break;
    case 2:
        for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(cur[i] - prv[i]);
        break;
    case 3:
        for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(cur[i] - (((i >= 4 ? cur[i - 4] : 0) + prv[i]) >> 1));
        break;
    default:
        for (size_t i = 0; i < n; i++)
            out[i] = (uint8_t)(cur[i] - paeth(i >= 4 ? cur[i - 4] : 0, prv[i], i >= 4 ? prv[i - 4] : 0));
        break;
    }
}

static inline unsigned absdiff8(int v)
{
    int x = (int8_t)(uint8_t)v;
    return (unsigned)(x < 0 ? -x : x);
}

/* Sums of the bytes each filter would write, taken as signed values: the
 * five in one pass. */
static void filter_costs(const uint8_t *cur, const uint8_t *prv, size_t n, unsigned long cost[5])
{
    unsigned long s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    for (size_t i = 0; i < 4 && i < n; i++) { /* a = c = 0 */
        int x = cur[i], b = prv[i];
        s0 += absdiff8(x);
        s1 += absdiff8(x);
        s2 += absdiff8(x - b);
        s3 += absdiff8(x - (b >> 1));
        s4 += absdiff8(x - b); /* Paeth predicts b */
    }
    for (size_t i = 4; i < n; i++) {
        int x = cur[i], a = cur[i - 4], b = prv[i], c = prv[i - 4];
        int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);
        int pr = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
        s0 += absdiff8(x);
        s1 += absdiff8(x - a);
        s2 += absdiff8(x - b);
        s3 += absdiff8(x - ((a + b) >> 1));
        s4 += absdiff8(x - pr);
    }
    cost[0] = s0, cost[1] = s1, cost[2] = s2, cost[3] = s3, cost[4] = s4;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

/* Appends a chunk: length, type, data, CRC of type and data. */
static uint8_t *chunk(uint8_t *p, const char *type, const uint8_t *data, size_t n)
{
    be32(p, (uint32_t)n);
    memcpy(p + 4, type, 4);
    if (n) memcpy(p + 8, data, n);
    be32(p + 8 + n, cy_crc32(0, p + 4, n + 4));
    return p + 12 + n;
}

typedef struct {
    const uint8_t *rgba;
    int h, stride, level, rows; /* rows per job */
    size_t rb;
    const uint8_t *zero;
    uint8_t *filt;
} filter_job;

/* Rows of one job: each row's filter depends on it and the row above. */
static void filter_rows(void *c, int job)
{
    const filter_job *j = c;
    int y0 = job * j->rows, y1 = y0 + j->rows < j->h ? y0 + j->rows : j->h;
    const size_t rb = j->rb;
    for (int y = y0; y < y1; y++) {
        const uint8_t *cur = j->rgba + (size_t)y * j->stride, *prv = y ? cur - j->stride : j->zero;
        uint8_t *out = j->filt + (size_t)y * (rb + 1);
        int best = 0;
        if (j->level == 0) {
            best = 0;
        } else if (y > 0 && memcmp(cur, prv, rb) == 0) {
            best = -1; /* the row above again: Up filters it to zeros */
        } else {
            unsigned long cost[5];
            filter_costs(cur, prv, rb, cost);
            for (int f = 1; f < 5; f++)
                if (cost[f] < cost[best]) best = f;
        }
        if (best < 0) {
            out[0] = 2;
            memset(out + 1, 0, rb);
        } else {
            out[0] = (uint8_t)best;
            filter_row(best, cur, prv, rb, out + 1);
        }
    }
}

uint8_t *cy_png_encode(const uint8_t *rgba, int w, int h, int stride, double dpi, int level, size_t *len)
{
    return cy_png_encode_pool(rgba, w, h, stride, dpi, level, NULL, len);
}

uint8_t *cy_png_encode_pool(const uint8_t *rgba, int w, int h, int stride, double dpi, int level,
                            struct cy_pool *pool, size_t *len)
{
    if (!rgba || w <= 0 || h <= 0 || stride < w * 4 || !len) return NULL;
    const size_t rb = (size_t)w * 4;
    uint8_t *filt = malloc((rb + 1) * (size_t)h);
    uint8_t *zero = calloc(rb, 1);
    if (!filt || !zero) {
        free(filt);
        free(zero);
        return NULL;
    }
    int jobs = (size_t)w * h >= 100000 ? cy_pool_threads(pool) * 4 : 1;
    filter_job fj = { rgba, h, stride, level, (h + jobs - 1) / jobs, rb, zero, filt };
    cy_pool_run(jobs > 1 ? pool : NULL, (h + fj.rows - 1) / fj.rows, filter_rows, &fj);
    free(zero);
    size_t zlen = 0;
    uint8_t *z = cy_zlib_pool(filt, (rb + 1) * (size_t)h, level, pool, &zlen);
    free(filt);
    if (!z) return NULL;

    size_t total = 8 + (12 + 13) + (dpi > 0 ? 12 + 9 : 0) + 12 + zlen + 12;
    uint8_t *png = malloc(total);
    if (!png) {
        free(z);
        return NULL;
    }
    static const uint8_t SIG[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    memcpy(png, SIG, 8);
    uint8_t ihdr[13];
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* adaptive filtering */
    ihdr[12] = 0; /* no interlace */
    uint8_t *p = chunk(png + 8, "IHDR", ihdr, 13);
    if (dpi > 0) {
        uint8_t phys[9];
        uint32_t ppm = (uint32_t)(dpi / 0.0254 + 0.5); /* pixels per metre */
        be32(phys, ppm);
        be32(phys + 4, ppm);
        phys[8] = 1;
        p = chunk(p, "pHYs", phys, 9);
    }
    p = chunk(p, "IDAT", z, zlen);
    p = chunk(p, "IEND", NULL, 0);
    free(z);
    *len = (size_t)(p - png);
    return png;
}

unsigned char *cy_zlib_compress(const unsigned char *data, int n, int *len)
{
    if (!data || n < 0) return NULL;
    size_t l = 0;
    uint8_t *z = cy_zlib(data, (size_t)n, CY_DEFLATE_DEFAULT, &l);
    if (z) *len = (int)l;
    return z;
}

int cy_image_save_png_threads(const CyImage *img, const char *path, double dpi, int level, int threads)
{
    if (!img || !img->pixels || !path) return -1;
    size_t len = 0;
    cy_pool *pool = cy_pool_new(threads); /* threads start only for large images */
    uint8_t *png = cy_png_encode_pool(img->pixels, img->width, img->height, img->stride, dpi, level, pool, &len);
    cy_pool_free(pool);
    if (!png) return -1;
    FILE *f = fopen(path, "wb");
    int ok = f != NULL && fwrite(png, 1, len, f) == len;
    if (f && fclose(f)) ok = 0;
    free(png);
    return ok ? 0 : -1;
}

/* (the bytes do not depend on the threads: one per processor) */
int cy_image_save_png_level(const CyImage *img, const char *path, double dpi, int level)
{
    return cy_image_save_png_threads(img, path, dpi, level, 0);
}

int cy_image_save_png(const CyImage *img, const char *path) { return cy_image_save_png_level(img, path, 0, -1); }

int cy_image_save_png_dpi(const CyImage *img, const char *path, double dpi)
{
    return cy_image_save_png_level(img, path, dpi, -1);
}
