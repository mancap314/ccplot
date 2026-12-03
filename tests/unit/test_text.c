/* SPDX-License-Identifier: MIT */
#include "raster/text.h"
#include "test.h"
#include "golden.h"

static const cy_rgba WHITE = { 1, 1, 1, 1 };
static const cy_rgba BLACK = { 0, 0, 0, 1 };

static void test_utf8_decoding(void)
{
    const char *s = "A\xC3\xA9\xE2\x88\x92\xF0\x9F\x98\x80"; /* A é − 😀 */
    CHECK_EQ_INT(cy_utf8_next(&s), 'A');
    CHECK_EQ_INT(cy_utf8_next(&s), 0xE9);
    CHECK_EQ_INT(cy_utf8_next(&s), 0x2212);
    CHECK_EQ_INT(cy_utf8_next(&s), 0x1F600);
    CHECK_EQ_INT(*s, 0);

    const char *bad = "\xC0\xAF" "\xE0\x80\xAF" "\xFF" "\xC3"; /* overlong, invalid, truncated */
    int n = 0, repl = 0;
    while (*bad) { repl += cy_utf8_next(&bad) == 0xFFFD; n++; }
    CHECK(repl == n && n >= 3);
}

static double ink(const CyCanvas *cv)
{
    double a = 0;
    for (int i = 0; i < cv->width * cv->height; i++) a += cv->px[i * 4 + 3];
    return a;
}

static void test_glyph_rendering_and_cache(void)
{
    cy_fontset *fs = cy_fontset_new();
    REQUIRE(fs != NULL);
    CyCanvas *cv = cy_canvas_new(200, 60);
    REQUIRE(cv != NULL);

    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
    double a1 = ink(cv);
    CHECK(a1 > 300 && a1 < 3000);

    /* Second draw uses cached outlines and must be identical. */
    CyCanvas *cv2 = cy_canvas_new(200, 60);
    REQUIRE(cv2 != NULL);
    cy_canvas_text(cv2, fs, CY_FACE_PLAIN, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
    int same = 1;
    for (int i = 0; i < 200 * 60 * 4; i++) same &= cv->px[i] == cv2->px[i];
    CHECK(same);

    /* Bold covers more ink than plain. */
    CyCanvas *cv3 = cy_canvas_new(200, 60);
    REQUIRE(cv3 != NULL);
    cy_canvas_text(cv3, fs, CY_FACE_BOLD, 40, 1.0, "Hg", 10, 45, 0, 0, 0, BLACK);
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
    CHECK(cy_text_width(fs, CY_FACE_PLAIN, 10, all) > 100);

    cy_canvas_free(cv);
    cy_canvas_free(cv2);
    cy_canvas_free(cv3);
    cy_fontset_free(fs);
}

static void test_golden_text_basic(void)
{
    cy_fontset *fs = cy_fontset_new();
    REQUIRE(fs != NULL);
    CyCanvas *cv = cy_canvas_new(360, 240);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, WHITE);

    double sizes[6] = { 8, 10, 12, 16, 24, 32 };
    double y = 12;
    for (int i = 0; i < 6; i++) {
        y += sizes[i] * 1.15;
        cy_canvas_text(cv, fs, CY_FACE_PLAIN, sizes[i], 1.0,
                       "The quick brown fox jumps 0123", 8, y, 0, 0, 0, BLACK);
    }
    const char *faces[4] = { "Plain", "Bold", "Italic", "Bold Italic" };
    for (int i = 0; i < 4; i++)
        cy_canvas_text(cv, fs, (cy_font_face)(i + 1), 15, 1.0, faces[i], 8 + 88 * i, 175, 0, 0,
                       0, BLACK);
    cy_rgba blue = { 0.1f, 0.3f, 0.8f, 1 };
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 15, 1.0,
                   "\xC3\xA9\xC3\xBC\xC3\xB1 \xC2\xB1\xC2\xB5\xC2\xB0 \xE2\x88\x92" "1.5 "
                   "\xCE\xB1\xCE\xB2 \xE2\x89\xA4 AV To", /* éüñ ±µ° −1.5 αβ ≤ AV To */
                   8, 205, 0, 0, 0, blue);
    cy_rgba grey = { 0.3f, 0.3f, 0.3f, 1 };
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 9, 1.0, "grey30, 9 px: axis-label sized text", 8, 228,
                   0, 0, 0, grey);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("text_basic", img->pixels, img->width, img->height, img->stride);
    cy_image_free(img);
    cy_canvas_free(cv);
    cy_fontset_free(fs);
}

/* At size 2048 px one font unit is one pixel (Liberation Sans has 2048 units
 * per em). Liberation Sans is metric-compatible with Arial, so these are
 * Arial's published metrics. */
