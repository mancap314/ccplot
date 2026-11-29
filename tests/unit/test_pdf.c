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

static const unsigned char *find_mem(const unsigned char *h, size_t n, const char *needle, size_t from)
{
    size_t m = strlen(needle);
    for (size_t i = from; i + m <= n; i++)
        if (memcmp(h + i, needle, m) == 0) return h + i;
    return NULL;
}

/*
 * PDF structure: header, the trailer's startxref pointing at the xref
 * table, every in-use xref entry pointing at "<n> 0 obj", every stream's
 * /Length matching the bytes before "endstream". Returns the number of
 * objects, or -1 with `why` set.
 */
static int pdf_structure(const unsigned char *s, size_t n, char *why, size_t whysz)
{
    if (n < 32 || memcmp(s, "%PDF-1.4\n", 9) != 0) return snprintf(why, whysz, "no %%PDF-1.4 header"), -1;
    const unsigned char *sx = NULL;
    for (size_t i = n - 9; i > 0 && !sx; i--)
        if (memcmp(s + i, "startxref", 9) == 0) sx = s + i;
    if (!sx) return snprintf(why, whysz, "no startxref"), -1;
    unsigned long xref = strtoul((const char *)sx + 10, NULL, 10);
    if (xref >= n || memcmp(s + xref, "xref\n", 5) != 0) return snprintf(why, whysz, "startxref is wrong"), -1;
    if (!find_mem(s, n, "%%EOF", (size_t)(sx - s))) return snprintf(why, whysz, "no %%%%EOF"), -1;
    const char *p = (const char *)s + xref + 5;
    int first, count;
    if (sscanf(p, "%d %d", &first, &count) != 2 || first != 0 || count < 2)
        return snprintf(why, whysz, "bad xref subsection"), -1;
    p = strchr(p, '\n') + 1;
    for (int i = 0; i < count; i++, p += 20) {
        if (i == 0) {
            if (strncmp(p, "0000000000 65535 f", 18)) return snprintf(why, whysz, "bad free entry"), -1;
            continue;
        }
        unsigned long off = strtoul(p, NULL, 10);
        char want[32];
        snprintf(want, sizeof want, "%d 0 obj", i);
        if (off >= n || strncmp((const char *)s + off, want, strlen(want)) != 0)
            return snprintf(why, whysz, "xref entry %d does not point at its object", i), -1;
    }
    if (!find_mem(s, n, "trailer\n<< /Size", xref)) return snprintf(why, whysz, "no trailer"), -1;
    /* streams */
    size_t at = 0;
    const unsigned char *st;
    while ((st = find_mem(s, n, "stream\n", at)) != NULL) {
        size_t data = (size_t)(st - s) + 7;
        if (st > s && st[-1] == 'd') { /* "endstream\n" */
            at = data;
            continue;
        }
        /* the dictionary before it holds /Length */
        const unsigned char *dict = st;
        while (dict > s && !(dict[0] == '<' && dict[1] == '<' && dict[-1] == '\n')) dict--;
        const unsigned char *lp = find_mem(s, n, "/Length ", (size_t)(dict - s));
        if (!lp || lp > st) return snprintf(why, whysz, "stream without /Length"), -1;
        unsigned long len = strtoul((const char *)lp + 8, NULL, 10);
        if (data + len + 10 > n || memcmp(s + data + len, "\nendstream", 10) != 0)
            return snprintf(why, whysz, "stream /Length %lu does not end at endstream", len), -1;
        at = data + len;
    }
    return count - 1;
}

/* Writes the PDF and the PNG of the same plot side by side (CI rasterises
 * the PDF and compares; see tools/pdf_compare.py). */
static void pair(const char *name, CcPlot *plot, int w, int h)
{
    char pdf[512], png[512];
    snprintf(pdf, sizeof pdf, "%s/%s.pdf", CCPLOT_TEST_OUTPUT_DIR, name);
    snprintf(png, sizeof png, "%s/%s.png", CCPLOT_TEST_OUTPUT_DIR, name);
    REQUIRE(plot->save_png(png, w, h) == 0);
    REQUIRE(plot->save_pdf(pdf, w, h) == 0);
    size_t n;
    unsigned char *s = read_file(pdf, &n);
    REQUIRE(s != NULL);
    char why[160] = "";
    int nobj = pdf_structure(s, n, why, sizeof why);
    if (nobj < 0) printf("       %s: %s\n", name, why);
    CHECK(nobj > 0);
    /* page size: pixels at 96 dpi in points */
    char box[64];
    snprintf(box, sizeof box, "/MediaBox [0 0 %g %g ]", w * 0.75, h * 0.75);
    CHECK(find_mem(s, n, box, 0) != NULL);
    free(s);
}

