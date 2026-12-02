/* SPDX-License-Identifier: MIT */
#include "scale/breaks.h"
#include "scale/palettes.h"
#include "scale/scale.h"
#include "scale/labels.h"
#include "scale/date_breaks.h"
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* --- continuous position scale ------------------------------------------- */

static void test_continuous_expansion(void)
{
    cy_scale s;
    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_CONT;
    double r[2];
    cy_scale_view_range(&s, NULL, 1, r); /* no data: [0, 1] + 5% */
    CHECK_NEAR(r[0], -0.05, 1e-12);
    CHECK_NEAR(r[1], 1.05, 1e-12);

    double wt[3] = { 2.62, 1.513, 5.424 }; /* mtcars$wt extremes */
    cy_scale_train_num(&s, wt, 3);
    double more[2] = { NAN, INFINITY };    /* ignored */
    cy_scale_train_num(&s, more, 2);
    cy_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 1.513 - 0.05 * 3.911, 1e-12);
    CHECK_NEAR(r[1], 5.424 + 0.05 * 3.911, 1e-12);
    cy_scale_view_range(&s, NULL, 0, r);  /* expand = FALSE */
    CHECK_NEAR(r[0], 1.513, 0);
    double lim[2] = { 0, 10 };            /* coord_cartesian(xlim) */
    cy_scale_view_range(&s, lim, 1, r);
    CHECK_NEAR(r[0], -0.5, 1e-12);
    CHECK_NEAR(r[1], 10.5, 1e-12);
    cy_scale_free(&s);

    /* zero-width data range widens by 1 */
    cy_scale_init(&s, CY_A_Y);
    s.kind = CY_SCALE_CONT;
    double c[2] = { 3, 3 };
    cy_scale_train_num(&s, c, 2);
    cy_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 2.5, 1e-12);
    CHECK_NEAR(r[1], 3.5, 1e-12);
    cy_scale_free(&s);
}

/* --- discrete position scale --------------------------------------------- */

static void disc_vec(cy_vec *v, const char *const *levels, int nl, const int *codes, int n,
                     int is_factor)
{
    memset(v, 0, sizeof *v);
    v->kind = CY_VEC_DISC;
    v->n = n;
    v->is_factor = is_factor;
    v->nlevels = nl;
    v->levels = malloc((size_t)nl * sizeof(char *));
    for (int k = 0; k < nl; k++) {
        v->levels[k] = malloc(strlen(levels[k]) + 1);
        strcpy(v->levels[k], levels[k]);
    }
    v->code = malloc((size_t)n * sizeof(int));
    memcpy(v->code, codes, (size_t)n * sizeof(int));
}

static void test_discrete_scale(void)
{
    cy_scale s;
    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_DISC;
    cy_vec a, b;
    /* character data from two layers: union stays sorted */
    disc_vec(&a, (const char *[]){ "compact", "suv" }, 2, (int[]){ 0, 1, 1 }, 3, 0);
    disc_vec(&b, (const char *[]){ "midsize", "pickup", "zzz" }, 3, (int[]){ 0, 1, -1 }, 3, 0);
    REQUIRE(cy_scale_train_disc(&s, &a) == 0);
    REQUIRE(cy_scale_train_disc(&s, &b) == 0);
    CHECK_EQ_INT(s.nlevels, 4); /* "zzz" never occurs: dropped */
    const char *expect[4] = { "compact", "midsize", "pickup", "suv" };
    for (int k = 0; k < 4; k++) CHECK_STR_EQ(s.levels[k], expect[k]);
    CHECK_EQ_INT(cy_scale_level_index(&s, "pickup"), 2);
    CHECK_EQ_INT(cy_scale_level_index(&s, "zzz"), -1);

    double r[2];
    cy_scale_view_range(&s, NULL, 1, r); /* [1, 4] + 0.6 */
    CHECK_NEAR(r[0], 0.4, 1e-12);
    CHECK_NEAR(r[1], 4.6, 1e-12);
    /* bars (x +- 0.45) stay inside the discrete expansion */
    double edges[2] = { 0.55, 4.45 };
    cy_scale_train_num(&s, edges, 2);
    cy_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 0.4, 1e-12);
    CHECK_NEAR(r[1], 4.6, 1e-12);
    /* ... but wider continuous values widen it */
    double wide[1] = { 5.2 };
    cy_scale_train_num(&s, wide, 1);
    cy_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[1], 5.2, 1e-12);

    cy_breaks br;
    cy_scale_breaks(&s, r, &br);
    CHECK_EQ_INT(br.n, 4);
    CHECK_NEAR(br.pos[3], 4, 0);
    CHECK_STR_EQ(br.label[1], "midsize");
    CHECK_EQ_INT(br.nminor, 0);
    cy_vec_free(&a);
    cy_vec_free(&b);
    cy_scale_free(&s);

    /* factor data keeps level order (not sorted); one level -> +-0.5 */
    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_DISC;
    disc_vec(&a, (const char *[]){ "low", "mid", "high" }, 3, (int[]){ 2, 0, 0 }, 3, 1);
    REQUIRE(cy_scale_train_disc(&s, &a) == 0);
    CHECK_EQ_INT(s.nlevels, 2);
    CHECK_STR_EQ(s.levels[0], "low");
    CHECK_STR_EQ(s.levels[1], "high");
    cy_vec_free(&a);
    cy_scale_free(&s);

    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_DISC;
    disc_vec(&a, (const char *[]){ "only" }, 1, (int[]){ 0, 0 }, 2, 0);
    cy_scale_train_disc(&s, &a);
    cy_scale_view_range(&s, NULL, 1, r);
    CHECK_NEAR(r[0], 0.5, 1e-12);
    CHECK_NEAR(r[1], 1.5, 1e-12);
    cy_vec_free(&a);
    cy_scale_free(&s);
}

