/* SPDX-License-Identifier: MIT */
#include "raster/text.h"
#include "test.h"
#include "golden.h"

static const cc_rgba WHITE = { 1, 1, 1, 1 };
static const cc_rgba BLACK = { 0, 0, 0, 1 };

static void test_utf8_decoding(void)
{
    const char *s = "A\xC3\xA9\xE2\x88\x92\xF0\x9F\x98\x80"; /* A é − 😀 */
    CHECK_EQ_INT(cc_utf8_next(&s), 'A');
    CHECK_EQ_INT(cc_utf8_next(&s), 0xE9);
    CHECK_EQ_INT(cc_utf8_next(&s), 0x2212);
    CHECK_EQ_INT(cc_utf8_next(&s), 0x1F600);
    CHECK_EQ_INT(*s, 0);

    const char *bad = "\xC0\xAF" "\xE0\x80\xAF" "\xFF" "\xC3"; /* overlong, invalid, truncated */
    int n = 0, repl = 0;
    while (*bad) { repl += cc_utf8_next(&bad) == 0xFFFD; n++; }
    CHECK(repl == n && n >= 3);
}

static double ink(const CcCanvas *cv)
{
    double a = 0;
    for (int i = 0; i < cv->width * cv->height; i++) a += cv->px[i * 4 + 3];
    return a;
}

static void test_glyph_rendering_and_cache(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    CcCanvas *cv = cc_canvas_new(200, 60);
    REQUIRE(cv != NULL);

    cc_canvas_text(cv, fs, CC_FACE_PLAIN, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
    double a1 = ink(cv);
    CHECK(a1 > 300 && a1 < 3000);

    /* Second draw uses cached outlines and must be identical. */
    CcCanvas *cv2 = cc_canvas_new(200, 60);
    REQUIRE(cv2 != NULL);
    cc_canvas_text(cv2, fs, CC_FACE_PLAIN, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
    int same = 1;
    for (int i = 0; i < 200 * 60 * 4; i++) same &= cv->px[i] == cv2->px[i];
    CHECK(same);

    /* Bold covers more ink than plain. */
    CcCanvas *cv3 = cc_canvas_new(200, 60);
    REQUIRE(cv3 != NULL);
    cc_canvas_text(cv3, fs, CC_FACE_BOLD, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
    CHECK(ink(cv3) > a1 * 1.2);

    /* Many distinct glyphs: forces the cache to grow. */
    char all[96 * 2 + 1];
    int k = 0;
    for (int c = 32; c < 127; c++) all[k++] = (char)c;
    for (int c = 0xC0; c < 0x100; c += 1) { /* Latin-1 letters as UTF-8 */
        if (k + 2 >= (int)sizeof all) break;
        all[k++] = (char)(0xC0 | (c >> 6));
        all[k++] = (char)(0x80 | (c & 0x3F));
    }
    all[k] = 0;
    CHECK(cc_text_width(fs, CC_FACE_PLAIN, 10, all) > 100);

    cc_canvas_free(cv);
    cc_canvas_free(cv2);
    cc_canvas_free(cv3);
    cc_fontset_free(fs);
}

static void test_golden_text_basic(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    CcCanvas *cv = cc_canvas_new(360, 240);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, WHITE);

    double sizes[6] = { 8, 10, 12, 16, 24, 32 };
    double y = 12;
    for (int i = 0; i < 6; i++) {
        y += sizes[i] * 1.15;
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, sizes[i], 1.0,
                       "The quick brown fox jumps 0123", 8, y, 0, 0, 0, BLACK);
    }
    const char *faces[4] = { "Plain", "Bold", "Italic", "Bold Italic" };
    for (int i = 0; i < 4; i++)
        cc_canvas_text(cv, fs, (cc_font_face)(i + 1), 15, 1.0, faces[i], 8 + 88 * i, 175, 0, 0,
                       0, BLACK);
    cc_rgba blue = { 0.1f, 0.3f, 0.8f, 1 };
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, 15, 1.0,
                   "\xC3\xA9\xC3\xBC\xC3\xB1 \xC2\xB1\xC2\xB5\xC2\xB0 \xE2\x88\x92" "1.5 "
                   "\xCE\xB1\xCE\xB2 \xE2\x89\xA4 AV To", /* éüñ ±µ° −1.5 αβ ≤ AV To */
                   8, 205, 0, 0, 0, blue);
    cc_rgba grey = { 0.3f, 0.3f, 0.3f, 1 };
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, 9, 1.0, "grey30, 9 px: axis-label sized text", 8, 228,
                   0, 0, 0, grey);

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("text_basic", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_canvas_free(cv);
    cc_fontset_free(fs);
}

