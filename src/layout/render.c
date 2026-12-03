/* SPDX-License-Identifier: MIT */
#include "layout/panel3d.h"
#include "layout/render.h"
#include "runtime/thread.h"
#include "draw/dlist.h"
#include "geom/geom.h"
#include "grammar/build.h"
#include "layout/gtable.h"
#include "layout/legend.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Everything resolved from the theme for one render. */
typedef struct {
    cy_text_el title, subtitle, caption, tag, axis_title_x, axis_title_y, axis_text_x, axis_text_y;
    /* secondary axes: axis.text.x.top, axis.text.y.right, axis.title.x.top,
     * axis.title.y.right, derived from the bottom and left elements */
    cy_text_el axis_text_x_top, axis_text_y_right, axis_title_x_top, axis_title_y_right;
    cy_line_el ticks_x, ticks_y, axis_line_x, axis_line_y;
    cy_line_el grid_major_x, grid_major_y, grid_minor_x, grid_minor_y;
    cy_rect_el plot_bg, panel_bg, panel_border, strip_bg;
    cy_text_el strip_text_x, strip_text_y;
    double tick_len; /* points; 0 when the ticks are blank */
} resolved_theme;

static void resolve(const cy_theme *t, resolved_theme *r)
{
    r->title = cy_theme_text(t, CY_EL_PLOT_TITLE);
    r->subtitle = cy_theme_text(t, CY_EL_PLOT_SUBTITLE);
    r->caption = cy_theme_text(t, CY_EL_PLOT_CAPTION);
    r->tag = cy_theme_text(t, CY_EL_PLOT_TAG);
    r->axis_title_x = cy_theme_text(t, CY_EL_AXIS_TITLE_X);
    r->axis_title_y = cy_theme_text(t, CY_EL_AXIS_TITLE_Y);
    r->axis_text_x = cy_theme_text(t, CY_EL_AXIS_TEXT_X);
    r->axis_text_y = cy_theme_text(t, CY_EL_AXIS_TEXT_Y);
    r->ticks_x = cy_theme_line(t, CY_EL_AXIS_TICKS_X);
    r->ticks_y = cy_theme_line(t, CY_EL_AXIS_TICKS_Y);
    r->axis_line_x = cy_theme_line(t, CY_EL_AXIS_LINE_X);
    r->axis_line_y = cy_theme_line(t, CY_EL_AXIS_LINE_Y);
    r->grid_major_x = cy_theme_line(t, CY_EL_PANEL_GRID_MAJOR_X);
    r->grid_major_y = cy_theme_line(t, CY_EL_PANEL_GRID_MAJOR_Y);
    r->grid_minor_x = cy_theme_line(t, CY_EL_PANEL_GRID_MINOR_X);
    r->grid_minor_y = cy_theme_line(t, CY_EL_PANEL_GRID_MINOR_Y);
    r->plot_bg = cy_theme_rect(t, CY_EL_PLOT_BACKGROUND);
    r->panel_bg = cy_theme_rect(t, CY_EL_PANEL_BACKGROUND);
    r->panel_border = cy_theme_rect(t, CY_EL_PANEL_BORDER);
    r->strip_bg = cy_theme_rect(t, CY_EL_STRIP_BACKGROUND);
    r->strip_text_x = cy_theme_text(t, CY_EL_STRIP_TEXT_X);
    r->strip_text_y = cy_theme_text(t, CY_EL_STRIP_TEXT_Y);
    r->tick_len = t->axis_ticks_length;
    /* the top and right elements of ggplot2's themes mirror the bottom and
     * left ones: the justification towards the panel flipped, the margins
     * swapped, the right title turned the other way */
    r->axis_text_x_top = r->axis_text_x;
    r->axis_text_x_top.vjust = 1 - r->axis_text_x.vjust;
    r->axis_text_x_top.margin[0] = r->axis_text_x.margin[2], r->axis_text_x_top.margin[2] = r->axis_text_x.margin[0];
    r->axis_title_x_top = r->axis_title_x;
    r->axis_title_x_top.vjust = 1 - r->axis_title_x.vjust;
    r->axis_title_x_top.margin[0] = r->axis_title_x.margin[2], r->axis_title_x_top.margin[2] = r->axis_title_x.margin[0];
    r->axis_text_y_right = r->axis_text_y;
    r->axis_text_y_right.hjust = 1 - r->axis_text_y.hjust;
    r->axis_text_y_right.margin[1] = r->axis_text_y.margin[3], r->axis_text_y_right.margin[3] = r->axis_text_y.margin[1];
    r->axis_title_y_right = r->axis_title_y;
    r->axis_title_y_right.angle = -r->axis_title_y.angle;
    r->axis_title_y_right.margin[1] = r->axis_title_y.margin[3], r->axis_title_y_right.margin[3] = r->axis_title_y.margin[1];
}

/* ggplot2's label_angle_heuristic(): justification so that rotated labels
 * end at their tick. side: 0 bottom, 1 left. */
static void angle_heuristic(cy_text_el *el, double angle, int side)
{
    double rad = angle * 3.14159265358979323846 / 180;
    double c = cos(rad), s = sin(rad);
    c = fabs(c) < 5e-4 ? 0 : (c > 0 ? 1 : -1); /* sign(round(cos, 3)) */
    s = fabs(s) < 5e-4 ? 0 : (s > 0 ? 1 : -1);
    if (side == 0) { /* bottom */
        el->hjust = (1 + s) / 2;
        el->vjust = (1 + c) / 2;
    } else { /* left */
        el->hjust = (1 + c) / 2;
        el->vjust = (1 - s) / 2;
    }
    el->angle = angle;
}

static int ndodge(const CyGuideAxis *g)
{
    int n = g->set_ && g->n_dodge == g->n_dodge ? (int)g->n_dodge : 1;
    return n < 1 ? 1 : n > 8 ? 8 : n;
}

/* ggplot2's axis_label_priority(): first, last, then recursive midpoints. */
static void priority_between(int x, int y, int *out, int *k)
{
    int n = y - x + 1;
    if (n <= 2) return;
    int mid = x - 1 + (n + 1) / 2;
    out[(*k)++] = mid;
    priority_between(x, mid, out, k);
    priority_between(mid, y, out, k);
}

/* keep[i]: label i survives check.overlap (extent lo..hi along the axis,
 * compared only with labels of the same dodge row). */
static void check_overlap(const double *lo, const double *hi, int n, int nd, int *keep)
{
    int order[4 * CY_MAX_BREAKS], k = 0;
    for (int i = 0; i < n; i++) keep[i] = 0;
    if (n <= 0) return;
    order[k++] = 1;
    if (n > 1) order[k++] = n;
    priority_between(1, n, order, &k);
    for (int j = 0; j < k; j++) {
        int i = order[j] - 1, ok = 1;
        if (keep[i]) continue;
        for (int m = 0; m < n && ok; m++)
            if (keep[m] && m % nd == i % nd && lo[i] < hi[m] && lo[m] < hi[i]) ok = 0;
        keep[i] = ok;
    }
}

/* Height of the bottom (top) axis: ticks + n_dodge rows of the tallest
 * label. */
static double x_axis_height_el(cy_fontset *fs, const resolved_theme *r, const cy_text_el *te, const cy_breaks *b,
                               double pt, int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cy_size s = cy_text_cell(fs, te, b->label[i], pt);
        if (s.h > lab) lab = s.h;
    }
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Width of the right axis: ticks + n_dodge columns of the widest label. */
static double y_axis_width_el(cy_fontset *fs, const resolved_theme *r, const cy_text_el *te, const cy_breaks *b,
                              double pt, int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cy_size s = cy_text_cell(fs, te, b->label[i], pt);
        if (s.w > lab) lab = s.w;
    }
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Height of the bottom axis: ticks + n_dodge rows of the tallest label. */
static double x_axis_height(cy_fontset *fs, const resolved_theme *r, const cy_breaks *b, double pt,
                            int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cy_size s = cy_text_cell(fs, &r->axis_text_x, b->label[i], pt);
        if (s.h > lab) lab = s.h;
    }
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Width of the left axis: ticks + n_dodge columns of the widest label. */
static double y_axis_width(cy_fontset *fs, const resolved_theme *r, const cy_breaks *b, double pt,
                           int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cy_size s = cy_text_cell(fs, &r->axis_text_y, b->label[i], pt);
        if (s.w > lab) lab = s.w;
    }
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Bottom axis: ticks down from the panel, labels in rows below them; or,
 * with `top`, ticks up from area.y1 and labels above them. */
