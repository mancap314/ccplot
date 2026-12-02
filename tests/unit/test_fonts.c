/* SPDX-License-Identifier: MIT */
#include "raster/fonts.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The embedded bytes are identical to the TTF files in assets/fonts. */
static void check_face(cy_font_face face, const char *file)
{
    size_t n = 0;
    const unsigned char *data = cy_font_data(face, &n);
    REQUIRE(data != NULL && n > 100000);
    CHECK(data[0] == 0x00 && data[1] == 0x01 && data[2] == 0x00 && data[3] == 0x00);

    char path[1024];
    snprintf(path, sizeof path, "%s/assets/fonts/%s", CYPLOT_SOURCE_DIR, file);
    FILE *f = fopen(path, "rb");
    REQUIRE(f != NULL);
    unsigned char *buf = malloc(n + 1);
    size_t got = fread(buf, 1, n + 1, f);
    fclose(f);
    CHECK_EQ_INT(got, n);
    CHECK(memcmp(buf, data, n) == 0);
    free(buf);
}

static void test_embedded_fonts_match_files(void)
{
    check_face(CY_FACE_PLAIN, "LiberationSans-Regular.ttf");
    check_face(CY_FACE_BOLD, "LiberationSans-Bold.ttf");
    check_face(CY_FACE_ITALIC, "LiberationSans-Italic.ttf");
    check_face(CY_FACE_BOLD_ITALIC, "LiberationSans-BoldItalic.ttf");
}

static void test_unknown_face_falls_back_to_plain(void)
{
    size_t a, b;
    CHECK(cy_font_data((cy_font_face)99, &a) == cy_font_data(CY_FACE_PLAIN, &b));
    CHECK_EQ_INT(a, b);
}

TEST_MAIN(TEST_CASE(test_embedded_fonts_match_files),
          TEST_CASE(test_unknown_face_falls_back_to_plain))