/* At size 2048 px one font unit is one pixel (Liberation Sans has 2048 units
 * per em). Liberation Sans is metric-compatible with Arial, so these are
 * Arial's published metrics. */
static void test_measurement(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    CHECK_NEAR(cc_text_width(fs, CC_FACE_PLAIN, 2048, "Hello"), 4667, 1e-6);
    CHECK_NEAR(cc_text_width(fs, CC_FACE_PLAIN, 12, "Hello"), 4667.0 * 12 / 2048, 1e-9);
    CHECK_NEAR(cc_text_width(fs, CC_FACE_PLAIN, 2048, "AV"), 1366 + 1366 - 152, 1e-6); /* kerned */
    CHECK_NEAR(cc_text_width(fs, CC_FACE_PLAIN, 2048, ""), 0, 0);
    CHECK_NEAR(cc_text_width(fs, CC_FACE_PLAIN, 2048, "ab\ncdef"), cc_text_width(fs, CC_FACE_PLAIN, 2048, "ab"), 0);

    cc_font_vmetrics vm = cc_font_metrics(fs, CC_FACE_PLAIN, 2048);
    CHECK_NEAR(vm.ascent, 1854, 1e-6);
    CHECK_NEAR(vm.descent, 434, 1e-6);
    CHECK_NEAR(vm.line_gap, 67, 1e-6);

    cc_text_metrics m = cc_text_measure(fs, CC_FACE_PLAIN, 2048, 1.0, "H");
    CHECK_NEAR(m.ascent, 1409, 1e-6); /* cap height (ink) */
    CHECK_NEAR(m.descent, 0, 1e-9);
    CHECK_EQ_INT(m.nlines, 1);
    m = cc_text_measure(fs, CC_FACE_PLAIN, 2048, 1.0, "Hg");
    CHECK_NEAR(m.descent, 425, 1e-6);

    /* two lines, 1.2 x size apart: block ascent = line step + first-line ascent */
    m = cc_text_measure(fs, CC_FACE_PLAIN, 100, 1.2, "Hx\nab");
    CHECK_EQ_INT(m.nlines, 2);
    CHECK_NEAR(m.ascent, 120 + 1409.0 * 100 / 2048, 1e-6);
    CHECK_NEAR(m.width, cc_text_width(fs, CC_FACE_PLAIN, 100, "Hx") > cc_text_width(fs, CC_FACE_PLAIN, 100, "ab")
                            ? cc_text_width(fs, CC_FACE_PLAIN, 100, "Hx")
                            : cc_text_width(fs, CC_FACE_PLAIN, 100, "ab"),
               1e-9);

    m = cc_text_measure(fs, CC_FACE_PLAIN, 12, 1.0, "");
    CHECK_EQ_INT(m.nlines, 1);
    CHECK_NEAR(m.width, 0, 0);
    /* bold is wider than plain */
    CHECK(cc_text_width(fs, CC_FACE_BOLD, 12, "Hello") > cc_text_width(fs, CC_FACE_PLAIN, 12, "Hello"));
    cc_fontset_free(fs);
}

TEST_MAIN(TEST_CASE(test_utf8_decoding),
          TEST_CASE(test_measurement),
          TEST_CASE(test_glyph_rendering_and_cache),
          TEST_CASE(test_golden_text_basic))
