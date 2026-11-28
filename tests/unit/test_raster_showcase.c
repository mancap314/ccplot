/*
 * Integration golden: a hand-built ggplot-style scatter plot made only of
 * Phase 1 raster primitives (fills, strokes, dashes, symbols, text,
 * rotation, clipping).
 * SPDX-License-Identifier: MIT
 */
#include "raster/shapes.h"
#include "raster/stroke.h"
#include "raster/text.h"
#include "test.h"
#include "golden.h"

#include <stdio.h>

/* Deterministic pseudo-random numbers (LCG), so the golden is stable. */
static unsigned int rng_state = 12345u;
static double urand(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (rng_state >> 8) / 16777216.0;
}

static cc_rgba col(const char *spec)
{
    cc_rgba c;
    cc_color_parse(spec, &c);
    return c;
}

static void hline(CcCanvas *cv, double x0, double x1, double y, double w, cc_rgba c)
{
    CcPath p;
    cc_path_init(&p);
    cc_path_move_to(&p, x0, y);
    cc_path_line_to(&p, x1, y);
    cc_stroke_style st = cc_stroke_style_default(w);
    st.cap = CC_CAP_BUTT;
    cc_canvas_stroke_path(cv, &p, &st, c);
    cc_path_free(&p);
}

static void vline(CcCanvas *cv, double x, double y0, double y1, double w, cc_rgba c)
{
    CcPath p;
    cc_path_init(&p);
    cc_path_move_to(&p, x, y0);
    cc_path_line_to(&p, x, y1);
    cc_stroke_style st = cc_stroke_style_default(w);
    st.cap = CC_CAP_BUTT;
    cc_canvas_stroke_path(cv, &p, &st, c);
    cc_path_free(&p);
}

static void test_golden_raster_showcase(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    const int W = 480, H = 330;
    CcCanvas *cv = cc_canvas_new(W, H);
    REQUIRE(cv != NULL);
    cc_canvas_clear(cv, col("white"));

    /* panel */
    const double px0 = 52, py0 = 34, px1 = 385, py1 = 285;
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, px0, py0, px1 - px0, py1 - py0);
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, col("grey92"));

    /* data -> panel mapping: x in [1, 6], y in [10, 35] with 5% expansion */
    const double xmin = 1 - 0.25, xmax = 6 + 0.25, ymin = 10 - 1.25, ymax = 35 + 1.25;
