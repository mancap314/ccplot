/*
 * The PNG writer and the deflate compressor: every level round-trips
 * through an independent decoder (stb_image), on images and byte streams
 * that exercise stored, fixed and dynamic blocks, long matches and long
 * Huffman codes.
 * SPDX-License-Identifier: MIT
 */
#include "output/deflate.h"
#include "output/png.h"
#include "runtime/thread.h"
#include "test.h"

#include "stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rng(unsigned *s)
{
    *s = *s * 1103515245u + 12345u;
    return *s >> 8;
}

/* Test images: kind 0 noise, 1 flat, 2 gradient, 3 plot-like (flat with
 * lines and dots), 4 noise of a few values. */
static uint8_t *make_image(int kind, int w, int h, int stride, unsigned seed)
{
    uint8_t *px = calloc((size_t)stride * h, 1);
    if (!px) return NULL;
    unsigned s = seed;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = px + (size_t)y * stride + x * 4;
            switch (kind) {
            case 0:
                for (int c = 0; c < 4; c++) p[c] = (uint8_t)rng(&s);
                break;
            case 1: p[0] = 250, p[1] = 250, p[2] = 250, p[3] = 255; break;
            case 2:
                p[0] = (uint8_t)(x * 255 / (w > 1 ? w - 1 : 1)), p[1] = (uint8_t)(y * 3), p[2] = (uint8_t)(x ^ y);
                p[3] = 255;
                break;
            case 3: {
                int line = x % 37 == 0 || y % 23 == 0, dot = rng(&s) % 97 == 0;
                uint8_t v = line ? 200 : dot ? (uint8_t)rng(&s) : 235;
                p[0] = v, p[1] = v, p[2] = dot ? 30 : v, p[3] = 255;
                break;
            }
            default:
                for (int c = 0; c < 4; c++) p[c] = (uint8_t)(rng(&s) % 3 * 60);
                break;
            }
        }
    return px;
}

static void test_png_round_trip(void)
{
    const int sizes[][2] = { { 1, 1 }, { 3, 2 }, { 257, 3 }, { 64, 64 }, { 300, 200 } };
    int checked = 0;
    for (size_t si = 0; si < sizeof sizes / sizeof *sizes; si++)
        for (int kind = 0; kind < 5; kind++)
            for (int level = -1; level <= 9; level++) {
                int w = sizes[si][0], h = sizes[si][1], stride = w * 4 + 8;
                uint8_t *px = make_image(kind, w, h, stride, 1u + (unsigned)kind);
                REQUIRE(px != NULL);
                size_t len = 0;
                uint8_t *png = cc_png_encode(px, w, h, stride, level == 3 ? 300 : 0, level, &len);
                REQUIRE(png != NULL);
                int dw = 0, dh = 0, dc = 0;
                uint8_t *back = stbi_load_from_memory(png, (int)len, &dw, &dh, &dc, 4);
                CHECK(back != NULL);
                if (back) {
                    CHECK_EQ_INT(dw, w);
                    CHECK_EQ_INT(dh, h);
                    int same = dw == w && dh == h;
                    for (int y = 0; same && y < h; y++)
                        same = memcmp(back + (size_t)y * w * 4, px + (size_t)y * stride, (size_t)w * 4) == 0;
                    if (!same) printf("       %dx%d kind %d level %d differs\n", w, h, kind, level);
                    CHECK(same);
                    stbi_image_free(back);
                }
                free(png);
                free(px);
                checked++;
            }
    CHECK_EQ_INT(checked, 5 * 5 * 11);
}

