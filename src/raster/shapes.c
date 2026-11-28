/* SPDX-License-Identifier: MIT */
#include "raster/shapes.h"
#include "raster/stroke.h"

/*
 * Symbol geometry follows the R graphics engine's conventions. The basic
 * radius is 0.375 x the symbol size. Squares, diamonds and triangles are
 * scaled to have the same area as the circle where R does so (the constants
 * below), and triangles point up on screen.
 */
#define RADIUS 0.375
#define SMALL 0.25
#define SQRC 0.88622692545275801364 /* sqrt(pi / 4)                 */
#define DMDC 1.25331413731550025119 /* sqrt(pi / 4) * sqrt(2)       */
#define TRC0 1.55512030155621416073 /* sqrt(4 * pi / (3 * sqrt(3))) */
#define TRC1 1.34677368708859836060 /* TRC0 * sqrt(3) / 2           */
#define TRC2 0.77756015077810708036 /* TRC0 / 2                     */
#define SQRT2 1.41421356237309504880

typedef struct {
    CcPath outline; /* closed shapes: filled and/or stroked */
    CcPath lines;   /* open strokes: stroked only */
} symbol_paths;

static void square(CcPath *p, double x, double y, double h)
{
    cc_path_rect(p, x - h, y - h, 2 * h, 2 * h);
}

static void diamond(CcPath *p, double x, double y, double h)
{
    cc_pt d[4] = { { x - h, y }, { x, y - h }, { x + h, y }, { x, y + h } };
    cc_path_polygon(p, d, 4);
}

/* Triangle with circumradius-style parameters from the R engine. `up` = 1
 * points up on screen (y decreases upwards). */
static void triangle(CcPath *p, double x, double y, double base, int up)
{
    double r = TRC0 * base, yc = TRC2 * base, xc = TRC1 * base;
    double s = up ? 1.0 : -1.0;
    cc_pt t[3] = { { x, y - s * r }, { x + xc, y + s * yc }, { x - xc, y + s * yc } };
    cc_path_polygon(p, t, 3);
}

static void segment(CcPath *p, double x0, double y0, double x1, double y1)
{
    cc_path_move_to(p, x0, y0);
    cc_path_line_to(p, x1, y1);
}

static void plus(CcPath *p, double x, double y, double h)
{
    segment(p, x - h, y, x + h, y);
    segment(p, x, y - h, x, y + h);
}

static void times(CcPath *p, double x, double y, double h)
{
    segment(p, x - h, y - h, x + h, y + h);
    segment(p, x - h, y + h, x + h, y - h);
}

int cc_canvas_point(CcCanvas *cv, int pch, double x, double y, double size, double lwd,
                    cc_rgba col, cc_rgba fill)
{
    if (pch < 0 || pch > 25 || !(size > 0)) return -1;
    symbol_paths sp;
    cc_path_init(&sp.outline);
    cc_path_init(&sp.lines);
    CcPath *o = &sp.outline, *l = &sp.lines;
    const double R = RADIUS * size;

    /* how to paint the outline path */
    enum { STROKE, FILL_COL, FILL_COL_BORDER, FILL_BG_BORDER } mode = STROKE;

    switch (pch) {
    case 0: square(o, x, y, R); break;
    case 1: cc_path_circle(o, x, y, R); break;
    case 2: triangle(o, x, y, R, 1); break;
    case 3: plus(l, x, y, SQRT2 * R); break;
    case 4: times(l, x, y, R); break;
    case 5: diamond(o, x, y, SQRT2 * R); break;
    case 6: triangle(o, x, y, R, 0); break;
    case 7: square(o, x, y, R); times(l, x, y, R); break;
    case 8: times(l, x, y, R); plus(l, x, y, SQRT2 * R); break;
    case 9: diamond(o, x, y, SQRT2 * R); plus(l, x, y, SQRT2 * R); break;
    case 10: cc_path_circle(o, x, y, R); plus(l, x, y, R); break;
    case 11: { /* two superimposed triangles (star of David) */
        double r = TRC0 * R, yc = 0.5 * (TRC2 * R + r), xc = TRC1 * R;
        cc_pt t1[3] = { { x, y + r }, { x + xc, y - yc }, { x - xc, y - yc } };
        cc_pt t2[3] = { { x, y - r }, { x + xc, y + yc }, { x - xc, y + yc } };
        cc_path_polygon(o, t1, 3);
        cc_path_polygon(o, t2, 3);
        break;
    }
    case 12: square(o, x, y, R); plus(l, x, y, R); break;
    case 13: cc_path_circle(o, x, y, R); times(l, x, y, R); break;
    case 14: { /* square with an inscribed point-up triangle */
        square(o, x, y, R);
        cc_pt t[3] = { { x, y - R }, { x + R, y + R }, { x - R, y + R } };
        cc_path_polygon(o, t, 3);
        break;
    }
    case 15: square(o, x, y, R); mode = FILL_COL; break;
    case 16: cc_path_circle(o, x, y, R); mode = FILL_COL; break;
    case 17: triangle(o, x, y, R, 1); mode = FILL_COL; break;
    case 18: diamond(o, x, y, R); mode = FILL_COL; break;
    case 19: cc_path_circle(o, x, y, R); mode = FILL_COL_BORDER; break;
    case 20: cc_path_circle(o, x, y, SMALL * size); mode = FILL_COL_BORDER; break;
    case 21: cc_path_circle(o, x, y, R); mode = FILL_BG_BORDER; break;
    case 22: square(o, x, y, SQRC * R); mode = FILL_BG_BORDER; break;
    case 23: diamond(o, x, y, DMDC * R); mode = FILL_BG_BORDER; break;
    case 24: triangle(o, x, y, R, 1); mode = FILL_BG_BORDER; break;
    case 25: triangle(o, x, y, R, 0); mode = FILL_BG_BORDER; break;
    }

    /* grid's default line style for symbols: butt ends, round joins */
    cc_stroke_style st = cc_stroke_style_default(lwd);
    st.cap = CC_CAP_BUTT;
    st.join = CC_JOIN_ROUND;

    switch (mode) {
    case STROKE:
        break;
    case FILL_COL:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, col);
        break;
    case FILL_COL_BORDER:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, col);
        break;
    case FILL_BG_BORDER:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, fill);
        break;
    }
    if (mode != FILL_COL && lwd > 0) cc_canvas_stroke_path(cv, o, &st, col);
    if (lwd > 0) cc_canvas_stroke_path(cv, l, &st, col);

    cc_path_free(o);
    cc_path_free(l);
    return 0;
}