/* --- breaks --------------------------------------------------------------- */

static void check_breaks(double lo, double hi, const double *expect, int n)
{
    double b[CY_MAX_BREAKS];
    int got = cy_extended_breaks(lo, hi, 5, b, CY_MAX_BREAKS);
    CHECK_EQ_INT(got, n);
    for (int i = 0; i < n && i < got; i++) CHECK_NEAR(b[i], expect[i], 1e-12);
}

/* Scale breaks: extended breaks on the 5%-expanded range, then censored to
 * it, as ggplot does. Expectations are the axes ggplot draws. */
static void check_scale_breaks(double lo, double hi, const double *expect, int n)
{
    cy_scale s;
    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_CONT;
    double r[2] = { lo, hi };
    cy_breaks br;
    cy_scale_breaks(&s, r, &br);
    CHECK_EQ_INT(br.n, n);
    for (int i = 0; i < n && i < br.n; i++) CHECK_NEAR(br.pos[i], expect[i], 1e-12);
    cy_scale_free(&s);
}

static void test_extended_breaks(void)
{
    /* the raw algorithm may label beyond the data (wt: 1..6) ... */
    check_breaks(1.513 - 0.19555, 5.424 + 0.19555, (double[]){ 1, 2, 3, 4, 5, 6 }, 6);
    /* ... the scale censors to the expanded range: mtcars wt -> 2 3 4 5 */
    check_scale_breaks(1.513 - 0.19555, 5.424 + 0.19555, (double[]){ 2, 3, 4, 5 }, 4);
    /* mtcars mpg: 10 15 20 25 30 35 */
    check_scale_breaks(10.4 - 1.175, 33.9 + 1.175, (double[]){ 10, 15, 20, 25, 30, 35 }, 6);
    /* mpg hwy: 20 30 40 */
    check_scale_breaks(12 - 1.6, 44 + 1.6, (double[]){ 20, 30, 40 }, 3);
    /* mpg displ: 2 3 4 5 6 7 */
    check_scale_breaks(1.6 - 0.27, 7 + 0.27, (double[]){ 2, 3, 4, 5, 6, 7 }, 6);
    double b[CY_MAX_BREAKS];
    /* canonical ranges */
    check_breaks(0, 1, (double[]){ 0, 0.25, 0.5, 0.75, 1 }, 5);
    check_breaks(0, 100, (double[]){ 0, 25, 50, 75, 100 }, 5);
    check_breaks(-1, 1, (double[]){ -1, -0.5, 0, 0.5, 1 }, 5);
    check_breaks(3, 3, (double[]){ 3 }, 1);
    CHECK_EQ_INT(cy_extended_breaks(NAN, 1, 5, b, 8), 0);

    /* scale breaks: censored to the range, R-formatted labels, minors */
    cy_scale s;
    cy_scale_init(&s, CY_A_X);
    s.kind = CY_SCALE_CONT;
    double r[2] = { 1.31745, 5.61955 };
    cy_breaks br;
    cy_scale_breaks(&s, r, &br);
    CHECK_EQ_INT(br.n, 4);
    CHECK_STR_EQ(br.label[0], "2");
    CHECK_EQ_INT(br.nminor, 5); /* 1.5 2.5 3.5 4.5 5.5 */
    CHECK_NEAR(br.minor[0], 1.5, 1e-12);
    CHECK_NEAR(br.minor[4], 5.5, 1e-12);
    double r2[2] = { -0.05, 1.05 };
    cy_scale_breaks(&s, r2, &br);
    CHECK_EQ_INT(br.n, 5);
    CHECK_STR_EQ(br.label[0], "0.00"); /* common decimals, like R */
    CHECK_STR_EQ(br.label[1], "0.25");
    cy_scale_free(&s);
}