static void test_measurement(void)
{
    cy_fontset *fs = cy_fontset_new();
    REQUIRE(fs != NULL);
    CHECK_NEAR(cy_text_width(fs, CY_FACE_PLAIN, 2048, "Hello"), 4667, 1e-6);
    CHECK_NEAR(cy_text_width(fs, CY_FACE_PLAIN, 12, "Hello"), 4667.0 * 12 / 2048, 1e-9);
    CHECK_NEAR(cy_text_width(fs, CY_FACE_PLAIN, 2048, "AV"), 1366 + 1366 - 152, 1e-6); /* kerned */
    CHECK_NEAR(cy_text_width(fs, CY_FACE_PLAIN, 2048, ""), 0, 0);
    CHECK_NEAR(cy_text_width(fs, CY_FACE_PLAIN, 2048, "ab\ncdef"), cy_text_width(fs, CY_FACE_PLAIN, 2048, "ab"), 0);

    cy_font_vmetrics vm = cy_font_metrics(fs, CY_FACE_PLAIN, 2048);
    CHECK_NEAR(vm.ascent, 1854, 1e-6);
    CHECK_NEAR(vm.descent, 434, 1e-6);
    CHECK_NEAR(vm.line_gap, 67, 1e-6);

    cy_text_metrics m = cy_text_measure(fs, CY_FACE_PLAIN, 2048, 1.0, "H");
    CHECK_NEAR(m.ascent, 1409, 1e-6); /* cap height (ink) */
    CHECK_NEAR(m.descent, 0, 1e-9);
    CHECK_EQ_INT(m.nlines, 1);
    m = cy_text_measure(fs, CY_FACE_PLAIN, 2048, 1.0, "Hg");
    CHECK_NEAR(m.descent, 425, 1e-6);

    /* two lines at lineheight 1.2: R puts them 1.2 x 1.2 x size apart (the
     * device line height is 1.2 x the size); block ascent = line step +
     * first-line ascent */
    m = cy_text_measure(fs, CY_FACE_PLAIN, 100, 1.2, "Hx\nab");
    CHECK_EQ_INT(m.nlines, 2);
    CHECK_NEAR(m.ascent, 144 + 1409.0 * 100 / 2048, 1e-6);
    CHECK_NEAR(m.width, cy_text_width(fs, CY_FACE_PLAIN, 100, "Hx") > cy_text_width(fs, CY_FACE_PLAIN, 100, "ab")
                            ? cy_text_width(fs, CY_FACE_PLAIN, 100, "Hx")
                            : cy_text_width(fs, CY_FACE_PLAIN, 100, "ab"),
               1e-9);

    m = cy_text_measure(fs, CY_FACE_PLAIN, 12, 1.0, "");
    CHECK_EQ_INT(m.nlines, 1);
    CHECK_NEAR(m.width, 0, 0);
    /* bold is wider than plain */
    CHECK(cy_text_width(fs, CY_FACE_BOLD, 12, "Hello") > cy_text_width(fs, CY_FACE_PLAIN, 12, "Hello"));
    cy_fontset_free(fs);
}

/* Alpha-weighted ink centroid (sub-pixel accurate). */
static void centroid(const CyCanvas *cv, double *cx, double *cy)
{
    double sa = 0, sx = 0, sy = 0;
    for (int y = 0; y < cv->height; y++)
        for (int x = 0; x < cv->width; x++) {
            double a = cv->px[((size_t)y * cv->width + x) * 4 + 3];
            sa += a;
            sx += a * (x + 0.5);
            sy += a * (y + 0.5);
        }
    *cx = sx / sa;
    *cy = sy / sa;
}

static void draw_centroid(cy_fontset *fs, const char *txt, double x, double y, double hj,
                          double vj, double angle, double *cx, double *cy)
{
    CyCanvas *cv = cy_canvas_new(300, 300);
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 100, 1.0, txt, x, y, hj, vj, angle, BLACK);
    centroid(cv, cx, cy);
    cy_canvas_free(cv);
}

