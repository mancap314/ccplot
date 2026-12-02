/* SPDX-License-Identifier: MIT */
#include "test.h"
#include "golden.h"

#include <string.h>

enum { W = 64, H = 48 };

/* Deterministic, integer-only pattern: gradient with a checkerboard overlay
 * and a half-transparent bottom band, so the alpha channel is covered too. */
static void make_pattern(uint8_t *px)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint8_t *p = px + (y * W + x) * 4;
            int checker = ((x / 8) + (y / 8)) & 1;
            p[0] = (uint8_t)(x * 4);
            p[1] = (uint8_t)(y * 5);
            p[2] = (uint8_t)(checker ? 220 : 60);
            p[3] = (uint8_t)(y >= 40 ? 128 : 255);
        }
}

static void test_golden_pattern_matches(void)
{
    uint8_t px[W * H * 4];
    make_pattern(px);
    CHECK_GOLDEN("selftest_pattern", px, W, H, W * 4);
}

static void test_golden_detects_mismatch(void)
{
    if (golden_update_mode()) return; /* would overwrite the golden */
    uint8_t px[W * H * 4];
    char msg[1024];
    make_pattern(px);
    for (int x = 10; x < 20; x++) px[(5 * W + x) * 4] ^= 0xFF; /* corrupt 10 px */

    golden_status st = golden_check("selftest_pattern", px, W, H, W * 4,
                                    GOLDEN_DEFAULT_TOL, 0.0, msg, sizeof msg);
    CHECK_EQ_INT(st, GOLDEN_MISMATCH);
    CHECK(strstr(msg, "10/3072 pixels differ") != NULL);

    /* Allowed when the threshold permits ~0.33% differing pixels. */
    st = golden_check("selftest_pattern", px, W, H, W * 4, GOLDEN_DEFAULT_TOL, 0.5,
                      msg, sizeof msg);
    CHECK_EQ_INT(st, GOLDEN_MATCH);
}

static void test_golden_size_mismatch_and_missing(void)
{
    if (golden_update_mode()) return;
    uint8_t px[W * H * 4];
    char msg[1024];
    make_pattern(px);
    CHECK_EQ_INT(golden_check("selftest_pattern", px, W, H - 1, W * 4, 2, 0.0, msg, sizeof msg),
                 GOLDEN_MISMATCH);
    CHECK_EQ_INT(golden_check("selftest_no_such_golden", px, W, H, W * 4, 2, 0.0, msg, sizeof msg),
                 GOLDEN_MISSING);
    CHECK(strstr(msg, "CYPLOT_UPDATE_GOLDEN=1") != NULL);
}

TEST_MAIN(TEST_CASE(test_golden_pattern_matches),
          TEST_CASE(test_golden_detects_mismatch),
          TEST_CASE(test_golden_size_mismatch_and_missing))