static void draw_x_axis_side(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *b,
                             cy_box area, double pt, double lw, int nd, int overlap, int top)
{
    const cy_text_el *te = top ? &r->axis_text_x_top : &r->axis_text_x;
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    double row_h = (area.y1 - area.y0 - tick) / nd;
    double hn, vn, lo[CY_MAX_BREAKS], hi[CY_MAX_BREAKS];
    int keep[CY_MAX_BREAKS];
    cy_rotate_just(te->angle, te->hjust, te->vjust, &hn, &vn);
    for (int i = 0; i < b->n; i++) {
        double x = cy_map_x(c, b->pos[i]);
        cy_size s = cy_text_cell(c->fs, te, b->label[i], pt);
        lo[i] = x - hn * s.w;
        hi[i] = lo[i] + s.w;
        keep[i] = 1;
    }
    if (overlap) check_overlap(lo, hi, b->n, nd, keep);
    for (int i = 0; i < b->n; i++) {
        double x = cy_map_x(c, b->pos[i]);
        if (top) cy_draw_line_el(c->cv, &r->ticks_x, lw, x, area.y1, x, area.y1 - tick);
        else cy_draw_line_el(c->cv, &r->ticks_x, lw, x, area.y0, x, area.y0 + tick);
        if (!keep[i]) continue;
        cy_box cell;
        if (top) {
            double bottom = area.y1 - tick - (i % nd) * row_h;
            cell = (cy_box){ lo[i], bottom - row_h, hi[i], bottom };
        } else {
            double t0 = area.y0 + tick + (i % nd) * row_h;
            cell = (cy_box){ lo[i], t0, hi[i], t0 + row_h };
        }
        cy_text_in_cell(c->cv, c->fs, te, b->label[i], pt, cell);
    }
}

static void draw_x_axis(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *b,
                        cy_box area, double pt, double lw, int nd, int overlap)
{
    draw_x_axis_side(c, r, b, area, pt, lw, nd, overlap, 0);
}

/* Left axis: ticks left of the panel, labels in columns before them; or,
 * with `right`, ticks and labels to the right of area.x0. */
static void draw_y_axis_side(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *b,
                             cy_box area, double pt, double lw, int nd, int overlap, int right)
{
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    double col_w = (area.x1 - area.x0 - tick) / nd;
    double hn, vn, lo[CY_MAX_BREAKS], hi[CY_MAX_BREAKS];
    int keep[CY_MAX_BREAKS];
    cy_rotate_just(r->axis_text_y.angle, r->axis_text_y.hjust, r->axis_text_y.vjust, &hn, &vn);
    for (int i = 0; i < b->n; i++) {
        double y = cy_map_y(c, b->pos[i]);
        cy_size s = cy_text_cell(c->fs, &r->axis_text_y, b->label[i], pt);
        lo[i] = y - (1 - vn) * s.h;
        hi[i] = lo[i] + s.h;
        keep[i] = 1;
    }
    if (overlap) check_overlap(lo, hi, b->n, nd, keep);
    for (int i = 0; i < b->n; i++) {
        double y = cy_map_y(c, b->pos[i]);
        if (right) cy_draw_line_el(c->cv, &r->ticks_y, lw, area.x0, y, area.x0 + tick, y);
        else cy_draw_line_el(c->cv, &r->ticks_y, lw, area.x1 - tick, y, area.x1, y);
        if (!keep[i]) continue;
        cy_box cell;
        if (right) {
            double left = area.x0 + tick + (i % nd) * col_w;
            cell = (cy_box){ left, lo[i], left + col_w, hi[i] };
        } else {
            double rx = area.x1 - tick - (i % nd) * col_w;
            cell = (cy_box){ rx - col_w, lo[i], rx, hi[i] };
        }
        cy_text_in_cell(c->cv, c->fs, &r->axis_text_y, b->label[i], pt, cell);
    }
}

static void draw_y_axis(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *b,
                        cy_box area, double pt, double lw, int nd, int overlap)
{
    draw_y_axis_side(c, r, b, area, pt, lw, nd, overlap, 0);
}

