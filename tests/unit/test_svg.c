/* SPDX-License-Identifier: MIT */
#include "cyplot.h"
#include "test.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* A small XML well-formedness check: nesting, quoting, entities            */
/* ------------------------------------------------------------------------ */

static int xml_ok(const char *s, char *why, size_t whysz)
{
    char stack[64][32];
    int depth = 0, root_seen = 0;
    const char *p = s;
    if (strncmp(p, "<?xml", 5) == 0) {
        p = strstr(p, "?>");
        if (!p) return snprintf(why, whysz, "unterminated XML declaration"), 0;
        p += 2;
    }
    while (*p) {
        if (*p != '<') {
            if (*p == '&') {
                const char *e = strchr(p, ';');
                if (!e || e - p > 8) return snprintf(why, whysz, "bad entity near %.20s", p), 0;
                if (strncmp(p, "&amp;", 5) && strncmp(p, "&lt;", 4) && strncmp(p, "&gt;", 4) &&
                    strncmp(p, "&quot;", 6) && strncmp(p, "&apos;", 6))
                    return snprintf(why, whysz, "unknown entity near %.20s", p), 0;
            } else if (depth == 0 && !isspace((unsigned char)*p)) {
                return snprintf(why, whysz, "text outside the root near %.20s", p), 0;
            }
            p++;
            continue;
        }
        if (p[1] == '/') { /* end tag */
            const char *n = p + 2;
            size_t len = strcspn(n, ">");
            if (depth == 0 || strlen(stack[depth - 1]) != len || strncmp(stack[depth - 1], n, len))
                return snprintf(why, whysz, "mismatched end tag near %.30s", p), 0;
            depth--;
            p = n + len + 1;
            continue;
        }
        /* start tag: name, attributes name="value", optional / */
        const char *n = p + 1;
        size_t len = 0;
        while (n[len] && (isalnum((unsigned char)n[len]) || n[len] == ':' || n[len] == '-' || n[len] == '_')) len++;
        if (len == 0 || len >= 32) return snprintf(why, whysz, "bad tag name near %.20s", p), 0;
        if (depth == 0 && root_seen) return snprintf(why, whysz, "second root element"), 0;
        const char *a = n + len;
        for (;;) {
            while (isspace((unsigned char)*a)) a++;
            if (*a == '>' || (a[0] == '/' && a[1] == '>')) break;
            const char *an = a;
            while (*a && *a != '=' && !isspace((unsigned char)*a)) a++;
            if (a == an || *a != '=' || a[1] != '"') return snprintf(why, whysz, "bad attribute near %.30s", an), 0;
            const char *end = strchr(a + 2, '"');
            if (!end) return snprintf(why, whysz, "unterminated attribute"), 0;
            for (const char *c = a + 2; c < end; c++)
                if (*c == '<') return snprintf(why, whysz, "'<' in an attribute"), 0;
            a = end + 1;
        }
        if (*a == '/') {
            p = a + 2;
            if (depth == 0) root_seen = 1;
        } else {
            if (depth >= 64) return snprintf(why, whysz, "too deep"), 0;
            memcpy(stack[depth], n, len);
            stack[depth][len] = 0;
            depth++;
            if (depth == 1) root_seen = 1;
            p = a + 1;
        }
    }
    if (depth != 0) return snprintf(why, whysz, "unclosed <%s>", stack[depth - 1]), 0;
    if (!root_seen) return snprintf(why, whysz, "no root element"), 0;
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Reference files: text equal, numbers within 0.002                         */
/* ------------------------------------------------------------------------ */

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

static int write_file(const char *path, const char *s)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t n = strlen(s);
    int ok = fwrite(s, 1, n, f) == n;
    return fclose(f) == 0 && ok ? 0 : -1;
}