static void test_pdf_documents(void)
{
    ccplot_clear_error();
    CcPlot *a = ccplot(mpg, aes("displ", "hwy", .colour = "class"))
                    ->geom_point(.alpha = 0.7)
                    ->geom_smooth(aes(.group = "1"), .method = "lm", .colour = "black")
                    ->labs(.title = "Fuel use & engine size", .subtitle = "Kerning: AVATAR Wave To")
                    ->$$;
    pair("pdf_scatter", a, 560, 400);
    ccplot_free(a);
    CcPlot *b = ccplot(mpg, aes("class", .fill = "drv"))
                    ->geom_bar()
                    ->geom_hline(.yintercept = 20, .linetype = "dashed")
                    ->facet_wrap("~ year")
                    ->guides(.x = guide_axis(.angle = 45))
                    ->theme_bw()
                    ->$$;
    pair("pdf_facets", b, 560, 360);
    ccplot_free(b);
    CcPlot *c = ccplot(mpg, aes("class", .fill = "drv"))->geom_bar()->coord_polar()->$$;
    pair("pdf_polar", c, 400, 360);
    ccplot_free(c);
    DataFrame *grid = df_new()
                          ->col_d("x", (double[]){ 1, 2, 3, 1, 2, 3 }, 6)
                          ->col_d("y", (double[]){ 1, 1, 1, 2, 2, 2 }, 6)
                          ->col_d("z", (double[]){ 1, 2, 3, 4, 5, 6 }, 6)
                          ->$$;
    CcPlot *d = ccplot(grid, aes("x", "y", .fill = "z"))
                    ->geom_raster(.alpha = 0.8)
                    ->labs(.title = "Bold italic", .caption = "\xc3\xa9t\xc3\xa9 \xe2\x80\x94 x\xc2\xb2")
                    ->theme(.plot_title = element_text(.face = "bold.italic"))
                    ->$$;
    pair("pdf_raster", d, 400, 300);
    ccplot_free(d);
    df_free(grid);
}

static void test_pdf_content(void)
{
    char path[512];
    snprintf(path, sizeof path, "%s/pdf_raster.pdf", CCPLOT_TEST_OUTPUT_DIR);
    size_t n;
    unsigned char *s = read_file(path, &n);
    REQUIRE(s != NULL);
    /* two faces embedded as TrueType subsets with ToUnicode maps */
    CHECK(find_mem(s, n, "/BaseFont /CCPLTA+LiberationSans ", 0) != NULL);
    CHECK(find_mem(s, n, "/BaseFont /CCPLTD+LiberationSans-BoldItalic ", 0) != NULL);
    CHECK(find_mem(s, n, "/FontFile2", 0) != NULL);
    CHECK(find_mem(s, n, "/ToUnicode", 0) != NULL);
    CHECK(find_mem(s, n, "/Encoding /Identity-H", 0) != NULL);
    /* the raster: an image with a soft mask; transparency states */
    CHECK(find_mem(s, n, "/Subtype /Image", 0) != NULL);
    CHECK(find_mem(s, n, "/SMask", 0) != NULL);
    CHECK(find_mem(s, n, "/ca 0.8", 0) == NULL); /* the raster's alpha is in the mask */
    CHECK(find_mem(s, n, "/ExtGState", 0) != NULL);
    /* subsets are small: the four faces are ~400 kB each in full */
    CHECK(n < 80000);
    free(s);
}

static void test_pdf_errors(void)
{
    ccplot_clear_error();
    CHECK(ccplot(mtcars, aes("wt", "mpg"))->geom_point()->save_pdf(NULL, 320, 240) == -1);
    CHECK(strstr(ccplot_last_error(), "save_pdf(): path is NULL") != NULL);
    ccplot_clear_error();
    CHECK(ccplot(mtcars, aes("wt", "mpg"))->geom_point()->save_pdf("no/such/dir/x.pdf", 320, 240) == -1);
    CHECK(strstr(ccplot_last_error(), "cannot write") != NULL);
    ccplot_clear_error();
    CHECK(ccplot(mtcars, aes("wt", "nope"))->geom_point()->save_pdf("x.pdf", 320, 240) == -1);
    CHECK(strstr(ccplot_last_error(), "column \"nope\" not found") != NULL);
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_pdf_documents),
          TEST_CASE(test_pdf_content),
          TEST_CASE(test_pdf_errors))