static void draw_grid(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *xb,
                      const cy_breaks *yb, double lw)
{
    /* order as in ggplot2's guide_grid: minor y, minor x, major y, major x */
    for (int i = 0; i < yb->nminor; i++) {
        double y = cy_map_y(c, yb->minor[i]);
        cy_draw_line_el(c->cv, &r->grid_minor_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < xb->nminor; i++) {
        double x = cy_map_x(c, xb->minor[i]);
        cy_draw_line_el(c->cv, &r->grid_minor_x, lw, x, c->py0, x, c->py1);
    }
    for (int i = 0; i < yb->n; i++) {
        double y = cy_map_y(c, yb->pos[i]);
        cy_draw_line_el(c->cv, &r->grid_major_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < xb->n; i++) {
        double x = cy_map_x(c, xb->pos[i]);
        cy_draw_line_el(c->cv, &r->grid_major_x, lw, x, c->py0, x, c->py1);
    }
}

/* A polyline in a line element's style. */
static void draw_line_el_poly(CyCanvas *cv, const cy_line_el *el, double lw, const double *x, const double *y,
                              int n)
{
    if (el->blank || el->colour.a <= 0) return;
    cy_stroke_style st = cy_stroke_style_default(el->linewidth * lw);
    st.cap = el->lineend == 1 ? CY_CAP_ROUND : el->lineend == 2 ? CY_CAP_SQUARE : CY_CAP_BUTT;
    if (cy_stroke_set_linetype(&st, el->linetype) == 1) return;
    CyPath p;
    cy_path_init(&p);
    for (int i = 0; i < n; i++) {
        if (i == 0) cy_path_move_to(&p, x[i], y[i]);
        else cy_path_line_to(&p, x[i], y[i]);
    }
    cy_canvas_stroke_path(cv, &p, &st, el->colour);
    cy_path_free(&p);
}

/* CoordPolar$render_bg(): spokes at the theta breaks (major, then minor)
 * from the centre to radius 0.45, circles at the r breaks and at 0.45. */
static void draw_polar_grid(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *tb,
                            const cy_breaks *rb, double lw)
{
    int tx = c->polar == 1;
    const cy_line_el *maj_t = tx ? &r->grid_major_x : &r->grid_major_y;
    const cy_line_el *min_t = tx ? &r->grid_minor_x : &r->grid_minor_y;
    const cy_line_el *maj_r = tx ? &r->grid_major_y : &r->grid_major_x;
    double w = c->px1 - c->px0, h = c->py1 - c->py0, cx = c->px0 + 0.5 * w, cy = c->py1 - 0.5 * h;
    for (int i = 0; i < tb->n; i++) {
        double th = cy_polar_theta(c, tb->pos[i]);
        cy_draw_line_el(c->cv, maj_t, lw, cx, cy, cx + 0.45 * sin(th) * w, cy - 0.45 * cos(th) * h);
    }
    for (int i = 0; i < tb->nminor; i++) {
        double th = cy_polar_theta(c, tb->minor[i]);
        cy_draw_line_el(c->cv, min_t, lw, cx, cy, cx + 0.45 * sin(th) * w, cy - 0.45 * cos(th) * h);
    }
    enum { NFINE = 100 };
    double xs[NFINE], ys[NFINE];
    for (int i = 0; i <= rb->n; i++) {
        double rr = i < rb->n ? cy_polar_r(c, rb->pos[i]) : 0.45;
        if (!(rr == rr)) continue;
        for (int k = 0; k < NFINE; k++) {
            double th = 2 * 3.14159265358979323846 * k / (NFINE - 1);
            xs[k] = cx + rr * sin(th) * w;
            ys[k] = cy - rr * cos(th) * h;
        }
        draw_line_el_poly(c->cv, maj_r, lw, xs, ys, NFINE);
    }
}

/* CoordPolar$render_fg(): theta labels (axis.text.x) centred at radius
 * 0.45; when the first and last break meet, one "first/last" label. */
static void draw_polar_labels(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *tb, double pt)
{
    const cy_text_el *el = &r->axis_text_x;
    if (el->blank || tb->n == 0) return;
    double th[CY_MAX_BREAKS];
    char lab[CY_MAX_BREAKS][2 * CY_LABEL_MAX + 2];
    int n = 0;
    for (int i = 0; i < tb->n; i++) {
        double t = cy_polar_theta(c, tb->pos[i]);
        if (!(t == t)) continue;
        th[n] = t;
        snprintf(lab[n], sizeof lab[n], "%s", tb->label[i]);
        n++;
    }
    int first = 0;
    if (n > 0) {
        double apart = fmod(th[n - 1] - th[0], 2 * 3.14159265358979323846);
        if (apart < 0) apart += 2 * 3.14159265358979323846;
        if (apart < 0.05) {
            char both[2 * CY_LABEL_MAX + 2];
            snprintf(both, sizeof both, "%.*s/%.*s", CY_LABEL_MAX, lab[0], CY_LABEL_MAX, lab[n - 1]);
            memcpy(lab[n - 1], both, sizeof both);
            first = 1;
        }
    }
    double w = c->px1 - c->px0, h = c->py1 - c->py0;
    for (int i = first; i < n; i++) {
        double x = c->px0 + (0.45 * sin(th[i]) + 0.5) * w, y = c->py1 - (0.45 * cos(th[i]) + 0.5) * h;
        cy_canvas_text(c->cv, c->fs, el->face, el->size * pt, el->lineheight, lab[i], x, y, 0.5, 0.5, el->angle,
                       el->colour);
    }
}

/* ggplot2's polar_bbox(): the part of the unit square the arc needs
 * (radius 0.5 and the inner radius, 0.05 margins). */
static void polar_bbox(const double arc_in[2], const double inner[2], double bx[2], double by[2])
{
    const double PI = 3.14159265358979323846;
    bx[0] = by[0] = 0, bx[1] = by[1] = 1;
    if (fabs(arc_in[1] - arc_in[0]) >= 2 * PI) return;
    double arc[2] = { fmin(arc_in[0], arc_in[1]), fmax(arc_in[0], arc_in[1]) };
    double ir = fmin(inner[0], inner[1]);
    double xmax[2], ymax[2], xmin[2], ymin[2];
    for (int k = 0; k < 2; k++) {
        xmax[k] = 0.5 * sin(arc[k]) + 0.5, ymax[k] = 0.5 * cos(arc[k]) + 0.5;
        xmin[k] = ir * sin(arc[k]) + 0.5, ymin[k] = ir * cos(arc[k]) + 0.5;
    }
    double margin[4] = { fmax(ymin[0], ymin[1]) + 0.05, fmax(xmin[0], xmin[1]) + 0.05,
                         fmin(ymin[0], ymin[1]) - 0.05, fmin(xmin[0], xmin[1]) - 0.05 };
    double alt[4] = { fmax(fmax(ymax[0], ymax[1]), margin[0]), fmax(fmax(xmax[0], xmax[1]), margin[1]),
                      fmin(fmin(ymax[0], ymax[1]), margin[2]), fmin(fmin(xmax[0], xmax[1]), margin[3]) };
    const double full[4] = { 1, 1, 0, 0 };
    double bounds[4];
    for (int k = 0; k < 4; k++) bounds[k] = cy_in_arc(k * 0.5 * PI, arc) ? full[k] : alt[k];
    bx[0] = bounds[3], bx[1] = bounds[1];
    by[0] = bounds[2], by[1] = bounds[0];
}

/* A data path in the plot frame (x, y), munched, in a line element's style */
static void radial_line(const cy_draw_ctx *c, const cy_line_el *el, double lw, double x0, double y0, double x1,
                        double y1)
{
    if (el->blank || el->colour.a <= 0) return;
    cy_dline dl = { 0 };
    cy_dline_add(c, &dl, x0, y0);
    cy_dline_add(c, &dl, x1, y1);
    draw_line_el_poly(c->cv, el, lw, dl.x, dl.y, dl.n);
    cy_dline_free(&dl);
}

/* guide_grid(square = FALSE): the background as the munched sector, then
 * the grid lines across the full other range: minor y, minor x, major y,
 * major x (elements by aesthetic) */
static void draw_radial_grid(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *xb,
                             const cy_breaks *yb, double lw)
{
    const cy_rect_el *bg = &r->panel_bg;
    if (!bg->blank) {
        cy_dline dl = { 0 };
        cy_dline_add(c, &dl, INFINITY, INFINITY);
        cy_dline_add(c, &dl, INFINITY, -INFINITY);
        cy_dline_add(c, &dl, -INFINITY, -INFINITY);
        cy_dline_add(c, &dl, -INFINITY, INFINITY);
        cy_dline_close(c, &dl);
        CyPath p;
        cy_path_init(&p);
        cy_dline_to_path(&dl, &p);
        cy_path_close(&p);
        if (bg->fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, bg->fill);
        if (bg->colour.a > 0 && bg->linewidth > 0) {
            cy_stroke_style st = cy_stroke_style_default(bg->linewidth * lw);
            if (cy_stroke_set_linetype(&st, bg->linetype) != 1) cy_canvas_stroke_path(c->cv, &p, &st, bg->colour);
        }
        cy_path_free(&p);
        cy_dline_free(&dl);
    }
    for (int i = 0; i < yb->nminor; i++) radial_line(c, &r->grid_minor_y, lw, -INFINITY, yb->minor[i], INFINITY, yb->minor[i]);
    for (int i = 0; i < xb->nminor; i++) radial_line(c, &r->grid_minor_x, lw, xb->minor[i], -INFINITY, xb->minor[i], INFINITY);
    for (int i = 0; i < yb->n; i++) radial_line(c, &r->grid_major_y, lw, -INFINITY, yb->pos[i], INFINITY, yb->pos[i]);
    for (int i = 0; i < xb->n; i++) radial_line(c, &r->grid_major_x, lw, xb->pos[i], -INFINITY, xb->pos[i], INFINITY);
}

/* guide_axis_theta() at the outer circle: the axis line, ticks outwards,
 * labels beyond them justified away from the centre ("first/last" where
 * the ends meet). Elements: axis.line.x, axis.ticks.x, axis.text.x. */
static void draw_theta_axis(const cy_draw_ctx *c, const resolved_theme *r, const cy_breaks *tb, double pt,
                            double lw, int rev_r)
{
    double rinf = rev_r ? -INFINITY : INFINITY;
    int tx = c->polar == 1;
    if (!r->axis_line_x.blank) {
        if (tx) radial_line(c, &r->axis_line_x, lw, -INFINITY, rinf, INFINITY, rinf);
        else radial_line(c, &r->axis_line_x, lw, rinf, -INFINITY, rinf, INFINITY);
    }
    double th[CY_MAX_BREAKS], kx[CY_MAX_BREAKS], ky[CY_MAX_BREAKS];
    char lab[CY_MAX_BREAKS][2 * CY_LABEL_MAX + 2];
    int n = 0;
    for (int i = 0; i < tb->n; i++) {
        double t = cy_polar_theta(c, tb->pos[i]);
        if (!(t == t)) continue;
        th[n] = t;
        cy_map_xy(c, tx ? tb->pos[i] : rinf, tx ? rinf : tb->pos[i], &kx[n], &ky[n]);
        snprintf(lab[n], sizeof lab[n], "%s", tb->label[i]);
        n++;
    }
    int first = 0;
    if (n > 1) {
        double apart = fmod(th[n - 1] - th[0], 2 * 3.14159265358979323846);
        if (apart < 0) apart += 2 * 3.14159265358979323846;
        if (apart < 0.05) {
            char both[2 * CY_LABEL_MAX + 2];
            snprintf(both, sizeof both, "%.*s/%.*s", CY_LABEL_MAX, lab[0], CY_LABEL_MAX, lab[n - 1]);
            memcpy(lab[n - 1], both, sizeof both);
            first = 1;
        }
    }
    double len = r->tick_len * pt;
    for (int i = first; i < n; i++)
        if (len > 0)
            cy_draw_line_el(c->cv, &r->ticks_x, lw, kx[i], ky[i], kx[i] + sin(th[i]) * len, ky[i] - cos(th[i]) * len);
    const cy_text_el *el = &r->axis_text_x;
    if (el->blank) return;
    double m = 0;
    for (int k = 0; k < 4; k++) m = fmax(m, el->margin[k]);
    double off = fmax(0, r->tick_len) * pt + m * pt;
    double rad = el->angle * 3.14159265358979323846 / 180;
    for (int i = first; i < n; i++) {
        double hj = 0.5 - sin(th[i] + rad) / 2, vj = 0.5 - cos(th[i] + rad) / 2;
        cy_canvas_text(c->cv, c->fs, el->face, el->size * pt, el->lineheight, lab[i], kx[i] + sin(th[i]) * off,
                       ky[i] - cos(th[i]) * off, hj, vj, el->angle, el->colour);
    }
}

/* axis.text.r of theme_grey(): axis.text.y centred, 0.8 * half_line / 2
 * margins left and right */
static cy_text_el r_axis_text(const cy_theme *th, const resolved_theme *r)
{
    cy_text_el e = r->axis_text_y;
    e.hjust = 0.5;
    e.margin[0] = e.margin[2] = 0;
    e.margin[1] = e.margin[3] = 0.8 * th->base_size / 2 / 2;
    return e;
}

/* A linear axis context: device y of r value v is cy - r(v) * vh, r(v)
 * the radius (coord_radial's r_rescale()). */
static cy_draw_ctx r_axis_ctx(const cy_draw_ctx *c, const double *rg, double cy, double vh)
{
    cy_draw_ctx a = *c;
    a.polar = 0;
    a.tx = a.ty = 0;
    a.py0 = cy - vh / 2, a.py1 = cy + vh / 2;
    double g0 = rg[0], g1 = rg[1], r0 = c->rr[0], r1 = c->rr[1];
    if (!(fabs(g1 - g0) > 0) || r1 == r0) g1 = g0 + 1;
    double k = (g1 - g0) / (r1 - r0); /* data units per radius unit */
    a.yr[0] = g0 - (0.5 + r0) * k, a.yr[1] = g0 + (0.5 - r0) * k;
    return a;
}

/* One strip: background and label (strip.text.x on top, .y on the right). */
static void draw_strip(CyCanvas *cv, cy_fontset *fs, const cy_rect_el *bg, const cy_text_el *el,
                       const char *label, double pt, double lw, cy_box box)
{
    cy_draw_rect_el(cv, bg, lw, box);
    cy_text_in_cell(cv, fs, el, label, pt, box);
}

/* Which axes a panel draws (ggplot2's facet axis rules). */
static void panel_axes(const cy_plot_impl *p, const cy_built *b, int q, int *ax, int *ay)
{
    const cy_facet_layout *f = &b->facet;
    if (p->facet.type == CY_FACET_GRID) {
        *ax = f->row[q] == f->nrow - 1;
        *ay = f->col[q] == 0;
    } else if (p->facet.type == CY_FACET_WRAP) {
        int below = 0;
        for (int o = 0; o < b->npanels; o++) below |= f->row[o] == f->row[q] + 1 && f->col[o] == f->col[q];
        *ax = p->facet.free_x || !below;
        *ay = p->facet.free_y || f->col[q] == 0;
    } else {
        *ax = *ay = 1;
    }
}

int cy_plot_record(const cy_plot_impl *p, double dpi, cy_fontset *fs, cy_dlist *dl, char *err,
                   size_t errsz)
{
    /* the render's threads: started on first use, gone with the render */
    cy_pool *pool = cy_pool_new(p->threads);
    int rc = cy_plot_record_pool(p, dpi, fs, dl, pool, err, errsz);
    cy_pool_free(pool);
    return rc;
}

int cy_plot_record_pool(const cy_plot_impl *p, double dpi, cy_fontset *fs, cy_dlist *dl, cy_pool *pool,
                        char *err, size_t errsz)
{
    int width = dl->width, height = dl->height;
    if (width < 1 || height < 1 || width > 16384 || height > 16384) {
        snprintf(err, errsz, "render(): invalid size %dx%d", width, height);
        return -1;
    }
    if (!(dpi > 0)) dpi = 96;
    cy_built b;
    if (cy_build_pool(p, pool, &b, err, errsz)) return -1;
    CyCanvas *cv = cy_canvas_new_recorder(dl);
    int rc = -1;
    if (!cv) {
        snprintf(err, errsz, "render(): out of memory");
        goto done;
    }
    const cy_theme *th = &p->theme;
    resolved_theme r;
    resolve(th, &r);
    /* coord_flip(): the bottom axis shows the y scale and the left one x;
     * guides follow their aesthetic, theme elements their position */
    int flip = p->flip;
    const CyGuideAxis *gx = flip ? &p->guide_y : &p->guide_x, *gy = flip ? &p->guide_x : &p->guide_y;
    if (gx->set_ && gx->angle == gx->angle) angle_heuristic(&r.axis_text_x, gx->angle, 0);
    if (gy->set_ && gy->angle == gy->angle) angle_heuristic(&r.axis_text_y, gy->angle, 1);
    int ndx = ndodge(gx), ndy = ndodge(gy);
    const double pt = dpi / 72.0;         /* px per point */
    const double lw = CY_PT * dpi / 96.0; /* px per linewidth unit (mm) */
    const cy_facet_layout *fl = &b.facet;
    int nr = fl->nrow > 0 ? fl->nrow : 1, nc = fl->ncol > 0 ? fl->ncol : 1, np = b.npanels;

    /* labels */
    const char *title = p->title && *p->title ? p->title : NULL;
    const char *subtitle = p->subtitle && *p->subtitle ? p->subtitle : NULL;
    const char *caption = p->caption && *p->caption ? p->caption : NULL;
    const char *tag = p->tag && *p->tag ? p->tag : NULL;
    /* a scale's name wins over labs(), which wins over the mapping */
    const char *xt = p->scale_name[0] ? p->scale_name[0] : p->aes_label[CY_A_X] ? p->aes_label[CY_A_X] : b.title[CY_A_X];
    const char *yt = p->scale_name[1] ? p->scale_name[1] : p->aes_label[CY_A_Y] ? p->aes_label[CY_A_Y] : b.title[CY_A_Y];
    int polar = p->polar;
    if (flip || polar == 2) { /* titles of the bottom (xt) and left (yt) axes */
        const char *t = xt;
        xt = yt, yt = t;
    }
    /* coord_3d(): the axes and their titles are inside the panel */
    const char *title3[3] = { xt, yt, p->scale_name[2] ? p->scale_name[2] : p->aes_label[CY_A_Z] ? p->aes_label[CY_A_Z]
                                                                                           : b.title[CY_A_Z] };
    if (p->c3d) xt = yt = NULL;
    /* per panel: breaks and range of the bottom (h) and left (v) axes */
    const cy_breaks *hb[CY_FACET_MAX_PANELS], *vb[CY_FACET_MAX_PANELS];
    const double *hrange[CY_FACET_MAX_PANELS], *vrange[CY_FACET_MAX_PANELS];
    for (int q = 0; q < b.npanels; q++) {
        int sx = b.xslot[q], sy = b.yslot[q];
        hb[q] = flip ? &b.yb[sy] : &b.xb[sx], vb[q] = flip ? &b.xb[sx] : &b.yb[sy];
        hrange[q] = flip ? b.yr[sy] : b.xr[sx], vrange[q] = flip ? b.xr[sx] : b.yr[sy];
    }
    /* secondary axes (sec_axis(), dup_axis()): the top axis shows the
     * horizontal scale's, the right axis the vertical scale's */
    const cy_breaks *hb2[CY_FACET_MAX_PANELS], *vb2[CY_FACET_MAX_PANELS];
    for (int q = 0; q < b.npanels; q++) {
        int sx = b.xslot[q], sy = b.yslot[q];
        const cy_breaks *x2 = b.xb2 && b.xs[sx].kind != CY_SCALE_DISC ? &b.xb2[sx] : NULL;
        const cy_breaks *y2 = b.yb2 && b.ys[sy].kind != CY_SCALE_DISC ? &b.yb2[sy] : NULL;
        hb2[q] = flip ? y2 : x2, vb2[q] = flip ? x2 : y2;
    }
    /* their titles: sec_axis()'s name, or for dup_axis() the primary's */
    const char *sec_title[2];
    for (int k = 0; k < 2; k++) {
        const cy_sec_axis *sa = &p->pos[k].sec;
        cy_aes_id ae = k ? CY_A_Y : CY_A_X;
        const char *prim = p->scale_name[k] ? p->scale_name[k] : p->aes_label[ae] ? p->aes_label[ae] : b.title[ae];
        sec_title[k] = sa->name ? sa->name : sa->kind == 2 ? prim : NULL;
        if (sec_title[k] && !*sec_title[k]) sec_title[k] = NULL;
    }
    const char *xt2 = flip ? sec_title[1] : sec_title[0], *yt2 = flip ? sec_title[0] : sec_title[1];
    int any_h2 = 0, any_v2 = 0;
    for (int q = 0; q < b.npanels; q++) any_h2 |= hb2[q] != NULL, any_v2 |= vb2[q] != NULL;
    if (!any_h2) xt2 = NULL;
    if (!any_v2) yt2 = NULL;

    /* --- legends ----------------------------------------------------------- */
    cy_legend legends[CY_LEGEND_MAX];
    int nleg = th->legend_position == CY_LEGEND_NONE ? 0 : cy_legends_build(p, &b, legends, CY_LEGEND_MAX);
    cy_legends_order(legends, nleg);
    int lpos = th->legend_position;
    int horiz = lpos == CY_LEGEND_TOP || lpos == CY_LEGEND_BOTTOM;
    if (th->legend_direction) horiz = th->legend_direction == 2;
    cy_size lsz[CY_LEGEND_MAX], block = { 0, 0 };
    double lspacing = th->legend_spacing * pt, lbox = th->legend_box_spacing * pt;
    for (int i = 0; i < nleg; i++) {
        lsz[i] = cy_legend_measure(fs, th, p, &b, &legends[i], dpi, horiz);
        if (lpos == CY_LEGEND_TOP || lpos == CY_LEGEND_BOTTOM) {
            block.w += lsz[i].w + (i ? lspacing : 0);
            block.h = fmax(block.h, lsz[i].h);
        } else {
            block.h += lsz[i].h + (i ? lspacing : 0);
            block.w = fmax(block.w, lsz[i].w);
        }
    }
    int have_leg = nleg > 0 && lpos != CY_LEGEND_INSIDE;

    /* --- axis and strip sizes ------------------------------------------------ */
    int ax[CY_FACET_MAX_PANELS], ay[CY_FACET_MAX_PANELS], ax2[CY_FACET_MAX_PANELS], ay2[CY_FACET_MAX_PANELS];
    double col_yaxis[CY_FACET_MAX_PANELS] = { 0 }, row_xaxis[CY_FACET_MAX_PANELS] = { 0 };
    double col_yaxis2[CY_FACET_MAX_PANELS] = { 0 }, row_xaxis2[CY_FACET_MAX_PANELS] = { 0 };
    for (int q = 0; q < np; q++) {
        panel_axes(p, &b, q, &ax[q], &ay[q]);
        int rr = fl->row[q], cc = fl->col[q];
        if (p->c3d) { /* no axes around a 3D panel */
            ax[q] = ay[q] = ax2[q] = ay2[q] = 0;
            continue;
        }
        /* secondary axes: on the top row and the right column (facet_grid),
         * or with nothing above / to the right (facet_wrap; free scales:
         * every panel) */
        ax2[q] = ay2[q] = 0;
        if (hb2[q]) {
            if (p->facet.type == CY_FACET_GRID) ax2[q] = rr == 0;
            else {
                int above = 0;
                for (int o = 0; o < np; o++) above |= fl->row[o] == rr - 1 && fl->col[o] == cc;
                ax2[q] = p->facet.free_x || !above;
            }
            if (ax2[q]) row_xaxis2[rr] = fmax(row_xaxis2[rr], x_axis_height_el(fs, &r, &r.axis_text_x_top, hb2[q], pt, 1));
        }
        if (vb2[q]) {
            if (p->facet.type == CY_FACET_GRID) ay2[q] = cc == nc - 1;
            else {
                int right = 0;
                for (int o = 0; o < np; o++) right |= fl->row[o] == rr && fl->col[o] == cc + 1;
                ay2[q] = p->facet.free_y || !right;
            }
            if (ay2[q]) col_yaxis2[cc] = fmax(col_yaxis2[cc], y_axis_width_el(fs, &r, &r.axis_text_y_right, vb2[q], pt, 1));
        }
        if (polar && p->radial) {
            /* an r axis outside on the left, none below */
            const cy_breaks *rbq = polar == 1 ? &b.yb[b.yslot[q]] : &b.xb[b.xslot[q]];
            resolved_theme rt = r;
            rt.axis_text_y = r_axis_text(th, &r);
            if (ay[q] && !p->r_inside) col_yaxis[cc] = fmax(col_yaxis[cc], y_axis_width(fs, &rt, rbq, pt, 1));
            continue;
        }
        if (polar) {
            /* the r axis on the left; an empty axis below (a tick length and
             * an empty label: its margins and descent) */
            const cy_breaks *rbq = polar == 1 ? &b.yb[b.yslot[q]] : &b.xb[b.xslot[q]];
            if (ay[q]) col_yaxis[cc] = fmax(col_yaxis[cc], y_axis_width(fs, &r, rbq, pt, 1));
            const cy_text_el *te = &r.axis_text_x;
            double eh = te->blank ? 0
                                  : cy_text_g_descent(fs, te->face, te->size * pt) +
                                        (te->margin[0] + te->margin[2]) * pt;
            if (ax[q]) row_xaxis[rr] = fmax(row_xaxis[rr], (r.ticks_x.blank ? 0 : r.tick_len * pt) + eh);
            continue;
        }
        if (ay[q]) col_yaxis[cc] = fmax(col_yaxis[cc], y_axis_width(fs, &r, vb[q], pt, ndy));
        if (ax[q]) row_xaxis[rr] = fmax(row_xaxis[rr], x_axis_height(fs, &r, hb[q], pt, ndx));
    }
    /* each strip layer as tall (wide) as its largest label, at least one
     * line; off[k] is where layer k starts */
    double strip_h = cy_text_cell(fs, &r.strip_text_x, "Mg", pt).h;
    double strip_w = cy_text_cell(fs, &r.strip_text_y, "Mg", pt).w;
    int wrap = p->facet.type == CY_FACET_WRAP, grid = p->facet.type == CY_FACET_GRID;
    double wrap_off[CY_FACET_MAX_VARS + 1] = { 0 }, top_off[CY_FACET_MAX_VARS + 1] = { 0 };
    double right_off[CY_FACET_MAX_VARS + 1] = { 0 };
    for (int k = 0; k < fl->nlabels && wrap; k++) {
        double h = strip_h;
        for (int q = 0; q < fl->npanels; q++) h = fmax(h, cy_text_cell(fs, &r.strip_text_x, fl->label[q][k], pt).h);
        wrap_off[k + 1] = wrap_off[k] + h;
    }
    for (int k = 0; k < fl->ncol_labels && grid; k++) {
        double h = strip_h;
        for (int c = 0; c < fl->ncol; c++) h = fmax(h, cy_text_cell(fs, &r.strip_text_x, fl->col_label[c][k], pt).h);
        top_off[k + 1] = top_off[k] + h;
    }
    for (int k = 0; k < fl->nrow_labels && grid; k++) {
        double w = strip_w;
        for (int rr = 0; rr < fl->nrow; rr++) w = fmax(w, cy_text_cell(fs, &r.strip_text_y, fl->row_label[rr][k], pt).w);
        right_off[k + 1] = right_off[k] + w;
    }
    double wrap_strip = wrap ? wrap_off[fl->nlabels] : 0;
    double top_strip = grid ? top_off[fl->ncol_labels] : 0;
    double right_strip = grid ? right_off[fl->nrow_labels] : 0;
    double spacing = th->panel_spacing * pt;

    /* --- layout table ------------------------------------------------------ */
    cy_gtable g;
    cy_gt_init(&g);
    /* labs(.tag) (ggplot2's table_add_tag()): a row and a column on every
     * side, inside the plot margin, that only the "margin" location sizes */
    cy_size tag_sz = tag ? cy_text_cell(fs, &r.tag, tag, pt) : (cy_size){ 0, 0 };
    int tag_xy = !isnan(th->tag_xy[0]);
    int tag_loc = th->tag_location >= 0 ? th->tag_location : tag_xy ? CY_TAG_LOC_PLOT : CY_TAG_LOC_MARGIN;
    if (tag && tag_xy && tag_loc == CY_TAG_LOC_MARGIN) {
        snprintf(err, errsz, "theme(): plot_tag_position_xy cannot be used with plot_tag_location = \"margin\"");
        goto done;
    }
    int tp = th->tag_position;
    int t_top = !tag_xy && (tp == CY_TAG_TOPLEFT || tp == CY_TAG_TOP || tp == CY_TAG_TOPRIGHT);
    int t_left = !tag_xy && (tp == CY_TAG_TOPLEFT || tp == CY_TAG_LEFT || tp == CY_TAG_BOTTOMLEFT);
    int t_right = !tag_xy && (tp == CY_TAG_TOPRIGHT || tp == CY_TAG_RIGHT || tp == CY_TAG_BOTTOMRIGHT);
    int t_bottom = !tag_xy && (tp == CY_TAG_BOTTOMLEFT || tp == CY_TAG_BOTTOM || tp == CY_TAG_BOTTOMRIGHT);
    int t_margin = tag && tag_loc == CY_TAG_LOC_MARGIN;
    cy_gt_add_col(&g, th->plot_margin[3] * pt);
    int c_tagl = cy_gt_add_col(&g, t_margin && t_left ? tag_sz.w : 0);
    int c_legl = cy_gt_add_col(&g, have_leg && lpos == CY_LEGEND_LEFT ? block.w + lbox : 0);
    int c_ytitle = cy_gt_add_col(&g, cy_text_cell(fs, &r.axis_title_y, yt, pt).w);
    int c_yaxis[CY_FACET_MAX_PANELS], c_panel[CY_FACET_MAX_PANELS], c_yaxis2[CY_FACET_MAX_PANELS];
    for (int c = 0; c < nc; c++) {
        if (c > 0) cy_gt_add_col(&g, spacing);
        c_yaxis[c] = cy_gt_add_col(&g, col_yaxis[c]);
        c_panel[c] = cy_gt_add_null_col(&g, 1);
        /* the right axis: next to the panel, or outside the strips of
         * facet_grid (strips sit inside the axes) */
        if (!grid || c < nc - 1) c_yaxis2[c] = cy_gt_add_col(&g, grid ? 0 : col_yaxis2[c]);
    }
    int c_rstrip = cy_gt_add_col(&g, right_strip);
    if (grid) c_yaxis2[nc - 1] = cy_gt_add_col(&g, col_yaxis2[nc - 1]);
    int c_ytitle2 = cy_gt_add_col(&g, cy_text_cell(fs, &r.axis_title_y_right, yt2, pt).w);
    int c_legr = cy_gt_add_col(&g, have_leg && lpos == CY_LEGEND_RIGHT ? block.w + lbox : 0);
    int c_tagr = cy_gt_add_col(&g, t_margin && t_right ? tag_sz.w : 0);
    cy_gt_add_col(&g, th->plot_margin[1] * pt);
    cy_gt_add_row(&g, th->plot_margin[0] * pt);
    int r_tagt = cy_gt_add_row(&g, t_margin && t_top ? tag_sz.h : 0);
    int r_title = cy_gt_add_row(&g, cy_text_cell(fs, &r.title, title, pt).h);
    int r_sub = cy_gt_add_row(&g, cy_text_cell(fs, &r.subtitle, subtitle, pt).h);
    int r_legt = cy_gt_add_row(&g, have_leg && lpos == CY_LEGEND_TOP ? block.h + lbox : 0);
    int r_xtitle2 = cy_gt_add_row(&g, cy_text_cell(fs, &r.axis_title_x_top, xt2, pt).h);
    int r_xaxis2[CY_FACET_MAX_PANELS];
    if (grid) r_xaxis2[0] = cy_gt_add_row(&g, row_xaxis2[0]); /* above the column strips */
    int r_tstrip = cy_gt_add_row(&g, top_strip);
    int r_strip[CY_FACET_MAX_PANELS], r_panel[CY_FACET_MAX_PANELS], r_xaxis[CY_FACET_MAX_PANELS];
    for (int rr = 0; rr < nr; rr++) {
        if (rr > 0) cy_gt_add_row(&g, spacing);
        if (!grid || rr > 0) r_xaxis2[rr] = cy_gt_add_row(&g, grid ? 0 : row_xaxis2[rr]);
        r_strip[rr] = cy_gt_add_row(&g, wrap_strip);
        r_panel[rr] = cy_gt_add_null_row(&g, 1);
        r_xaxis[rr] = cy_gt_add_row(&g, row_xaxis[rr]);
    }
    int r_xtitle = cy_gt_add_row(&g, cy_text_cell(fs, &r.axis_title_x, xt, pt).h);
    int r_legb = cy_gt_add_row(&g, have_leg && lpos == CY_LEGEND_BOTTOM ? block.h + lbox : 0);
    int r_cap = cy_gt_add_row(&g, cy_text_cell(fs, &r.caption, caption, pt).h);
    int r_tagb = cy_gt_add_row(&g, t_margin && t_bottom ? tag_sz.h : 0);
    cy_gt_add_row(&g, th->plot_margin[2] * pt);
    cy_box full = { 0, 0, width, height };
    if (p->ratio > 0) {
        /* coord_fixed(): panel height / width = ratio * y span / x span */
        if (p->facet.free_x || p->facet.free_y) {
            snprintf(err, errsz, "coord_fixed() does not support free facet scales");
            goto done;
        }
        double xs = b.xr[0][1] - b.xr[0][0], ys = b.yr[0][1] - b.yr[0][0];
        if (xs > 0 && ys > 0) g.respect = p->ratio * ys / xs;
    }
    double bbx[2] = { 0, 1 }, bby[2] = { 0, 1 };
    if (polar && p->radial) polar_bbox(p->rarc, p->rinner, bbx, bby);
    if (polar) g.respect = (bby[1] - bby[0]) / (bbx[1] - bbx[0]); /* Coord$aspect() */
    if (p->ctrans[0] || p->ctrans[1] || polar)
        for (int i = 0; i < p->nlayers; i++)
            if (p->layers[i].geom == &CY_GEOM_RASTER) {
                snprintf(err, errsz, "geom_raster() only works with coord_cartesian()");
                goto done;
            }
    cy_gt_layout(&g, full);
    int pc0 = c_panel[0], pc1 = c_panel[nc - 1], pr0 = r_panel[0], pr1 = r_panel[nr - 1];
    cy_box pa = cy_gt_cell(&g, pr0, pc0, pr1, pc1); /* the whole panel area */
    {
        cy_box p0 = cy_gt_cell(&g, pr0, pc0, pr0, pc0);
        if (p0.x1 - p0.x0 < 1 || p0.y1 - p0.y0 < 1) {
            snprintf(err, errsz, "render(): %dx%d is too small for the plot", width, height);
            goto done;
        }
    }
    /* plot.title.position / plot.caption.position: across the panels, or
     * the whole plot inside its margins (legends included) */
    int tl = th->title_position_plot ? c_legl : pc0, tr = th->title_position_plot ? c_legr : pc1;
    int cl = th->caption_position_plot ? c_legl : pc0, cr = th->caption_position_plot ? c_legr : pc1;

    /* --- drawing ------------------------------------------------------------ */
    cy_canvas_clear(cv, cy_rgba8(255, 255, 255, 255));
    cy_draw_rect_el(cv, &r.plot_bg, lw, full);
    cy_draw_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.cv = cv;
    ctx.fs = fs;
    ctx.dpi = dpi;
    for (int q = 0; q < np; q++) {
        int rr = fl->row[q], cc = fl->col[q], sx = b.xslot[q], sy = b.yslot[q];
        cy_box panel = cy_gt_cell(&g, r_panel[rr], c_panel[cc], r_panel[rr], c_panel[cc]);
        /* the axis view: device x shows hrange, device y vrange */
        ctx.px0 = panel.x0, ctx.py0 = panel.y0, ctx.px1 = panel.x1, ctx.py1 = panel.y1;
        ctx.xr[0] = hrange[q][0], ctx.xr[1] = hrange[q][1];
        ctx.yr[0] = vrange[q][0], ctx.yr[1] = vrange[q][1];
        if (p->c3d) {
            /* coord_3d(): the box's back faces, the data, the front edges */
            cy_axes3d_theme a3 = { .text = { r.axis_text_x, r.axis_text_y, r.axis_text_y },
                                   .title = { r.axis_title_x, r.axis_title_y, r.axis_title_y },
                                   .ticks = r.ticks_x, .line = r.axis_line_x,
                                   .tick_len = r.ticks_x.blank ? 0 : r.tick_len * pt };
            const cy_breaks *br3[3] = { &b.xb[sx], &b.yb[sy], &b.zb };
            double inset = p->view3d.axes ? cy_axes3d_inset(fs, &a3, br3, title3, pt) : 0;
            cy_frame3d f3;
            cy_frame3d_init(&f3, &p->view3d, b.xr[sx], b.yr[sy], b.zr, panel, inset);
            cy_theme3d t3 = { .panel_bg = r.panel_bg, .border = r.panel_border, .grid_x = r.grid_major_x, .grid_y = r.grid_major_y,
                              .grid_z = cy_theme_line(th, CY_EL_PANEL_GRID_MAJOR), .edge = r.ticks_x };
            snprintf(t3.edge.linetype, sizeof t3.edge.linetype, "dotted");
            if (p->view3d.box) cy_draw_box3d_back(cv, &f3, &t3, &b.xb[sx], &b.yb[sy], b.has_z ? &b.zb : NULL, lw);
            /* the layers' primitives, far to near */
            cy_prims prims;
            cy_prims_init(&prims);
            ctx.f3 = &f3;
            ctx.prims = &prims;
            for (int i = 0; i < p->nlayers; i++) {
                if (!p->layers[i].geom->draw3d) {
                    snprintf(err, errsz, "coord_3d(): geom_%s() has no 3D form (use geom_point, geom_path, "
                                         "geom_line or geom_surface)", p->layers[i].geom->name);
                    cy_prims_free(&prims);
                    goto done;
                }
                prims.layer = i;
                p->layers[i].geom->draw3d(&ctx, cy_built_ld(&b, i, q), &p->layers[i]);
            }
            ctx.f3 = NULL;
            ctx.prims = NULL;
            if (prims.oom) {
                snprintf(err, errsz, "render(): out of memory");
                cy_prims_free(&prims);
                goto done;
            }
            cy_prims_sort(&prims);
            if (prims.oom) {
                snprintf(err, errsz, "render(): out of memory");
                cy_prims_free(&prims);
                goto done;
            }
            cy_prims_draw(&prims, cv);
            cy_prims_free(&prims);
            if (p->view3d.axes) cy_draw_axes3d(cv, fs, &f3, &a3, br3, title3, pt, lw);
            if (p->view3d.box) cy_draw_box3d_front(cv, &f3, &t3, lw);
            goto strips;
        }
        /* coord_trans() of the plot's x and y (continuous scales only) */
        int tpx = b.xs[sx].kind != CY_SCALE_DISC ? p->ctrans[0] : 0;
        int tpy = b.ys[sy].kind != CY_SCALE_DISC ? p->ctrans[1] : 0;
        ctx.tx = flip ? tpy : tpx, ctx.ty = flip ? tpx : tpy;
        if (polar) {
            ctx.polar = polar, ctx.dir = p->polar_dir;
            ctx.arc[0] = p->rarc[0], ctx.arc[1] = p->rarc[1];
            ctx.rr[0] = p->rinner[0], ctx.rr[1] = p->rinner[1];
            ctx.bx[0] = bbx[0], ctx.bx[1] = bbx[1], ctx.by[0] = bby[0], ctx.by[1] = bby[1];
        }
        if (polar && p->radial) {
            const cy_breaks *tbq = polar == 1 ? &b.xb[sx] : &b.yb[sy], *rbq = polar == 1 ? &b.yb[sy] : &b.xb[sx];
            const double *rg = polar == 1 ? b.yr[sy] : b.xr[sx];
            draw_radial_grid(&ctx, &r, &b.xb[sx], &b.yb[sy], lw);
            for (int i = 0; i < p->nlayers; i++) { /* clip = "off" */
                cy_draw_ctx f = ctx;
                f.swap = b.flipped[i];
                p->layers[i].geom->draw(&f, cy_built_ld(&b, i, q), &p->layers[i]);
            }
            draw_theta_axis(&ctx, &r, tbq, pt, lw, p->rinner[0] > p->rinner[1]);
            /* the circle's centre and height (the unit square's) */
            double w = panel.x1 - panel.x0, h = panel.y1 - panel.y0;
            double cx = panel.x0 + (0.5 - bbx[0]) / (bbx[1] - bbx[0]) * w;
            double cy = panel.y1 - (0.5 - bby[0]) / (bby[1] - bby[0]) * h, vh = h / (bby[1] - bby[0]);
            resolved_theme rt = r;
            rt.axis_text_y = r_axis_text(th, &r);
            cy_draw_ctx a = r_axis_ctx(&ctx, rg, cy, vh);
            if (p->r_inside) {
                /* along the edge where theta starts, turned with it; labels
                 * upright (label_angle_heuristic) */
                double deg = p->rarc[0] * 180 / 3.14159265358979323846;
                int right = p->rev_theta;
                rt.axis_text_y.angle = deg;
                double rad = deg * 3.14159265358979323846 / 180;
                double cs = fabs(cos(rad)) < 5e-4 ? 0 : (cos(rad) > 0 ? 1 : -1);
                double sn = fabs(sin(rad)) < 5e-4 ? 0 : (sin(rad) > 0 ? 1 : -1);
                rt.axis_text_y.hjust = right ? (1 - cs) / 2 : (1 + cs) / 2;
                rt.axis_text_y.vjust = right ? (1 + sn) / 2 : (1 - sn) / 2;
                double aw = y_axis_width(fs, &rt, rbq, pt, 1);
                cy_canvas_save(cv);
                cy_canvas_translate(cv, cx, cy);
                cy_canvas_rotate_deg(cv, -deg);
                cy_canvas_translate(cv, -cx, -cy);
                cy_box area = right ? (cy_box){ cx, cy - vh / 2, cx + aw, cy + vh / 2 }
                                    : (cy_box){ cx - aw, cy - vh / 2, cx, cy + vh / 2 };
                cy_draw_line_el(cv, &r.axis_line_y, lw, cx, area.y0, cx, area.y1);
                draw_y_axis_side(&a, &rt, rbq, area, pt, lw, 1, 0, right);
                cy_canvas_restore(cv);
            }
            cy_rect_el border = r.panel_border;
            border.fill.a = 0;
            cy_draw_rect_el(cv, &border, lw, panel);
            if (ay[q] && !p->r_inside) {
                cy_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
                draw_y_axis(&a, &rt, rbq, cy_gt_cell(&g, r_panel[rr], c_yaxis[cc], r_panel[rr], c_yaxis[cc]), pt,
                            lw, 1, 0);
            }
            goto strips;
        }
        cy_draw_rect_el(cv, &r.panel_bg, lw, panel);
        if (polar) {
            const cy_breaks *tbq = polar == 1 ? &b.xb[sx] : &b.yb[sy], *rbq = polar == 1 ? &b.yb[sy] : &b.xb[sx];
            draw_polar_grid(&ctx, &r, tbq, rbq, lw);
            cy_canvas_save(cv);
            cy_canvas_clip_rect(cv, panel.x0, panel.y0, panel.x1, panel.y1);
            for (int i = 0; i < p->nlayers; i++) {
                cy_draw_ctx f = ctx;
                f.swap = b.flipped[i]; /* a horizontal layer: frame (y, x) */
                p->layers[i].geom->draw(&f, cy_built_ld(&b, i, q), &p->layers[i]);
            }
            draw_polar_labels(&ctx, &r, tbq, pt);
            cy_canvas_restore(cv);
            cy_rect_el border = r.panel_border;
            border.fill.a = 0;
            cy_draw_rect_el(cv, &border, lw, panel);
            if (ax[q]) cy_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y1, panel.x1, panel.y1);
            if (ay[q]) {
                /* r breaks from the centre up: npc 0.5 + r_rescale() */
                const double *rg = polar == 1 ? b.yr[sy] : b.xr[sx];
                cy_draw_ctx a = ctx;
                a.polar = 0;
                double span = rg[1] - rg[0];
                if (!(span > 0)) span = 1;
                a.yr[0] = rg[0] - 1.25 * span, a.yr[1] = rg[0] + 1.25 * span;
                cy_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
                draw_y_axis(&a, &r, rbq, cy_gt_cell(&g, r_panel[rr], c_yaxis[cc], r_panel[rr], c_yaxis[cc]), pt,
                            lw, 1, 0);
            }
            goto strips;
        }
        draw_grid(&ctx, &r, hb[q], vb[q], lw);
        cy_canvas_save(cv);
        cy_canvas_clip_rect(cv, panel.x0, panel.y0, panel.x1, panel.y1);
        for (int i = 0; i < p->nlayers; i++) {
            /* the geom's own x is the plot's x, or y for a horizontal layer;
             * it runs up the panel when that and coord_flip disagree */
            const double *gxr = b.flipped[i] ? b.yr[sy] : b.xr[sx], *gyr = b.flipped[i] ? b.xr[sx] : b.yr[sy];
            cy_draw_ctx f = ctx;
            f.tx = b.flipped[i] ? tpy : tpx, f.ty = b.flipped[i] ? tpx : tpy;
            if (!(b.flipped[i] ^ flip)) {
                f.xr[0] = gxr[0], f.xr[1] = gxr[1], f.yr[0] = gyr[0], f.yr[1] = gyr[1];
                p->layers[i].geom->draw(&f, cy_built_ld(&b, i, q), &p->layers[i]);
                continue;
            }
            /* geom frame (u, v) -> device (px0 + px1 - v, py0 + py1 - u) */
            f.flip = 1;
            f.px0 = ctx.py0, f.px1 = ctx.py1, f.py0 = ctx.px0, f.py1 = ctx.px1;
            f.xr[0] = gxr[0], f.xr[1] = gxr[1], f.yr[0] = gyr[0], f.yr[1] = gyr[1];
            cy_canvas_save(cv);
            cy_canvas_transform(cv, (cy_affine){ 0, -1, -1, 0, ctx.px0 + ctx.px1, ctx.py0 + ctx.py1 });
            p->layers[i].geom->draw(&f, cy_built_ld(&b, i, q), &p->layers[i]);
            cy_canvas_restore(cv);
        }
        cy_canvas_restore(cv);
        cy_rect_el border = r.panel_border;
        border.fill.a = 0;
        cy_draw_rect_el(cv, &border, lw, panel);
        if (ax[q]) {
            cy_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y1, panel.x1, panel.y1);
            draw_x_axis(&ctx, &r, hb[q], cy_gt_cell(&g, r_xaxis[rr], c_panel[cc], r_xaxis[rr], c_panel[cc]),
                        pt, lw, ndx, gx->set_ && gx->check_overlap);
        }
        if (ay[q]) {
            cy_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
            draw_y_axis(&ctx, &r, vb[q], cy_gt_cell(&g, r_panel[rr], c_yaxis[cc], r_panel[rr], c_yaxis[cc]),
                        pt, lw, ndy, gy->set_ && gy->check_overlap);
        }
        if (ax2[q]) {
            cy_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y0, panel.x1, panel.y0);
            draw_x_axis_side(&ctx, &r, hb2[q], cy_gt_cell(&g, r_xaxis2[rr], c_panel[cc], r_xaxis2[rr], c_panel[cc]),
                             pt, lw, 1, 0, 1);
        }
        if (ay2[q]) {
            cy_draw_line_el(cv, &r.axis_line_y, lw, panel.x1, panel.y0, panel.x1, panel.y1);
            resolved_theme rr2 = r;
            rr2.axis_text_y = r.axis_text_y_right;
            draw_y_axis_side(&ctx, &rr2, vb2[q], cy_gt_cell(&g, r_panel[rr], c_yaxis2[cc], r_panel[rr], c_yaxis2[cc]),
                             pt, lw, 1, 0, 1);
        }
    strips:
        if (wrap && fl->nlabels > 0) {
            cy_box sb = cy_gt_cell(&g, r_strip[rr], c_panel[cc], r_strip[rr], c_panel[cc]);
            for (int k = 0; k < fl->nlabels; k++) {
                cy_box one = { sb.x0, sb.y0 + wrap_off[k], sb.x1, sb.y0 + wrap_off[k + 1] };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_x, fl->label[q][k], pt, lw, one);
            }
        }
        if (grid && rr == 0 && fl->ncol_labels > 0) {
            cy_box sb = cy_gt_cell(&g, r_tstrip, c_panel[cc], r_tstrip, c_panel[cc]);
            for (int k = 0; k < fl->ncol_labels; k++) {
                cy_box one = { sb.x0, sb.y0 + top_off[k], sb.x1, sb.y0 + top_off[k + 1] };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_x, fl->col_label[cc][k], pt, lw, one);
            }
        }
        if (grid && cc == nc - 1 && fl->nrow_labels > 0) {
            cy_box sb = cy_gt_cell(&g, r_panel[rr], c_rstrip, r_panel[rr], c_rstrip);
            for (int k = 0; k < fl->nrow_labels; k++) {
                cy_box one = { sb.x0 + right_off[k], sb.y0, sb.x0 + right_off[k + 1], sb.y1 };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_y, fl->row_label[rr][k], pt, lw, one);
            }
        }
    }
    cy_text_in_cell(cv, fs, &r.axis_title_x, xt, pt, cy_gt_cell(&g, r_xtitle, pc0, r_xtitle, pc1));
    cy_text_in_cell(cv, fs, &r.axis_title_y, yt, pt, cy_gt_cell(&g, pr0, c_ytitle, pr1, c_ytitle));
    cy_text_in_cell(cv, fs, &r.axis_title_x_top, xt2, pt, cy_gt_cell(&g, r_xtitle2, pc0, r_xtitle2, pc1));
    cy_text_in_cell(cv, fs, &r.axis_title_y_right, yt2, pt, cy_gt_cell(&g, pr0, c_ytitle2, pr1, c_ytitle2));
    cy_text_in_cell(cv, fs, &r.title, title, pt, cy_gt_cell(&g, r_title, tl, r_title, tr));
    cy_text_in_cell(cv, fs, &r.subtitle, subtitle, pt, cy_gt_cell(&g, r_sub, tl, r_sub, tr));
    cy_text_in_cell(cv, fs, &r.caption, caption, pt, cy_gt_cell(&g, r_cap, cl, r_cap, cr));
    if (tag) {
        cy_box cell;
        if (t_margin) {
            /* the tag's own row and/or column, across the rest */
            int t0 = r_tagt, b0 = r_tagb, l0 = c_tagl, r0 = c_tagr;
            if (t_top) b0 = t0;
            if (t_bottom) t0 = b0;
            if (t_left) r0 = l0;
            if (t_right) l0 = r0;
            cell = cy_gt_cell(&g, t0, l0, b0, r0);
        } else {
            /* over the plot (inside its margins) or the panels: a box of
             * the tag's size in a corner or along a side, or justified at a
             * point */
            cy_box a = tag_loc == CY_TAG_LOC_PANEL ? pa : cy_gt_cell(&g, r_tagt, c_tagl, r_tagb, c_tagr);
            cell = a;
            if (tag_xy) {
                double x = a.x0 + th->tag_xy[0] * (a.x1 - a.x0), y = a.y1 - th->tag_xy[1] * (a.y1 - a.y0);
                cell.x0 = x - r.tag.hjust * tag_sz.w, cell.x1 = cell.x0 + tag_sz.w;
                cell.y0 = y - (1 - r.tag.vjust) * tag_sz.h, cell.y1 = cell.y0 + tag_sz.h;
            } else {
                if (t_left) cell.x1 = a.x0 + tag_sz.w;
                if (t_right) cell.x0 = a.x1 - tag_sz.w;
                if (t_top) cell.y1 = a.y0 + tag_sz.h;
                if (t_bottom) cell.y0 = a.y1 - tag_sz.h;
            }
        }
        cy_text_in_cell(cv, fs, &r.tag, tag, pt, cell);
    }

    /* --- legends ------------------------------------------------------------ */
    if (nleg > 0) {
        double bx = 0, by = 0, pcx = 0.5 * (pa.x0 + pa.x1), pcy = 0.5 * (pa.y0 + pa.y1);
        switch (lpos) {
        case CY_LEGEND_RIGHT:
            bx = cy_gt_cell(&g, pr0, c_legr, pr0, c_legr).x0 + lbox;
            by = pcy - block.h / 2;
            break;
        case CY_LEGEND_LEFT:
            bx = cy_gt_cell(&g, pr0, c_legl, pr0, c_legl).x0;
            by = pcy - block.h / 2;
            break;
        case CY_LEGEND_TOP:
            bx = pcx - block.w / 2;
            by = cy_gt_cell(&g, r_legt, pc0, r_legt, pc0).y0;
            break;
        case CY_LEGEND_BOTTOM:
            bx = pcx - block.w / 2;
            by = cy_gt_cell(&g, r_legb, pc0, r_legb, pc0).y0 + lbox;
            break;
        default: {
            double fx = th->legend_inside[0], fy = th->legend_inside[1];
            bx = pa.x0 + fx * (pa.x1 - pa.x0) - fx * block.w;
            by = pa.y1 - fy * (pa.y1 - pa.y0) - (1 - fy) * block.h;
            break;
        }
        }
        for (int i = 0; i < nleg; i++) {
            cy_box lb = { bx, by, bx + lsz[i].w, by + lsz[i].h };
            cy_legend_draw(&ctx, th, p, &b, &legends[i], lb, horiz);
            if (lpos == CY_LEGEND_TOP || lpos == CY_LEGEND_BOTTOM) bx += lsz[i].w + lspacing;
            else by += lsz[i].h + lspacing;
        }
    }

    if (dl->oom) snprintf(err, errsz, "render(): out of memory");
    else rc = 0;