/* --- colour / fill --------------------------------------------------------- */

static void hex(cy_rgba c, char b[10]) { cy_color_to_hex(c, b); }

static void test_colour_scales(void)
{
    char b[10];
    /* continuous default: "#132B43" -> "#56B1F7" in Lab; R gives #336A98 at 0.5 */
    hex(cy_pal_gradient_default(0), b);   CHECK_STR_EQ(b, "#132B43");
    hex(cy_pal_gradient_default(0.5), b); CHECK_STR_EQ(b, "#336A98");
    hex(cy_pal_gradient_default(1), b);   CHECK_STR_EQ(b, "#56B1F7");

    /* discrete: hue palette over the scale's levels, NA -> grey50 */
    cy_scale s;
    cy_scale_init(&s, CY_A_COLOUR);
    s.kind = CY_SCALE_DISC;
    cy_vec v;
    disc_vec(&v, (const char *[]){ "4", "6", "8" }, 3, (int[]){ 1, 0, 2, -1 }, 4, 1);
    REQUIRE(cy_scale_train_disc(&s, &v) == 0);
    cy_ldata d;
    memset(&d, 0, sizeof d);
    d.n = 4;
    d.aes[CY_A_COLOUR] = v;
    char err[100];
    REQUIRE(cy_scale_map(&s, &d, err, sizeof err) == 0);
    hex(d.colour_v[0], b); CHECK_STR_EQ(b, "#00BA38");
    hex(d.colour_v[1], b); CHECK_STR_EQ(b, "#F8766D");
    hex(d.colour_v[2], b); CHECK_STR_EQ(b, "#619CFF");
    hex(d.colour_v[3], b); CHECK_STR_EQ(b, "#7F7F7F");
    cy_ldata_free(&d);
    cy_scale_free(&s);

    /* continuous fill: rescaled over the trained range */
    cy_scale_init(&s, CY_A_FILL);
    s.kind = CY_SCALE_CONT;
    memset(&d, 0, sizeof d);
    d.n = 3;
    double *f = cy_ldata_set_num(&d, CY_A_FILL);
    f[0] = 10, f[1] = 20, f[2] = 15;
    cy_scale_train_num(&s, f, 3);
    REQUIRE(cy_scale_map(&s, &d, err, sizeof err) == 0);
    hex(d.fill_v[0], b); CHECK_STR_EQ(b, "#132B43");
    hex(d.fill_v[1], b); CHECK_STR_EQ(b, "#56B1F7");
    hex(d.fill_v[2], b); CHECK_STR_EQ(b, "#336A98");
    /* a discrete value on a continuous scale is an error */
    cy_scale ds;
    cy_scale_init(&ds, CY_A_FILL);
    ds.kind = CY_SCALE_DISC;
    CHECK_EQ_INT(cy_scale_map(&ds, &d, err, sizeof err), -1);
    CHECK(strstr(err, "continuous value supplied to the discrete fill scale") != NULL);
    cy_ldata_free(&d);
    cy_scale_free(&s);
    cy_scale_free(&ds);
}

/* --- size, shape, alpha, linetype ---------------------------------------- */

