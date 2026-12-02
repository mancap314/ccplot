/* SPDX-License-Identifier: MIT */
#include "raster/color.h"
#include "test.h"

#include <string.h>

static void hex_of(const char *spec, char buf[10])
{
    cy_rgba c;
    if (cy_color_parse(spec, &c) != 0) {
        strcpy(buf, "invalid");
        return;
    }
    cy_color_to_hex(c, buf);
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

    cy_rgba c;
    CHECK(cy_color_parse("#80808080", &c) == 0);
    CHECK_NEAR(c.a, 128.0 / 255.0, 1e-6);
    CHECK(cy_color_parse(NULL, &c) == -1);
}

static void test_table_complete_and_sorted(void)
{
    int ok = 1;
    for (int i = 0; i < CY_NUM_COLOR_NAMES; i++) {
        cy_rgba c;
        if (i > 0 && strcmp(cy_color_names[i - 1].name, cy_color_names[i].name) >= 0) ok = 0;
        if (cy_color_parse(cy_color_names[i].name, &c) != 0) ok = 0;
        if ((int)(c.r * 255 + 0.5f) != cy_color_names[i].r) ok = 0;
    }
    CHECK(ok);
    CHECK_EQ_INT(CY_NUM_COLOR_NAMES, 657); /* length(colors()) in R */
}

/* scales::hue_pal()(n): hues seq(15, 375, length.out = n + 1)[-(n+1)],
 * c = 100, l = 65. Expected values are ggplot2's well-known defaults. */
static void check_hue_pal(int n, const char *const *expected)
{
    for (int i = 0; i < n; i++) {
        double h = 15.0 + 360.0 * i / n;
        char b[10];
        cy_color_to_hex(cy_hcl(h, 100, 65, 1), b);
        CHECK_STR_EQ(b, expected[i]);
    }
}

static void test_hcl_matches_ggplot_hue_palette(void)
{
    const char *p2[] = { "#F8766D", "#00BFC4" };
    const char *p3[] = { "#F8766D", "#00BA38", "#619CFF" };
    const char *p4[] = { "#F8766D", "#7CAE00", "#00BFC4", "#C77CFF" };
    const char *p5[] = { "#F8766D", "#A3A500", "#00BF7D", "#00B0F6", "#E76BF3" };
    const char *p6[] = { "#F8766D", "#B79F00", "#00BA38", "#00BFC4", "#619CFF", "#F564E3" };
    check_hue_pal(2, p2);
    check_hue_pal(3, p3);
    check_hue_pal(4, p4);
    check_hue_pal(5, p5);
    check_hue_pal(6, p6);
}

static void test_hcl_edge_cases(void)
{
    char b[10];
    cy_color_to_hex(cy_hcl(0, 0, 0, 1), b);     CHECK_STR_EQ(b, "#000000");
    cy_color_to_hex(cy_hcl(0, 0, 100, 1), b);   CHECK_STR_EQ(b, "#FFFFFF");
    cy_color_to_hex(cy_hcl(0, 0, 50, 1), b);    CHECK_STR_EQ(b, "#777777"); /* hcl(0,0,50) */
    cy_color_to_hex(cy_hcl(15, 100, 65, 0.5), b); CHECK_STR_EQ(b, "#F8766D80");
    /* out-of-gamut chroma is clamped (fixup = TRUE), never NaN or wrapped */
    cy_rgba c = cy_hcl(120, 300, 50, 1);
    CHECK(c.r >= 0 && c.r <= 1 && c.g >= 0 && c.g <= 1 && c.b >= 0 && c.b <= 1);
}

TEST_MAIN(TEST_CASE(test_named_colors),
          TEST_CASE(test_hcl_matches_ggplot_hue_palette),
          TEST_CASE(test_hcl_edge_cases),
          TEST_CASE(test_hex_forms),
          TEST_CASE(test_table_complete_and_sorted))