done:
    cy_canvas_free(cv);
    cy_built_free(&b);
    return rc;
}

CyImage *cy_plot_render(const cy_plot_impl *p, int width, int height, double dpi, char *err,
                        size_t errsz)
{
    if (width < 1 || height < 1 || width > 16384 || height > 16384) {
        snprintf(err, errsz, "render(): invalid size %dx%d", width, height);
        return NULL;
    }
    cy_fontset *fs = cy_fontset_new();
    if (!fs) {
        snprintf(err, errsz, "render(): out of memory");
        return NULL;
    }
    cy_dlist dl;
    cy_dlist_init(&dl, width, height);
    CyImage *img = NULL;
    cy_pool *pool = cy_pool_new(p->threads); /* threads start on first use */
    if (cy_plot_record_pool(p, dpi, fs, &dl, pool, err, errsz) == 0) {
        /* the raster backend: the display list replayed onto pixels, in
         * bands on the pool's threads */
        CyCanvas *cv = cy_canvas_new(width, height);
        if (cv) {
            cy_dlist_replay_pool(&dl, cv, fs, pool);
            img = cy_canvas_to_image_pool(cv, pool);
        }
        if (!img) snprintf(err, errsz, "render(): out of memory");
        cy_canvas_free(cv);
    }
    cy_pool_free(pool);
    cy_dlist_free(&dl);
    cy_fontset_free(fs);
    return img;
}