static void test_size_shape_alpha_scales(void)
{
    char err[100];
    cy_scale s;
    cy_ldata d;

    /* continuous size: area palette over 1..6 */
    cy_scale_init(&s, CY_A_SIZE);
    s.kind = CY_SCALE_CONT;
    memset(&d, 0, sizeof d);
    d.n = 4;
    double *v = cy_ldata_set_num(&d, CY_A_SIZE);
    v[0] = 0, v[1] = 100, v[2] = 25, v[3] = NAN;
    cy_scale_train_num(&s, v, 4);
    REQUIRE(cy_scale_map(&s, &d, err, sizeof err) == 0);
    CHECK_NEAR(d.size_v[0], 1, 1e-12);
    CHECK_NEAR(d.size_v[1], 6, 1e-12);
    CHECK_NEAR(d.size_v[2], 1 + 5 * 0.5, 1e-12); /* sqrt(0.25) */
    CHECK(d.size_v[3] != d.size_v[3]);            /* NA stays NA */
    cy_ldata_free(&d);
    cy_scale_free(&s);

    /* continuous alpha: 0.1..1 linear */
    cy_scale_init(&s, CY_A_ALPHA);
    s.kind = CY_SCALE_CONT;
    memset(&d, 0, sizeof d);
    d.n = 3;
    v = cy_ldata_set_num(&d, CY_A_ALPHA);
    v[0] = 2, v[1] = 4, v[2] = 3;
    cy_scale_train_num(&s, v, 3);
    REQUIRE(cy_scale_map(&s, &d, err, sizeof err) == 0);
    CHECK_NEAR(d.alpha_v[0], 0.1, 1e-12);
    CHECK_NEAR(d.alpha_v[1], 1.0, 1e-12);
    CHECK_NEAR(d.alpha_v[2], 0.55, 1e-12);
    /* shape cannot be continuous */
    cy_scale sh;
    cy_scale_init(&sh, CY_A_SHAPE);
    sh.kind = CY_SCALE_CONT;
    d.aes[CY_A_SHAPE] = d.aes[CY_A_ALPHA];
    memset(&d.aes[CY_A_ALPHA], 0, sizeof d.aes[CY_A_ALPHA]);
    CHECK_EQ_INT(cy_scale_map(&sh, &d, err, sizeof err), -1);
    CHECK_STR_EQ(err, "a continuous variable cannot be mapped to shape");
    cy_ldata_free(&d);
    cy_scale_free(&s);
    cy_scale_free(&sh);

    /* discrete shape: 16 17 15 3 7 8, then NA; discrete size: ordinal areas */
    const char *lv[7] = { "a", "b", "c", "d", "e", "f", "g" };
    int codes[7] = { 0, 1, 2, 3, 4, 5, 6 };
    cy_scale_init(&s, CY_A_SHAPE);
    s.kind = CY_SCALE_DISC;
    memset(&d, 0, sizeof d);
    d.n = 7;
    disc_vec(&d.aes[CY_A_SHAPE], lv, 7, codes, 7, 0);
    REQUIRE(cy_scale_train_disc(&s, &d.aes[CY_A_SHAPE]) == 0);
    REQUIRE(cy_scale_map(&s, &d, err, sizeof err) == 0);
    double expect[6] = { 16, 17, 15, 3, 7, 8 };
    for (int i = 0; i < 6; i++) CHECK_NEAR(d.shape_v[i], expect[i], 0);
    CHECK(d.shape_v[6] != d.shape_v[6]); /* 7th level: NA, not drawn */
    cy_ldata_free(&d);
    cy_scale_free(&s);

    CHECK_NEAR(cy_pal_size_ordinal(0, 3, 2, 6), 2, 1e-12);
    CHECK_NEAR(cy_pal_size_ordinal(1, 3, 2, 6), sqrt(20), 1e-12);
    CHECK_NEAR(cy_pal_size_ordinal(2, 3, 2, 6), 6, 1e-12);
    CHECK_STR_EQ(cy_pal_linetype(0), "solid");
    CHECK_STR_EQ(cy_pal_linetype(1), "22");
    CHECK(cy_pal_linetype(13) == NULL);
    CHECK_NEAR(cy_rescale(5, 5, 5), 0.5, 0); /* zero range */
}

