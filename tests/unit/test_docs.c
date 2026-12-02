/*
 * The API reference (docs/reference.md) names every public short name of
 * include/cyplot.h: each function-like macro that is not an internal or
 * cy_-prefixed long form, the dataset and image names, and the plot
 * methods without a macro. A name added to the header without
 * documentation fails this test.
 * SPDX-License-Identifier: MIT
 */
#include "test.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = malloc((size_t)n + 1);
    if (s && fread(s, 1, (size_t)n, f) != (size_t)n) {
        free(s);
        s = NULL;
    }
    if (s) s[n] = 0;
    fclose(f);
    return s;
}

static int is_word_char(int c) { return isalnum(c) || c == '_'; }

/* `name` appears in `text` as a whole word. */
static int has_word(const char *text, const char *name)
{
    size_t n = strlen(name);
    for (const char *p = strstr(text, name); p; p = strstr(p + 1, name)) {
        int before = p > text && is_word_char((unsigned char)p[-1]);
        int after = is_word_char((unsigned char)p[n]);
        if (!before && !after) return 1;
    }
    return 0;
}

static void test_reference_covers_header(void)
{
    char *h = read_file(CYPLOT_SOURCE_DIR "/include/cyplot.h");
    char *doc = read_file(CYPLOT_SOURCE_DIR "/docs/reference.md");
    REQUIRE(h != NULL);
    REQUIRE(doc != NULL);
    int checked = 0;
    /* function-like macros: "#define name(" */
    for (const char *p = strstr(h, "\n#define "); p; p = strstr(p + 1, "\n#define ")) {
        const char *name = p + 9;
        size_t n = 0;
        while (is_word_char((unsigned char)name[n])) n++;
        if (n == 0 || name[n] != '(' || !islower((unsigned char)name[0])) continue;
        char w[64];
        if (n >= sizeof w) continue;
        memcpy(w, name, n);
        w[n] = 0;
        if (!strncmp(w, "cy_", 3)) continue; /* long names: the short ones are documented */
        checked++;
        if (!has_word(doc, w)) {
            printf("       not in docs/reference.md: %s\n", w);
            CHECK(0);
        }
    }
    /* object-like short names and methods without a macro */
    static const char *const more[] = { "mtcars", "iris", "mpg", "economics", "df_new", "df_free", "image_new",
                                        "image_free", "image_save_png", "image_convert", "render", "render_dpi",
                                        "save_png", "keep", "threads", "cyplot_free", "cyplot_last_error",
                                        "cyplot_clear_error", "cyplot_failed", "cy_string_free",
                                        "cy_image_save_png_dpi", "cy_image_save_png_level", "CY_NA", "CY_NO_BREAKS", "CY_NO_LABELS" };
    for (size_t k = 0; k < sizeof more / sizeof *more; k++) {
        checked++;
        if (!has_word(doc, more[k])) {
            printf("       not in docs/reference.md: %s\n", more[k]);
            CHECK(0);
        }
    }
    CHECK(checked > 150);
    free(h);
    free(doc);
}

TEST_MAIN(TEST_CASE(test_reference_covers_header))
