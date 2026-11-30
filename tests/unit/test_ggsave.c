/* SPDX-License-Identifier: MIT */
#include "ccplot.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *s = malloc((size_t)len + 1);
    if (s && fread(s, 1, (size_t)len, f) != (size_t)len) {
        free(s);
        s = NULL;
    }
    if (s) s[len] = 0;
    fclose(f);
    *n = (size_t)len;
    return s;
}

static unsigned long be32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static const char *out(const char *name)
{
    static char path[512]; /* test-local scratch, single-threaded */
    snprintf(path, sizeof path, "%s/%s", CCPLOT_TEST_OUTPUT_DIR, name);
    return path;
}

/* PNG size from IHDR and pixels per metre from pHYs (0 if none). */
static void png_info(const char *path, int *w, int *h, unsigned long *ppm)
{
    size_t n;
    unsigned char *s = read_file(path, &n);
    *w = *h = 0;
    *ppm = 0;
    if (!s || n < 33) {
        free(s);
        return;
    }
    *w = (int)be32(s + 16);
    *h = (int)be32(s + 20);
    for (size_t i = 8; i + 12 <= n;) {
        unsigned long len = be32(s + i);
        if (!memcmp(s + i + 4, "pHYs", 4)) *ppm = be32(s + i + 8);
        i += 12 + len;
    }
    free(s);
}

static int file_has(const char *path, const char *needle)
{
    size_t n;
    unsigned char *s = read_file(path, &n);
    if (!s) return 0;
    int found = 0;
    size_t m = strlen(needle);
    for (size_t i = 0; i + m <= n && !found; i++) found = !memcmp(s + i, needle, m);
    free(s);
    return found;
}

#define PLOT ccplot(mtcars, aes("wt", "mpg"))->geom_point()->labs(.title = "Weight and fuel use")

static void test_units_png(void)
{
    int w, h;
    unsigned long ppm;
    CHECK(PLOT->ggsave(out("gg_in.png"), 4, 3, .dpi = 100) == 0);
    png_info(out("gg_in.png"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 400);
    CHECK_EQ_INT(h, 300);
    CHECK_EQ_INT((long long)ppm, 3937); /* 100 dpi */
    CHECK(PLOT->ggsave(out("gg_cm.png"), 10, 5, .units = "cm", .dpi = 254) == 0);
    png_info(out("gg_cm.png"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 1000);
    CHECK_EQ_INT(h, 500);
    CHECK_EQ_INT((long long)ppm, 10000);
    CHECK(PLOT->ggsave(out("gg_mm.png"), 50, 25, .units = "mm", .dpi = 254) == 0);
    png_info(out("gg_mm.png"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 500);
    CHECK_EQ_INT(h, 250);
    CHECK(PLOT->ggsave(out("gg_px.PNG"), 640, 480, .units = "px", .dpi = 72) == 0);
    png_info(out("gg_px.PNG"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 640);
    CHECK_EQ_INT(h, 480);
    /* .compression: level 0 stores the filtered rows */
    size_t n0 = 0, n9 = 0, n6 = 0;
    CHECK(PLOT->ggsave(out("gg_level0.png"), 200, 150, .units = "px", .dpi = 72, .compression = 0) == 0);
    CHECK(PLOT->ggsave(out("gg_level9.png"), 200, 150, .units = "px", .dpi = 72, .compression = 9) == 0);
    CHECK(PLOT->ggsave(out("gg_level6.png"), 200, 150, .units = "px", .dpi = 72) == 0);
    free(read_file(out("gg_level0.png"), &n0));
    free(read_file(out("gg_level9.png"), &n9));
    free(read_file(out("gg_level6.png"), &n6));
    CHECK(n0 > 200 * 150 * 4);
    CHECK(n9 > 0 && n9 * 5 < n0);
    CHECK(n6 > 0 && n6 * 5 < n0);
    png_info(out("gg_level0.png"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 200);
    CHECK_EQ_INT((long long)ppm, 2835); /* 72 dpi */
    /* the default: 7 x 7 in at 300 dpi */
    CHECK(PLOT->ggsave(out("gg_default.png")) == 0);
    png_info(out("gg_default.png"), &w, &h, &ppm);
    CHECK_EQ_INT(w, 2100);
    CHECK_EQ_INT(h, 2100);
}

static void test_units_vector(void)
{
    /* the page is the physical size in points, whatever the dpi */
    CHECK(PLOT->ggsave(out("gg_6x4.pdf"), 6, 4) == 0);
    CHECK(file_has(out("gg_6x4.pdf"), "/MediaBox [0 0 432 288 ]"));
    CHECK(PLOT->ggsave(out("gg_6x4_96.pdf"), 6, 4, .dpi = 96) == 0);
    CHECK(file_has(out("gg_6x4_96.pdf"), "/MediaBox [0 0 432 288 ]"));
    CHECK(PLOT->ggsave(out("gg_cm.pdf"), 12.7, 7.62, .units = "cm") == 0);
    CHECK(file_has(out("gg_cm.pdf"), "/MediaBox [0 0 360 216 ]"));
    CHECK(PLOT->ggsave(out("gg_6x4.svg"), 6, 4) == 0);
    CHECK(file_has(out("gg_6x4.svg"), "width=\"432pt\" height=\"288pt\" viewBox=\"0 0 1800 1200\""));
    CHECK(PLOT->ggsave(out("gg_px.svg"), 800, 600, .units = "px", .dpi = 96) == 0);
    CHECK(file_has(out("gg_px.svg"), "width=\"600pt\" height=\"450pt\" viewBox=\"0 0 800 600\""));
    /* the device argument wins over the extension */
    CHECK(PLOT->ggsave(out("gg_device.out"), 3, 2, .device = "pdf") == 0);
    CHECK(file_has(out("gg_device.out"), "%PDF-1.4"));
}

static void test_ggsave_errors(void)
{
    ccplot_clear_error();
    CHECK(PLOT->ggsave(out("gg.bmp"), 4, 3) == -1);
    CHECK(strstr(ccplot_last_error(), "ggsave(): unknown device \"bmp\"") != NULL);
    ccplot_clear_error();
    CHECK(PLOT->ggsave(out("gg.png"), 4, 3, .units = "pt") == -1);
    CHECK(strstr(ccplot_last_error(), "units must be \"in\", \"cm\", \"mm\" or \"px\", not \"pt\"") != NULL);
    ccplot_clear_error();
    CHECK(PLOT->ggsave(out("gg.png"), 100, 100, .dpi = 600) == -1);
    CHECK(strstr(ccplot_last_error(), "60000 x 60000 pixels") != NULL);
    ccplot_clear_error();
    CHECK(PLOT->ggsave(out("gg.png"), -1, 3) == -1);
    CHECK(strstr(ccplot_last_error(), "width and height must be positive") != NULL);
    ccplot_clear_error();
    CHECK(PLOT->ggsave(NULL, 4, 3) == -1);
    CHECK(strstr(ccplot_last_error(), "filename is NULL") != NULL);
    ccplot_clear_error();
    CHECK(PLOT->ggsave("no/such/dir/x.pdf", 4, 3) == -1);
    CHECK(strstr(ccplot_last_error(), "cannot write") != NULL);
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_units_png),
          TEST_CASE(test_units_vector),
          TEST_CASE(test_ggsave_errors))