#define MX(v) (px0 + ((v) - xmin) / (xmax - xmin) * (px1 - px0))
#define MY(v) (py1 - ((v) - ymin) / (ymax - ymin) * (py1 - py0))

    /* minor then major grid lines */
    for (double v = 1.5; v < 6; v += 1) vline(cv, MX(v), py0, py1, 0.53, col("white"));
    for (double v = 12.5; v < 35; v += 5) hline(cv, px0, px1, MY(v), 0.53, col("white"));
    for (double v = 1; v <= 6; v += 1) vline(cv, MX(v), py0, py1, 1.07, col("white"));
    for (double v = 10; v <= 35; v += 5) hline(cv, px0, px1, MY(v), 1.07, col("white"));

    cc_canvas_save(cv);
    cc_canvas_clip_rect(cv, px0, py0, px1, py1);

    /* confidence ribbon and fitted line */
    cc_path_reset(&p);
    for (int i = 0; i <= 40; i++) {
        double x = 1 + 5.0 * i / 40, y = 33 - 3.6 * x + 0.12 * x * x + 1.6 + 0.25 * (x - 3.5) * (x - 3.5);
        if (i == 0) cc_path_move_to(&p, MX(x), MY(y));
        else cc_path_line_to(&p, MX(x), MY(y));
    }
    for (int i = 40; i >= 0; i--) {
        double x = 1 + 5.0 * i / 40, y = 33 - 3.6 * x + 0.12 * x * x - 1.6 - 0.25 * (x - 3.5) * (x - 3.5);
        cc_path_line_to(&p, MX(x), MY(y));
    }
    cc_path_close(&p);
    cc_rgba ribbon = col("grey60");
    ribbon.a = 0.4f;
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, ribbon);

    cc_path_reset(&p);
    for (int i = 0; i <= 40; i++) {
        double x = 1 + 5.0 * i / 40, y = 33 - 3.6 * x + 0.12 * x * x;
        if (i == 0) cc_path_move_to(&p, MX(x), MY(y));
        else cc_path_line_to(&p, MX(x), MY(y));
    }
    cc_stroke_style fit = cc_stroke_style_default(2.13);
    cc_canvas_stroke_path(cv, &p, &fit, col("#3366FF")); /* geom_smooth blue */

    /* dashed reference line */
    cc_path_reset(&p);
    cc_path_move_to(&p, px0, MY(20));
    cc_path_line_to(&p, px1, MY(20));
    cc_stroke_style dash = cc_stroke_style_default(1.07);
    dash.cap = CC_CAP_BUTT;
    cc_stroke_set_linetype(&dash, "dashed");
    cc_canvas_stroke_path(cv, &p, &dash, col("grey30"));

    /* points: 3 groups, ggplot hue palette, shape 19, alpha 0.8 */
    const char *groups[3] = { "4", "6", "8" };
    for (int g = 0; g < 3; g++) {
        cc_rgba c = cc_hcl(15 + 120 * g, 100, 65, 0.8);
        for (int i = 0; i < 12; i++) {
            double x = 1.2 + g * 1.6 + urand() * 1.8;
            double y = 33 - 3.6 * x + 0.12 * x * x + (urand() - 0.5) * 6;
            /* ggplot size 2: fontsize = 2 * .pt + 0.5 * .stroke / 2 (pt) -> px */
            double size = (2 * 2.845276 + 0.5 * 3.779528 / 2) * 96.0 / 72.0;
            cc_canvas_point(cv, 19, MX(x), MY(y), size, 0.5 * 3.779528 / 2 * 96.0 / 96.0, c, c);
        }
    }
    cc_canvas_restore(cv);

    /* axes: ticks and labels (grey20 ticks, grey30 labels, 8.8 pt) */
    const double lab = 8.8 * 96 / 72, ttl = 11 * 96 / 72;
    char buf[16];
    for (int v = 1; v <= 6; v++) {
        vline(cv, MX(v), py1, py1 + 3.67, 1.07, col("grey20"));
        snprintf(buf, sizeof buf, "%d", v);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, lab, 0.9, buf, MX(v), py1 + 3.67 + 2.9, 0.5, 1, 0,
                       col("grey30"));
    }
    for (int v = 10; v <= 35; v += 5) {
        hline(cv, px0 - 3.67, px0, MY(v), 1.07, col("grey20"));
        snprintf(buf, sizeof buf, "%d", v);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, lab, 0.9, buf, px0 - 3.67 - 2.9, MY(v), 1, 0.5, 0,
                       col("grey30"));
    }
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, ttl, 0.9, "Weight (1000 lbs)", (px0 + px1) / 2, H - 14, 0.5,
                   0, 0, col("black"));
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, ttl, 0.9, "Miles per gallon", 14, (py0 + py1) / 2, 0.5, 1,
                   90, col("black"));
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, 13.2 * 96 / 72, 0.9, "Fuel economy by weight", px0, 22, 0,
                   0, 0, col("black"));

    /* legend */
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, ttl, 0.9, "cyl", 398, 135, 0, 0, 0, col("black"));
    for (int g = 0; g < 3; g++) {
        double ky = 145 + 23 * g;
        cc_path_reset(&p);
        cc_path_rect(&p, 398, ky, 23, 23);
        cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, col("grey95"));
        cc_rgba c = cc_hcl(15 + 120 * g, 100, 65, 0.8);
        cc_canvas_point(cv, 19, 398 + 11.5, ky + 11.5, (2 * 2.845276 + 0.945) * 96.0 / 72.0, 0.945, c,
                        c);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, lab, 0.9, groups[g], 398 + 23 + 7.3, ky + 11.5, 0,
                       0.5, 0, col("black"));
    }
#undef MX
#undef MY

    CcImage *img = cc_canvas_to_image(cv);
    REQUIRE(img != NULL);
    CHECK_GOLDEN("raster_showcase", img->pixels, img->width, img->height, img->stride);
    cc_image_free(img);
    cc_path_free(&p);
    cc_canvas_free(cv);
    cc_fontset_free(fs);
}

TEST_MAIN(TEST_CASE(test_golden_raster_showcase))
