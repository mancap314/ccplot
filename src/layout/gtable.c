/* SPDX-License-Identifier: MIT */
#include "layout/gtable.h"
#include "raster/stroke.h"

#include <math.h>
#include <string.h>

void cy_gt_init(cy_gtable *g) { memset(g, 0, sizeof *g); }

static int add(cy_tracks *t, double v, int null)
{
    if (t->n >= CY_GT_MAX) return t->n - 1;
    t->size[t->n] = v > 0 ? v : 0;
    t->null[t->n] = null;
    return t->n++;
}

int cy_gt_add_row(cy_gtable *g, double s) { return add(&g->rows, s, 0); }
int cy_gt_add_col(cy_gtable *g, double s) { return add(&g->cols, s, 0); }
int cy_gt_add_null_row(cy_gtable *g, double w) { return add(&g->rows, w, 1); }
int cy_gt_add_null_col(cy_gtable *g, double w) { return add(&g->cols, w, 1); }

static int lay(cy_tracks *t, double start, double len)
{
    double fixed = 0, weight = 0;
    for (int i = 0; i < t->n; i++) {
        if (t->null[i]) weight += t->size[i];
        else fixed += t->size[i];
    }
    double free_len = len - fixed;
    int ok = free_len >= 0;
    if (free_len < 0) free_len = 0;
    double p = start;
    for (int i = 0; i < t->n; i++) {
        t->pos[i] = p;
        p += t->null[i] ? (weight > 0 ? free_len * t->size[i] / weight : 0) : t->size[i];
    }
    t->pos[t->n] = p;
    return ok ? 0 : -1;
}

static void sums(const cy_tracks *t, double *fixed, double *weight)
{
    *fixed = *weight = 0;
    for (int i = 0; i < t->n; i++) {
        if (t->null[i]) *weight += t->size[i];
        else *fixed += t->size[i];
    }
}

int cy_gt_layout(cy_gtable *g, cy_box a)
{
    double w = a.x1 - a.x0, h = a.y1 - a.y0;
    if (g->respect > 0) {
        /* the largest flexible size that keeps the aspect, then centred */
        double fc, wc, fr, wr;
        sums(&g->cols, &fc, &wc);
        sums(&g->rows, &fr, &wr);
        if (wc > 0 && wr > 0) {
            double unit = fmin(fmax(w - fc, 0) / wc, fmax(h - fr, 0) / (g->respect * wr));
            double uw = fc + unit * wc, uh = fr + g->respect * unit * wr;
            a.x0 += (w - uw) / 2, a.y0 += (h - uh) / 2;
            w = uw, h = uh;
        }
    }
    int r = lay(&g->cols, a.x0, w);
    int c = lay(&g->rows, a.y0, h);
    return r | c;
}

cy_box cy_gt_cell(const cy_gtable *g, int t, int l, int b, int r)
{
    cy_box x = { g->cols.pos[l], g->rows.pos[t], g->cols.pos[r + 1], g->rows.pos[b + 1] };
    return x;
}

/* --- text cells ----------------------------------------------------------- */

void cy_rotate_just(double angle, double hjust, double vjust, double *hnew, double *vnew)
{
    /* ggplot2's rotate_just(): by quadrant of the angle in [0, 360) */
    double a = fmod(angle, 360);
    if (a < 0) a += 360;
    if (a < 90) {
        *hnew = hjust, *vnew = vjust;
    } else if (a < 180) {
        *hnew = 1 - vjust, *vnew = hjust;
    } else if (a < 270) {
        *hnew = 1 - hjust, *vnew = 1 - vjust;
    } else {
        *hnew = vjust, *vnew = 1 - hjust;
    }
}

/* Unrotated text box (width, height without descent) and the descent. */
static void text_box(cy_fontset *fs, const cy_text_el *el, const char *s, double pt, double *w,
                     double *h, double *desc)
{
    double size = el->size * pt;
    cy_text_metrics m = cy_text_measure(fs, el->face, size, el->lineheight, s);
    *w = m.width;
    *h = (m.nlines - 1) * cy_text_line_step(el->lineheight, size) + cy_text_m_ascent(fs, el->face, size);
    *desc = cy_text_g_descent(fs, el->face, size);
}

