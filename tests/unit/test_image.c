/* SPDX-License-Identifier: MIT */
#include "ccplot.h"
#include "imgcmp.h"
#include "test.h"

#include <string.h>

static void test_image_new_is_transparent(void)
{
    CcImage *img = cc_image_new(7, 3);
    REQUIRE(img != NULL);
    CHECK_EQ_INT(img->width, 7);
    CHECK_EQ_INT(img->height, 3);
    CHECK_EQ_INT(img->stride, 28);
    int nonzero = 0;
    for (int i = 0; i < img->stride * img->height; i++) nonzero |= img->pixels[i];
    CHECK_EQ_INT(nonzero, 0);
    cc_image_free(img);
}

static void test_image_invalid_sizes(void)
{
    CHECK(cc_image_new(0, 10) == NULL);
    CHECK(cc_image_new(10, -1) == NULL);
    CHECK(cc_image_new(1 << 20, 1) == NULL);
    cc_image_free(NULL); /* must be a no-op */
}

static void test_image_png_roundtrip(void)
{
    Image *img = image_new(5, 4); /* short names */
    REQUIRE(img != NULL);
    for (int i = 0; i < img->stride * img->height; i++) img->pixels[i] = (uint8_t)(i * 7);
    const char *path = CCPLOT_TEST_OUTPUT_DIR "/image_roundtrip.png";
    REQUIRE(image_save_png(img, path) == 0);

    imgcmp_image back;
    REQUIRE(imgcmp_load_png(path, &back) == 0);
    CHECK_EQ_INT(back.width, 5);
    CHECK_EQ_INT(back.height, 4);
    CHECK(memcmp(back.pixels, img->pixels, (size_t)img->stride * img->height) == 0);
    imgcmp_free(&back);

    CHECK(cc_image_save_png(NULL, path) == -1);
    image_free(img);
}

static void test_image_convert(void)
{
    Image *img = image_new(2, 1);
    REQUIRE(img != NULL);
    uint8_t px[8] = { 200, 100, 50, 255, 200, 100, 50, 128 }; /* opaque, half alpha */
    memcpy(img->pixels, px, 8);
    Image *c = image_convert(img, CC_FMT_BGRA);
    REQUIRE(c != NULL);
    CHECK(c->pixels[0] == 50 && c->pixels[1] == 100 && c->pixels[2] == 200 && c->pixels[3] == 255);
    image_free(c);
    c = image_convert(img, CC_FMT_BGRA | CC_PREMULTIPLIED); /* Cairo ARGB32, little-endian */
    REQUIRE(c != NULL);
    CHECK_EQ_INT(c->pixels[4], (50 * 128 + 127) / 255);
    CHECK_EQ_INT(c->pixels[5], (100 * 128 + 127) / 255);
    CHECK_EQ_INT(c->pixels[6], (200 * 128 + 127) / 255);
    CHECK_EQ_INT(c->pixels[7], 128);
    CHECK_EQ_INT(c->pixels[2], 200); /* opaque pixel unchanged by premultiplying */
    image_free(c);
    c = image_convert(img, CC_FMT_ARGB);
    REQUIRE(c != NULL);
    CHECK(c->pixels[0] == 255 && c->pixels[1] == 200 && c->pixels[3] == 50);
    image_free(c);
    c = image_convert(img, CC_FMT_ABGR);
    REQUIRE(c != NULL);
    CHECK(c->pixels[0] == 255 && c->pixels[1] == 50 && c->pixels[3] == 200);
    image_free(c);
    c = image_convert(img, CC_FMT_RGBA);
    REQUIRE(c != NULL);
    CHECK(memcmp(c->pixels, px, 8) == 0);
    image_free(c);
    CHECK(image_convert(img, 7) == NULL);
    CHECK(image_convert(NULL, CC_FMT_BGRA) == NULL);
    image_free(img);
}

static void test_plot_save_png(void)
{
    ccplot_clear_error();
    const char *path = CCPLOT_TEST_OUTPUT_DIR "/save_png_test.png";
    CHECK_EQ_INT(ccplot(mtcars, aes("wt", "mpg"))->geom_point()->save_png(path, 320, 240), 0);
    imgcmp_image back;
    REQUIRE(imgcmp_load_png(path, &back) == 0);
    CHECK_EQ_INT(back.width, 320);
    CHECK_EQ_INT(back.height, 240);
    imgcmp_free(&back);
    /* a kept plot can be saved several times */
    Plot *p = ccplot(mtcars, aes("wt", "mpg"))->geom_point()->$$;
    CHECK_EQ_INT($(p)->save_png(path, 200, 150), 0);
    CHECK_EQ_INT($(p)->save_png(CCPLOT_TEST_OUTPUT_DIR "/no_such_dir/x.png", 200, 150), -1);
    CHECK(strstr(ccplot_last_error(), "cannot write") != NULL);
    ccplot_free(p);
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_image_new_is_transparent),
          TEST_CASE(test_image_convert),
          TEST_CASE(test_plot_save_png),
          TEST_CASE(test_image_invalid_sizes),
          TEST_CASE(test_image_png_roundtrip))
