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

TEST_MAIN(TEST_CASE(test_image_new_is_transparent),
          TEST_CASE(test_image_invalid_sizes),
          TEST_CASE(test_image_png_roundtrip))