static int is_num_start(const char *p, const char *base)
{
    if (isdigit((unsigned char)*p)) return p == base || !(isalpha((unsigned char)p[-1]) || p[-1] == '#' || p[-1] == '_');
    if (*p == '-' && isdigit((unsigned char)p[1])) return 1;
    return 0;
}

/* First difference beyond tolerance, or NULL. Base64 data must match exactly. */
static const char *svg_diff(const char *a, const char *b)
{
    const char *pa = a, *pb = b;
    while (*pa && *pb) {
        if (is_num_start(pa, a) && is_num_start(pb, b)) {
            char *ea, *eb;
            double x = strtod(pa, &ea), y = strtod(pb, &eb);
            if (fabs(x - y) > 0.002 + 1e-9 * fabs(y)) return pa;
            pa = ea, pb = eb;
            continue;
        }
        if (*pa != *pb) return pa;
        pa++, pb++;
    }
    return *pa || *pb ? pa : NULL;
}

static void check_reference(const char *name, const char *svg)
{
    char path[512];
    snprintf(path, sizeof path, "%s/tests/golden/%s.svg", CYPLOT_SOURCE_DIR, name);
    const char *upd = getenv("CYPLOT_UPDATE_GOLDEN");
    if (upd && *upd && strcmp(upd, "0") != 0) {
        CHECK(write_file(path, svg) == 0);
        printf("       updated reference %s\n", path);
        return;
    }
    char *want = read_file(path);
    if (!want) {
        CHECK_STR_EQ(path, "(missing reference: run with CYPLOT_UPDATE_GOLDEN=1)");
        return;
    }
    /* line endings may change in a checkout */
    char *w = want, *r = want;
    for (; *r; r++)
        if (*r != '\r') *w++ = *r;
    *w = 0;
    const char *d = svg_diff(svg, want);
    if (d) printf("       %s differs at: %.80s\n", name, d);
    CHECK(d == NULL);
    free(want);
    /* also written next to the test output, for viewing */
    snprintf(path, sizeof path, "%s/%s.svg", CYPLOT_TEST_OUTPUT_DIR, name);
    write_file(path, svg);
}

static void check_svg(const char *name, char *svg)
{
    REQUIRE(svg != NULL);
    char why[160] = "";
    int ok = xml_ok(svg, why, sizeof why);
    if (!ok) printf("       %s: %s\n", name, why);
    CHECK(ok);
    check_reference(name, svg);
    cy_string_free(svg);
}

/* ------------------------------------------------------------------------ */
/* Tests                                                                     */
/* ------------------------------------------------------------------------ */

static void test_svg_documents(void)
{
    cyplot_clear_error();
    /* points, legend, title with characters to escape */
    check_svg("svg_scatter", cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                                 ->geom_point()
                                 ->geom_smooth(aes(.group = "1"), .method = "lm", .colour = "black")
                                 ->labs(.title = "Fuel use & engine size <mpg>", .subtitle = "\"quoted\" 'text'")
                                 ->render_svg(560, 400));
    /* facets (clip paths), rotated text, dashed lines, bars */
    check_svg("svg_facets", cyplot(mpg, aes("class", .fill = "drv"))
                                ->geom_bar()
                                ->geom_hline(.yintercept = 20, .linetype = "dashed")
                                ->facet_wrap("~ year")
                                ->guides(.x = guide_axis(.angle = 45))
                                ->render_svg(560, 360));
    /* polar coordinates (munched wedges) */
    check_svg("svg_polar", cyplot(mpg, aes("class", .fill = "drv"))->geom_bar()->coord_polar()->render_svg(400, 360));
    /* geom_raster: one embedded PNG */
    DataFrame *grid = df_new()
                          ->col_d("x", (double[]){ 1, 2, 3, 1, 2, 3 }, 6)
                          ->col_d("y", (double[]){ 1, 1, 1, 2, 2, 2 }, 6)
                          ->col_d("z", (double[]){ 1, 2, 3, 4, 5, 6 }, 6)
                          ->$$;
    char *svg = cyplot(grid, aes("x", "y", .fill = "z"))->geom_raster()->render_svg(400, 300);
    REQUIRE(svg != NULL);
    CHECK(strstr(svg, "<image") != NULL);
    CHECK(strstr(svg, "data:image/png;base64,iVBORw0KGgo") != NULL);
    check_svg("svg_raster", svg);
    df_free(grid);
}