static void test_label_formatters(void)
{
    /* scales 1.4.0: label_*()(x) */
    const struct {
        CyLabelFn f;
        int n;
        double x[5];
        const char *want[5];
    } cases[] = {
    { label_percent(), 5, { 0, 0.25, 0.5, 0.75, 1 }, { "0%", "25%", "50%", "75%", "100%" } },
    { label_percent(), 3, { 0.001, 0.012500000000000001, 0.02 }, { "0.10%", "1.25%", "2.00%" } },
    { label_percent(.accuracy = 1), 3, { 0.123, 0.45600000000000002, 1 }, { "12%", "46%", "100%" } },
    { label_comma(), 4, { 1000, 25000, 1000000, 0 }, { "1,000", "25,000", "1,000,000", "0" } },
    { label_comma(), 3, { 1500.5, 2000, 2500.25 }, { "1,500", "2,000", "2,500" } },
    { label_dollar(), 3, { 0.5, 1.25, 3 }, { "$0.50", "$1.25", "$3.00" } },
    { label_dollar(), 3, { -5, 10, 15 }, { "-$5", "$10", "$15" } },
    { label_dollar(), 3, { 100000, 200000, 300000.5 }, { "$100,000", "$200,000", "$300,000" } },
    { label_number(.accuracy = 0.1), 3, { 1.234, 10, 12.25 }, { "1.2", "10.0", "12.2" } },
    { label_number(.scale = 0.001, .suffix = " k", .big_mark = ","), 4, { 0, 5000, 10000, 1500000 }, { "0 k", "5 k", "10 k", "1,500 k" } },
    { label_number(), 3, { 0.0001, 0.00020000000000000001, 0.00029999999999999997 }, { "0.0001", "0.0002", "0.0003" } },
    { label_number(), 4, { -2.5, 0, 2.5, 5 }, { "-2.5", "0.0", "2.5", "5.0" } },
    { label_scientific(), 3, { 100000, 250000, 12345 }, { "1.00e+05", "2.50e+05", "1.23e+04" } },
    { label_scientific(), 3, { 0.001, 0.002, 0 }, { "1e-03", "2e-03", "0e+00" } },
    { label_scientific(.digits = 2), 2, { 123456, -0.034500000000000003 }, { "1.2e+05", "-3.4e-02" } },
    };
    for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
        char out[5][CY_LABEL_MAX];
        cy_format_labels(&cases[c].f, cases[c].x, cases[c].n, out);
        for (int i = 0; i < cases[c].n; i++) CHECK_STR_EQ(out[i], cases[c].want[i]);
    }
}

static void test_date_breaks(void)
{
    /* pretty() on Date / POSIXct ranges in R 4.6.2 */
    double o[64];
    char lab[64][CY_LABEL_MAX];
    int n = cy_date_breaks(9090, 9091, 0, o, lab, 64); /* one day: widened to five */
    CHECK_EQ_INT(n, 6);
    CHECK_NEAR(o[0], 9088, 0);
    CHECK_STR_EQ(lab[0], "Nov 19");
    n = cy_date_breaks(11544, 126545, 0, o, lab, 64); /* centuries */
    CHECK_EQ_INT(n, 5);
    CHECK_NEAR(o[0], 10957, 0);
    CHECK_STR_EQ(lab[4], "2400");
    n = cy_date_breaks(12189, 12189 + 500, 0, o, lab, 64); /* quarters over a year: with the year */
    CHECK_EQ_INT(n, 7);
    CHECK_STR_EQ(lab[0], "Apr 2003");
    n = cy_date_breaks(12189, 12189 + 365, 0, o, lab, 64);
    CHECK_STR_EQ(lab[0], "Apr");
    n = cy_date_breaks(12189, 12189 + 45, 0, o, lab, 64); /* half months */
    CHECK_EQ_INT(n, 4);
    CHECK_STR_EQ(lab[1], "Jun 01");
    CHECK_STR_EQ(lab[2], "Jun 15");
    n = cy_date_breaks(1709274600, 1709393400, 1, o, lab, 64); /* date-times: 6 hours */
    CHECK_NEAR(o[1] - o[0], 21600, 0);
    CHECK_STR_EQ(lab[1], "Mar 01 12:00");
    /* widths */
    int k;
    char u;
    CHECK(cy_date_width_parse("5 years", &k, &u) && k == 5 && u == 'y');
    CHECK(cy_date_width_parse("1 month", &k, &u) && k == 1 && u == 'M');
    CHECK(cy_date_width_parse("30 mins", &k, &u) && k == 30 && u == 'm');
    CHECK(cy_date_width_parse("week", &k, &u) && k == 1 && u == 'w');
    CHECK(!cy_date_width_parse("2 fortnights", &k, &u));
    n = cy_date_width_breaks(-1787, 17398, 0, "10 years", o, 64); /* from Jan 1 of the first year */
    CHECK_NEAR(o[0], -1826, 0); /* 1965-01-01 */
    CHECK_NEAR(o[1], 1826, 0);  /* 1975-01-01 */
}

TEST_MAIN(TEST_CASE(test_date_breaks),
          TEST_CASE(test_label_formatters),
          TEST_CASE(test_continuous_expansion),
          TEST_CASE(test_size_shape_alpha_scales),
          TEST_CASE(test_colour_scales),
          TEST_CASE(test_extended_breaks),
          TEST_CASE(test_discrete_scale))