static void test_justification_and_rotation(void)
{
    cy_fontset *fs = cy_fontset_new();
    REQUIRE(fs != NULL);
    double cx, cy;

    /* Absolute: "I" is a plain rectangle, so its ink centroid is the middle
     * of its ink box. vjust = 0 puts the baseline on y; vjust = 1 puts the
     * ink top on y; vjust = 0.5 centres it. */
    cy_text_metrics mi = cy_text_measure(fs, CY_FACE_PLAIN, 100, 1.0, "I");
    draw_centroid(fs, "I", 150, 200, 0, 0, 0, &cx, &cy);
    CHECK_NEAR(cy, 200 - mi.ascent / 2, 0.02);
    draw_centroid(fs, "I", 150, 100, 0, 1, 0, &cx, &cy);
    CHECK_NEAR(cy, 100 + mi.ascent / 2, 0.02);
    draw_centroid(fs, "I", 150, 150, 0, 0.5, 0, &cx, &cy);
    CHECK_NEAR(cy, 150, 0.02);

    /* Relative: measure "Hg" once at hjust = vjust = 0, angle 0, then
     * predict every other justification and rotation from that offset. */
    cy_text_metrics m = cy_text_measure(fs, CY_FACE_PLAIN, 100, 1.0, "Hg");
    double c0x, c0y;
    draw_centroid(fs, "Hg", 150, 150, 0, 0, 0, &c0x, &c0y);
    double ox = c0x - 150, oy = c0y - 150; /* offset in text space */
    CHECK(ox > 0 && oy < 0);

    double hjs[3] = { 0.5, 1, 0.25 }, vjs[3] = { 0.5, 1, 0.75 };
    for (int i = 0; i < 3; i++) {
        draw_centroid(fs, "Hg", 150, 150, hjs[i], vjs[i], 0, &cx, &cy);
        CHECK_NEAR(cx, 150 + ox - hjs[i] * m.width, 0.02);
        CHECK_NEAR(cy, 150 + oy + vjs[i] * m.ascent, 0.02);
    }
    /* Rotation turns the (justified) offset counter-clockwise on screen. */
    double angles[4] = { 90, 45, -30, 180 };
    for (int i = 0; i < 4; i++) {
        double r = angles[i] * CY_PI / 180, c = cos(r), sn = sin(r);
        double jx = ox - 0.5 * m.width, jy = oy + 0.5 * m.ascent; /* hjust = vjust = 0.5 */
        draw_centroid(fs, "Hg", 150, 150, 0.5, 0.5, angles[i], &cx, &cy);
        CHECK_NEAR(cx, 150 + c * jx + sn * jy, 0.03);
        CHECK_NEAR(cy, 150 - sn * jx + c * jy, 0.03);
    }
    cy_fontset_free(fs);
}

static void crosshair(CyCanvas *cv, double x, double y)
{
    cy_rgba red = { 0.9f, 0.1f, 0.1f, 1 };
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, x - 4, y - 0.5, 8, 1);
    cy_path_rect(&p, x - 0.5, y - 4, 1, 8);
    cy_canvas_fill_path(cv, &p, CY_FILL_NONZERO, red);
    cy_path_free(&p);
}

static void test_golden_text_justify(void)
{
    cy_fontset *fs = cy_fontset_new();
    REQUIRE(fs != NULL);
    CyCanvas *cv = cy_canvas_new(360, 260);
    REQUIRE(cv != NULL);
    cy_canvas_clear(cv, WHITE);

    /* 3x3 grid of (hjust, vjust) combinations */
    double js[3] = { 0, 0.5, 1 };
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            double x = 40 + 70 * j, y = 30 + 45 * i;
            cy_canvas_text(cv, fs, CY_FACE_PLAIN, 16, 1.0, "Ag", x, y, js[j], js[2 - i], 0, BLACK);
            crosshair(cv, x, y);
        }

    /* rotated labels sharing one anchor */
    double angles[5] = { 0, 45, 90, 180, -45 };
    for (int k = 0; k < 5; k++)
        cy_canvas_text(cv, fs, CY_FACE_PLAIN, 13, 1.0, "rotated", 290, 75, 0, 0.5, angles[k], BLACK);
    crosshair(cv, 290, 75);

    /* y-axis-title style: 90 degrees, centred */
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 14, 1.0, "mpg (miles/gallon)", 20, 200, 0.5, 1, 90, BLACK);
    crosshair(cv, 20, 200);

    /* multi-line, each line justified (left, centre, right) */
    const char *ml = "first line\nsecond, longer line\nthird";
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 10, 1.2, ml, 45, 240, 0, 0, 0, BLACK);
    crosshair(cv, 45, 240);
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 10, 1.2, ml, 205, 240, 0.5, 0, 0, BLACK);
    crosshair(cv, 205, 240);
    cy_canvas_text(cv, fs, CY_FACE_PLAIN, 10, 1.2, ml, 352, 240, 1, 0, 0, BLACK);
    crosshair(cv, 352, 240);

    CyImage *img = cy_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("text_justify", img->pixels, img->width, img->height, img->stride);
    cy_image_free(img);
    cy_canvas_free(cv);
    cy_fontset_free(fs);
}

TEST_MAIN(TEST_CASE(test_utf8_decoding),
          TEST_CASE(test_justification_and_rotation),
          TEST_CASE(test_golden_text_justify),
          TEST_CASE(test_measurement),
          TEST_CASE(test_glyph_rendering_and_cache),
          TEST_CASE(test_golden_text_basic))