static void test_svg_text_options(void)
{
    DataFrame *df = mtcars;
    char *t = cyplot(df, aes("wt", "mpg"))->geom_point()->labs(.title = "A & B")->$$->render_svg(300, 200);
    REQUIRE(t != NULL);
    CHECK(strstr(t, "<text") != NULL);
    CHECK(strstr(t, "A &amp; B") != NULL);
    CHECK(strstr(t, "font-family=\"Liberation Sans") != NULL);
    cy_string_free(t);
    char *paths = cyplot(df, aes("wt", "mpg"))->geom_point()->render_svg(300, 200, .text_as_paths = 1);
    REQUIRE(paths != NULL);
    CHECK(strstr(paths, "<text") == NULL);
    char why[160];
    CHECK(xml_ok(paths, why, sizeof why));
    cy_string_free(paths);
    /* the document size follows dpi: twice the pixels' worth of drawing */
    char *big = cyplot(df, aes("wt", "mpg"))->geom_point()->render_svg(600, 400, .dpi = 192);
    REQUIRE(big != NULL);
    CHECK(strstr(big, "width=\"600px\" height=\"400px\" viewBox=\"0 0 600 400\"") != NULL);
    cy_string_free(big);
    df_free(df);
}

static void test_save_svg(void)
{
    char path[512];
    snprintf(path, sizeof path, "%s/save_svg_test.svg", CYPLOT_TEST_OUTPUT_DIR);
    remove(path);
    CHECK(cyplot(mtcars, aes("wt", "mpg"))->geom_point()->save_svg(path, 320, 240) == 0);
    char *s = read_file(path);
    REQUIRE(s != NULL);
    char why[160];
    CHECK(xml_ok(s, why, sizeof why));
    free(s);
    cyplot_clear_error();
    CHECK(cyplot(mtcars, aes("wt", "mpg"))->geom_point()->save_svg(NULL, 320, 240) == -1);
    CHECK(strstr(cyplot_last_error(), "save_svg(): path is NULL") != NULL);
    cyplot_clear_error();
    CHECK(cyplot(mtcars, aes("wt", "mpg"))->geom_point()->save_svg("no/such/dir/x.svg", 320, 240) == -1);
    CHECK(strstr(cyplot_last_error(), "cannot write") != NULL);
    cyplot_clear_error();
    CHECK(cyplot(mtcars, aes("wt", "nope"))->geom_point()->render_svg(320, 240) == NULL);
    CHECK(strstr(cyplot_last_error(), "column \"nope\" not found") != NULL);
    cyplot_clear_error();
}

/* The checker itself */
static void test_xml_checker(void)
{
    char why[160];
    CHECK(xml_ok("<a><b x=\"1\"/>t &amp; u</a>", why, sizeof why));
    CHECK(!xml_ok("<a><b></a>", why, sizeof why));
    CHECK(!xml_ok("<a x=1/>", why, sizeof why));
    CHECK(!xml_ok("<a>&nbsp;</a>", why, sizeof why));
    CHECK(!xml_ok("<a/><b/>", why, sizeof why));
    CHECK(svg_diff("x=\"1.000\"", "x=\"1.001\"") == NULL);
    CHECK(svg_diff("x=\"1.000\"", "x=\"1.01\"") != NULL);
    CHECK(svg_diff("#FF0000", "#FF0001") != NULL);
}

TEST_MAIN(TEST_CASE(test_xml_checker),
          TEST_CASE(test_svg_documents),
          TEST_CASE(test_svg_text_options),
          TEST_CASE(test_save_svg))
