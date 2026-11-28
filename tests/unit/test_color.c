/* SPDX-License-Identifier: MIT */
#include "raster/color.h"
#include "test.h"

#include <string.h>

static void hex_of(const char *spec, char buf[10])
{
    cc_rgba c;
    if (cc_color_parse(spec, &c) != 0) {
        strcpy(buf, "invalid");
        return;
    }
    cc_color_to_hex(c, buf);
}

static void test_named_colors(void)
{
    char b[10];
    hex_of("red", b);             CHECK_STR_EQ(b, "#FF0000");
    hex_of("steelblue", b);       CHECK_STR_EQ(b, "#4682B4");
    hex_of("cornflowerblue", b);  CHECK_STR_EQ(b, "#6495ED");
    hex_of("grey50", b);          CHECK_STR_EQ(b, "#7F7F7F");
    hex_of("gray50", b);          CHECK_STR_EQ(b, "#7F7F7F");
    hex_of("grey92", b);          CHECK_STR_EQ(b, "#EBEBEB"); /* theme_grey panel */
    hex_of("Dark Green", b);      CHECK_STR_EQ(b, "#006400"); /* spaces, case */
    hex_of("DARKOLIVEGREEN3", b); CHECK_STR_EQ(b, "#A2CD5A");
    hex_of("transparent", b);     CHECK_STR_EQ(b, "#FFFFFF00");
    hex_of("NA", b);              CHECK_STR_EQ(b, "#FFFFFF00");
    hex_of("notacolour", b);      CHECK_STR_EQ(b, "invalid");
    hex_of("", b);                CHECK_STR_EQ(b, "invalid");
}

static void test_hex_forms(void)
{
    char b[10];
    hex_of("#F00", b);       CHECK_STR_EQ(b, "#FF0000");
    hex_of("#f008", b);      CHECK_STR_EQ(b, "#FF000088");
    hex_of("#1a2B3c", b);    CHECK_STR_EQ(b, "#1A2B3C");
    hex_of("#11223344", b);  CHECK_STR_EQ(b, "#11223344");
    hex_of("#112233FF", b);  CHECK_STR_EQ(b, "#112233");
    hex_of("#12345", b);     CHECK_STR_EQ(b, "invalid");
    hex_of("#GG0000", b);    CHECK_STR_EQ(b, "invalid");
    hex_of("#", b);          CHECK_STR_EQ(b, "invalid");

    cc_rgba c;
    CHECK(cc_color_parse("#80808080", &c) == 0);
    CHECK_NEAR(c.a, 128.0 / 255.0, 1e-6);
    CHECK(cc_color_parse(NULL, &c) == -1);
}

static void test_table_complete_and_sorted(void)
{
    int ok = 1;
    for (int i = 0; i < CC_NUM_COLOR_NAMES; i++) {
        cc_rgba c;
        if (i > 0 && strcmp(cc_color_names[i - 1].name, cc_color_names[i].name) >= 0) ok = 0;
        if (cc_color_parse(cc_color_names[i].name, &c) != 0) ok = 0;
        if ((int)(c.r * 255 + 0.5f) != cc_color_names[i].r) ok = 0;
    }
    CHECK(ok);
    CHECK_EQ_INT(CC_NUM_COLOR_NAMES, 657); /* length(colors()) in R */
}

TEST_MAIN(TEST_CASE(test_named_colors),
          TEST_CASE(test_hex_forms),
          TEST_CASE(test_table_complete_and_sorted))