/* Byte streams for the compressor alone, of every block kind. */
static void test_zlib_round_trip(void)
{
    enum { N = 300000 };
    uint8_t *buf = malloc(N);
    REQUIRE(buf != NULL);
    unsigned s = 9;
    for (int kind = 0; kind < 6; kind++) {
        size_t n = kind == 5 ? 0 : N;
        for (size_t i = 0; i < n; i++) {
            switch (kind) {
            case 0: buf[i] = (uint8_t)rng(&s); break;            /* incompressible: stored */
            case 1: buf[i] = 0; break;                            /* one long run */
            case 2: buf[i] = "abcabcabd"[i % 9]; break;           /* short period */
            case 3: buf[i] = (uint8_t)(rng(&s) % 7 == 0 ? rng(&s) : 'x'); break;
            /* skewed frequencies: Fibonacci-like counts need length limits */
            default: {
                unsigned r = rng(&s) % 100000, sym = 0;
                while (r > 1 && sym < 40) r = r * 5 / 8, sym++;
                buf[i] = (uint8_t)(sym + (rng(&s) % 50 == 0 ? (rng(&s) % 200) : 0));
                break;
            }
            }
        }
        for (int level = 0; level <= 9; level++) {
            size_t zl = 0;
            uint8_t *z = cc_zlib(buf, n, level, &zl);
            REQUIRE(z != NULL);
            CHECK(zl >= 6);
            CHECK_EQ_INT(((z[0] << 8) | z[1]) % 31, 0);
            int outlen = -1;
            char *back = stbi_zlib_decode_malloc((const char *)z, (int)zl, &outlen);
            CHECK(back != NULL || n == 0);
            CHECK_EQ_INT(outlen, (int)n);
            if (back) {
                CHECK(n == 0 || memcmp(back, buf, n) == 0);
                free(back);
            }
            if (kind == 1 && level > 0) CHECK(zl < 2000);
            if (kind == 0) CHECK(zl < n + n / 1000 + 64); /* stored: little overhead */
            free(z);
        }
    }
    free(buf);
}

static void test_checksums(void)
{
    const uint8_t *t = (const uint8_t *)"123456789";
    CHECK(cc_crc32(0, t, 9) == 0xCBF43926u);   /* the standard check value */
    CHECK(cc_adler32(1, t, 9) == 0x091E01DEu);
    CHECK(cc_crc32(cc_crc32(0, t, 4), t + 4, 5) == 0xCBF43926u);
}

/* The output depends only on the input and the level. */
static void test_png_deterministic(void)
{
    uint8_t *px = make_image(3, 200, 150, 800, 5);
    REQUIRE(px != NULL);
    size_t l1 = 0, l2 = 0, l9 = 0;
    uint8_t *a = cc_png_encode(px, 200, 150, 800, 0, -1, &l1);
    uint8_t *b = cc_png_encode(px, 200, 150, 800, 0, 6, &l2);
    uint8_t *c = cc_png_encode(px, 200, 150, 800, 0, 1, &l9);
    REQUIRE(a && b && c);
    CHECK(l1 == l2 && memcmp(a, b, l1) == 0);
    free(a);
    free(b);
    free(c);
    free(px);
}

/* Input over one part (CC_DEFLATE_PART): parts compressed on threads and
 * joined decode to the input, with the same bytes for every thread count. */
static void test_zlib_parts(void)
{
    const size_t sizes[] = { CC_DEFLATE_PART, CC_DEFLATE_PART + 1, 2 * CC_DEFLATE_PART + 7, 3 * CC_DEFLATE_PART + 12345 };
    const int levels[] = { 0, 1, 4, 6, 9 };
    unsigned s = 21;
    for (size_t a = 0; a < sizeof sizes / sizeof *sizes; a++) {
        size_t n = sizes[a];
        uint8_t *buf = malloc(n);
        REQUIRE(buf != NULL);
        for (size_t i = 0; i < n; i++) /* runs, repeats and noise, across part edges */
            buf[i] = (uint8_t)(i % 251 < 200 ? (i / 997) & 7 : rng(&s));
        for (size_t l = 0; l < sizeof levels / sizeof *levels; l++) {
            size_t zl1 = 0;
            uint8_t *z1 = cc_zlib_pool(buf, n, levels[l], NULL, &zl1);
            REQUIRE(z1 != NULL);
            int outlen = -1;
            char *back = stbi_zlib_decode_malloc((const char *)z1, (int)zl1, &outlen);
            CHECK(back != NULL);
            CHECK(outlen == (int)n && back && memcmp(back, buf, n) == 0);
            free(back);
            const int threads[] = { 2, 5 };
            for (int t = 0; t < 2; t++) {
                cc_pool *pool = cc_pool_new(threads[t]);
                size_t zl = 0;
                uint8_t *z = cc_zlib_pool(buf, n, levels[l], pool, &zl);
                CHECK(z && zl == zl1 && memcmp(z, z1, zl) == 0);
                free(z);
                cc_pool_free(pool);
            }
            free(z1);
        }
        free(buf);
    }
}

TEST_MAIN(TEST_CASE(test_checksums), TEST_CASE(test_zlib_parts), TEST_CASE(test_zlib_round_trip), TEST_CASE(test_png_round_trip),
          TEST_CASE(test_png_deterministic))
