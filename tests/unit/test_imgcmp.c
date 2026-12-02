/* SPDX-License-Identifier: MIT */
#include "imgcmp.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

enum { W = 16, H = 8 };

/* Deterministic gradient test pattern. */
static void make_pattern(uint8_t *px)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint8_t *p = px + (y * W + x) * 4;
            p[0] = (uint8_t)(x * 16);
            p[1] = (uint8_t)(y * 32);
            p[2] = (uint8_t)((x + y) * 8);
            p[3] = 255;
        }
}

static void test_identical(void)
{
    uint8_t a[W * H * 4];
    make_pattern(a);
    imgcmp_image ia = { W, H, W * 4, a };
    imgcmp_result r;
    REQUIRE(imgcmp_compare(&ia, &ia, 0, &r, NULL) == 0);
    CHECK_EQ_INT(r.differing, 0);
    CHECK_EQ_INT(r.total, W * H);
    CHECK_EQ_INT(r.max_delta, 0);
}

static void test_single_pixel_and_tolerance(void)
{
    uint8_t a[W * H * 4], b[W * H * 4], diff[W * H * 4];
    make_pattern(a);
    memcpy(b, a, sizeof a);
    b[(3 * W + 5) * 4 + 1] = (uint8_t)(b[(3 * W + 5) * 4 + 1] + 30); /* green +30 at (5,3) */
    imgcmp_image ia = { W, H, W * 4, a }, ib = { W, H, W * 4, b };
    imgcmp_result r;

    REQUIRE(imgcmp_compare(&ia, &ib, 2, &r, diff) == 0);
    CHECK_EQ_INT(r.differing, 1);
    CHECK_EQ_INT(r.max_delta, 30);
    const uint8_t *d = diff + (3 * W + 5) * 4;
    CHECK(d[0] == 255 && d[1] == 0 && d[2] == 0); /* red at the bad pixel */
    CHECK(diff[0] == diff[1] && diff[1] == diff[2]); /* gray elsewhere      */

    REQUIRE(imgcmp_compare(&ia, &ib, 30, &r, NULL) == 0);
    CHECK_EQ_INT(r.differing, 0);
}

static void test_size_mismatch_and_stride(void)
{
    uint8_t a[W * H * 4];
    make_pattern(a);
    imgcmp_image ia = { W, H, W * 4, a };
    imgcmp_image small = { W - 1, H, W * 4, a }; /* stride larger than width*4 */
    imgcmp_result r;
    CHECK(imgcmp_compare(&ia, &small, 0, &r, NULL) == -1);
    CHECK(imgcmp_compare(&small, &small, 0, &r, NULL) == 0);
    CHECK_EQ_INT(r.total, (W - 1) * H);
}

/* Round-trips through PNG and leaves imgcmp_a.png / imgcmp_b.png for the
 * imgdiff CLI tests (ctest fixture). */
static void test_png_roundtrip(void)
{
    uint8_t a[W * H * 4], b[W * H * 4];
    make_pattern(a);
    memcpy(b, a, sizeof a);
    b[(3 * W + 5) * 4 + 1] = (uint8_t)(b[(3 * W + 5) * 4 + 1] + 30);
    imgcmp_image ia = { W, H, W * 4, a }, ib = { W, H, W * 4, b };

    const char *pa = CYPLOT_TEST_OUTPUT_DIR "/imgcmp_a.png";
    const char *pb = CYPLOT_TEST_OUTPUT_DIR "/imgcmp_b.png";
    REQUIRE(imgcmp_save_png(pa, &ia) == 0);
    REQUIRE(imgcmp_save_png(pb, &ib) == 0);

    imgcmp_image back;
    REQUIRE(imgcmp_load_png(pa, &back) == 0);
    CHECK_EQ_INT(back.width, W);
    CHECK_EQ_INT(back.height, H);
    CHECK(memcmp(back.pixels, a, sizeof a) == 0);
    imgcmp_free(&back);

    CHECK(imgcmp_load_png(CYPLOT_TEST_OUTPUT_DIR "/does_not_exist.png", &back) != 0);
}

TEST_MAIN(TEST_CASE(test_identical),
          TEST_CASE(test_single_pixel_and_tolerance),
          TEST_CASE(test_size_mismatch_and_stride),
          TEST_CASE(test_png_roundtrip))