cy_size cy_text_cell(cy_fontset *fs, const cy_text_el *el, const char *s, double pt)
{
    cy_size z = { 0, 0 };
    if (el->blank || !s || !*s) return z;
    double w, h, d;
    text_box(fs, el, s, pt, &w, &h, &d);
    double rad = el->angle * 3.14159265358979323846 / 180;
    double c = fabs(cos(rad)), sn = fabs(sin(rad));
    /* titleGrob: rotated extents, plus the descent along the text's height */
    z.w = c * w + sn * h + sn * d + (el->margin[1] + el->margin[3]) * pt;
    z.h = sn * w + c * h + c * d + (el->margin[0] + el->margin[2]) * pt;
    return z;
}

void cy_text_in_cell(CyCanvas *cv, cy_fontset *fs, const cy_text_el *el, const char *s, double pt,
                     cy_box cell)
{
    if (el->blank || !s || !*s) return;
    double w, h, d;
    text_box(fs, el, s, pt, &w, &h, &d);
    double rad = el->angle * 3.14159265358979323846 / 180;
    double c = fabs(cos(rad)), sn = fabs(sin(rad));
    /* content area: the cell minus margins; the descent sits below the
     * text box (rotated with it) */
    double x0 = cell.x0 + el->margin[3] * pt, x1 = cell.x1 - el->margin[1] * pt;
    double y0 = cell.y0 + el->margin[0] * pt, y1 = cell.y1 - el->margin[2] * pt;
    double hn, vn;
    cy_rotate_just(el->angle, el->hjust, el->vjust, &hn, &vn);
    /* the descent is reserved on the side the text's baseline faces */
    double dx = sn * d, dy = c * d;
    double cx0 = x0, cx1 = x1, cy0 = y0, cy1 = y1;
    double ca = cos(rad), sa = sin(rad);
    if (ca > 1e-9) cy1 -= dy;
    else if (ca < -1e-9) cy0 += dy;
    if (sa > 1e-9) cx1 -= dx; /* rotated CCW: baseline faces right */
    else if (sa < -1e-9) cx0 += dx;
    double ax = cx0 + hn * (cx1 - cx0), ay = cy1 - vn * (cy1 - cy0);
    cy_canvas_text(cv, fs, el->face, el->size * pt, el->lineheight, s, ax, ay, el->hjust, el->vjust,
                   el->angle, el->colour);
}

/* --- line / rect elements -------------------------------------------------- */

void cy_draw_line_el(CyCanvas *cv, const cy_line_el *el, double lw, double x0, double y0, double x1,
                     double y1)
{
    if (el->blank || el->colour.a <= 0) return;
    cy_stroke_style st = cy_stroke_style_default(el->linewidth * lw);
    st.cap = el->lineend == 1 ? CY_CAP_ROUND : el->lineend == 2 ? CY_CAP_SQUARE : CY_CAP_BUTT;
    if (cy_stroke_set_linetype(&st, el->linetype) == 1) return;
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, x0, y0);
    cy_path_line_to(&p, x1, y1);
    cy_canvas_stroke_path(cv, &p, &st, el->colour);
    cy_path_free(&p);
}

void cy_draw_rect_el(CyCanvas *cv, const cy_rect_el *el, double lw, cy_box b)
{
    if (el->blank) return;
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
    if (el->fill.a > 0) cy_canvas_fill_path(cv, &p, CY_FILL_NONZERO, el->fill);
    if (el->colour.a > 0 && el->linewidth > 0) {
        cy_stroke_style st = cy_stroke_style_default(el->linewidth * lw);
        st.join = CY_JOIN_ROUND;
        st.cap = CY_CAP_BUTT;
        if (cy_stroke_set_linetype(&st, el->linetype) != 1) cy_canvas_stroke_path(cv, &p, &st, el->colour);
    }
    cy_path_free(&p);
}
