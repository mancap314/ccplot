/* SPDX-License-Identifier: MIT */
#include "layout/render.h"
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
    cc_text_el title, subtitle, caption, axis_title_x, axis_title_y, axis_text_x, axis_text_y;
    cc_line_el ticks_x, ticks_y, axis_line_x, axis_line_y;
    cc_line_el grid_major_x, grid_major_y, grid_minor_x, grid_minor_y;
    cc_rect_el plot_bg, panel_bg, panel_border, strip_bg;
    cc_text_el strip_text_x, strip_text_y;
    double tick_len; /* points; 0 when the ticks are blank */
} resolved_theme;

static void resolve(const cc_theme *t, resolved_theme *r)
{
    r->title = cc_theme_text(t, CC_EL_PLOT_TITLE);
    r->subtitle = cc_theme_text(t, CC_EL_PLOT_SUBTITLE);
    r->caption = cc_theme_text(t, CC_EL_PLOT_CAPTION);
    r->axis_title_x = cc_theme_text(t, CC_EL_AXIS_TITLE_X);
    r->axis_title_y = cc_theme_text(t, CC_EL_AXIS_TITLE_Y);
    r->axis_text_x = cc_theme_text(t, CC_EL_AXIS_TEXT_X);
    r->axis_text_y = cc_theme_text(t, CC_EL_AXIS_TEXT_Y);
    r->ticks_x = cc_theme_line(t, CC_EL_AXIS_TICKS_X);
    r->ticks_y = cc_theme_line(t, CC_EL_AXIS_TICKS_Y);
    r->axis_line_x = cc_theme_line(t, CC_EL_AXIS_LINE_X);
    r->axis_line_y = cc_theme_line(t, CC_EL_AXIS_LINE_Y);
    r->grid_major_x = cc_theme_line(t, CC_EL_PANEL_GRID_MAJOR_X);
    r->grid_major_y = cc_theme_line(t, CC_EL_PANEL_GRID_MAJOR_Y);
    r->grid_minor_x = cc_theme_line(t, CC_EL_PANEL_GRID_MINOR_X);
    r->grid_minor_y = cc_theme_line(t, CC_EL_PANEL_GRID_MINOR_Y);
    r->plot_bg = cc_theme_rect(t, CC_EL_PLOT_BACKGROUND);
    r->panel_bg = cc_theme_rect(t, CC_EL_PANEL_BACKGROUND);
    r->panel_border = cc_theme_rect(t, CC_EL_PANEL_BORDER);
    r->strip_bg = cc_theme_rect(t, CC_EL_STRIP_BACKGROUND);
    r->strip_text_x = cc_theme_text(t, CC_EL_STRIP_TEXT_X);
    r->strip_text_y = cc_theme_text(t, CC_EL_STRIP_TEXT_Y);
    r->tick_len = t->axis_ticks_length;
}

/* ggplot2's label_angle_heuristic(): justification so that rotated labels
 * end at their tick. side: 0 bottom, 1 left. */
static void angle_heuristic(cc_text_el *el, double angle, int side)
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

static int ndodge(const CcGuideAxis *g)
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
    int order[4 * CC_MAX_BREAKS], k = 0;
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

/* Height of the bottom axis: ticks + n_dodge rows of the tallest label. */
static double x_axis_height(cc_fontset *fs, const resolved_theme *r, const cc_breaks *b, double pt,
                            int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cc_size s = cc_text_cell(fs, &r->axis_text_x, b->label[i], pt);
        if (s.h > lab) lab = s.h;
    }
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Width of the left axis: ticks + n_dodge columns of the widest label. */
static double y_axis_width(cc_fontset *fs, const resolved_theme *r, const cc_breaks *b, double pt,
                           int nd)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cc_size s = cc_text_cell(fs, &r->axis_text_y, b->label[i], pt);
        if (s.w > lab) lab = s.w;
    }
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    return tick + nd * lab;
}

/* Bottom axis: ticks down from the panel, labels in rows below them. */
static void draw_x_axis(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *b,
                        cc_box area, double pt, double lw, int nd, int overlap)
{
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    double row_h = (area.y1 - area.y0 - tick) / nd;
    double hn, vn, lo[CC_MAX_BREAKS], hi[CC_MAX_BREAKS];
    int keep[CC_MAX_BREAKS];
    cc_rotate_just(r->axis_text_x.angle, r->axis_text_x.hjust, r->axis_text_x.vjust, &hn, &vn);
    for (int i = 0; i < b->n; i++) {
        double x = cc_map_x(c, b->pos[i]);
        cc_size s = cc_text_cell(c->fs, &r->axis_text_x, b->label[i], pt);
        lo[i] = x - hn * s.w;
        hi[i] = lo[i] + s.w;
        keep[i] = 1;
    }
    if (overlap) check_overlap(lo, hi, b->n, nd, keep);
    for (int i = 0; i < b->n; i++) {
        double x = cc_map_x(c, b->pos[i]);
        cc_draw_line_el(c->cv, &r->ticks_x, lw, x, area.y0, x, area.y0 + tick);
        if (!keep[i]) continue;
        double top = area.y0 + tick + (i % nd) * row_h;
        cc_box cell = { lo[i], top, hi[i], top + row_h };
        cc_text_in_cell(c->cv, c->fs, &r->axis_text_x, b->label[i], pt, cell);
    }
}

/* Left axis: ticks left of the panel, labels in columns before them. */
static void draw_y_axis(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *b,
                        cc_box area, double pt, double lw, int nd, int overlap)
{
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    double col_w = (area.x1 - area.x0 - tick) / nd;
    double hn, vn, lo[CC_MAX_BREAKS], hi[CC_MAX_BREAKS];
    int keep[CC_MAX_BREAKS];
    cc_rotate_just(r->axis_text_y.angle, r->axis_text_y.hjust, r->axis_text_y.vjust, &hn, &vn);
    for (int i = 0; i < b->n; i++) {
        double y = cc_map_y(c, b->pos[i]);
        cc_size s = cc_text_cell(c->fs, &r->axis_text_y, b->label[i], pt);
        lo[i] = y - (1 - vn) * s.h;
        hi[i] = lo[i] + s.h;
        keep[i] = 1;
    }
    if (overlap) check_overlap(lo, hi, b->n, nd, keep);
    for (int i = 0; i < b->n; i++) {
        double y = cc_map_y(c, b->pos[i]);
        cc_draw_line_el(c->cv, &r->ticks_y, lw, area.x1 - tick, y, area.x1, y);
        if (!keep[i]) continue;
        double right = area.x1 - tick - (i % nd) * col_w;
        cc_box cell = { right - col_w, lo[i], right, hi[i] };
        cc_text_in_cell(c->cv, c->fs, &r->axis_text_y, b->label[i], pt, cell);
    }
}

static void draw_grid(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *xb,
                      const cc_breaks *yb, double lw)
{
    /* order as in ggplot2's guide_grid: minor y, minor x, major y, major x */
    for (int i = 0; i < yb->nminor; i++) {
        double y = cc_map_y(c, yb->minor[i]);
        cc_draw_line_el(c->cv, &r->grid_minor_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < xb->nminor; i++) {
        double x = cc_map_x(c, xb->minor[i]);
        cc_draw_line_el(c->cv, &r->grid_minor_x, lw, x, c->py0, x, c->py1);
    }
    for (int i = 0; i < yb->n; i++) {
        double y = cc_map_y(c, yb->pos[i]);
        cc_draw_line_el(c->cv, &r->grid_major_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < xb->n; i++) {
        double x = cc_map_x(c, xb->pos[i]);
        cc_draw_line_el(c->cv, &r->grid_major_x, lw, x, c->py0, x, c->py1);
    }
}

/* A polyline in a line element's style. */
static void draw_line_el_poly(CcCanvas *cv, const cc_line_el *el, double lw, const double *x, const double *y,
                              int n)
{
    if (el->blank || el->colour.a <= 0) return;
    cc_stroke_style st = cc_stroke_style_default(el->linewidth * lw);
    st.cap = el->lineend == 1 ? CC_CAP_ROUND : el->lineend == 2 ? CC_CAP_SQUARE : CC_CAP_BUTT;
    if (cc_stroke_set_linetype(&st, el->linetype) == 1) return;
    CcPath p;
    cc_path_init(&p);
    for (int i = 0; i < n; i++) {
        if (i == 0) cc_path_move_to(&p, x[i], y[i]);
        else cc_path_line_to(&p, x[i], y[i]);
    }
    cc_canvas_stroke_path(cv, &p, &st, el->colour);
    cc_path_free(&p);
}

/* CoordPolar$render_bg(): spokes at the theta breaks (major, then minor)
 * from the centre to radius 0.45, circles at the r breaks and at 0.45. */
static void draw_polar_grid(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *tb,
                            const cc_breaks *rb, double lw)
{
    int tx = c->polar == 1;
    const cc_line_el *maj_t = tx ? &r->grid_major_x : &r->grid_major_y;
    const cc_line_el *min_t = tx ? &r->grid_minor_x : &r->grid_minor_y;
    const cc_line_el *maj_r = tx ? &r->grid_major_y : &r->grid_major_x;
    double w = c->px1 - c->px0, h = c->py1 - c->py0, cx = c->px0 + 0.5 * w, cy = c->py1 - 0.5 * h;
    for (int i = 0; i < tb->n; i++) {
        double th = cc_polar_theta(c, tb->pos[i]);
        cc_draw_line_el(c->cv, maj_t, lw, cx, cy, cx + 0.45 * sin(th) * w, cy - 0.45 * cos(th) * h);
    }
    for (int i = 0; i < tb->nminor; i++) {
        double th = cc_polar_theta(c, tb->minor[i]);
        cc_draw_line_el(c->cv, min_t, lw, cx, cy, cx + 0.45 * sin(th) * w, cy - 0.45 * cos(th) * h);
    }
    enum { NFINE = 100 };
    double xs[NFINE], ys[NFINE];
    for (int i = 0; i <= rb->n; i++) {
        double rr = i < rb->n ? cc_polar_r(c, rb->pos[i]) : 0.45;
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
static void draw_polar_labels(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *tb, double pt)
{
    const cc_text_el *el = &r->axis_text_x;
    if (el->blank || tb->n == 0) return;
    double th[CC_MAX_BREAKS];
    char lab[CC_MAX_BREAKS][2 * CC_LABEL_MAX + 2];
    int n = 0;
    for (int i = 0; i < tb->n; i++) {
        double t = cc_polar_theta(c, tb->pos[i]);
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
            char both[2 * CC_LABEL_MAX + 2];
            snprintf(both, sizeof both, "%.*s/%.*s", CC_LABEL_MAX, lab[0], CC_LABEL_MAX, lab[n - 1]);
            memcpy(lab[n - 1], both, sizeof both);
            first = 1;
        }
    }
    double w = c->px1 - c->px0, h = c->py1 - c->py0;
    for (int i = first; i < n; i++) {
        double x = c->px0 + (0.45 * sin(th[i]) + 0.5) * w, y = c->py1 - (0.45 * cos(th[i]) + 0.5) * h;
        cc_canvas_text(c->cv, c->fs, el->face, el->size * pt, el->lineheight, lab[i], x, y, 0.5, 0.5, el->angle,
                       el->colour);
    }
}

/* One strip: background and label (strip.text.x on top, .y on the right). */
static void draw_strip(CcCanvas *cv, cc_fontset *fs, const cc_rect_el *bg, const cc_text_el *el,
                       const char *label, double pt, double lw, cc_box box)
{
    cc_draw_rect_el(cv, bg, lw, box);
    cc_text_in_cell(cv, fs, el, label, pt, box);
}

/* Which axes a panel draws (ggplot2's facet axis rules). */
static void panel_axes(const cc_plot_impl *p, const cc_built *b, int q, int *ax, int *ay)
{
    const cc_facet_layout *f = &b->facet;
    if (p->facet.type == CC_FACET_GRID) {
        *ax = f->row[q] == f->nrow - 1;
        *ay = f->col[q] == 0;
    } else if (p->facet.type == CC_FACET_WRAP) {
        int below = 0;
        for (int o = 0; o < b->npanels; o++) below |= f->row[o] == f->row[q] + 1 && f->col[o] == f->col[q];
        *ax = p->facet.free_x || !below;
        *ay = p->facet.free_y || f->col[q] == 0;
    } else {
        *ax = *ay = 1;
    }
}

CcImage *cc_plot_render(const cc_plot_impl *p, int width, int height, double dpi, char *err,
                        size_t errsz)
{
    if (width < 1 || height < 1 || width > 16384 || height > 16384) {
        snprintf(err, errsz, "render(): invalid size %dx%d", width, height);
        return NULL;
    }
    if (!(dpi > 0)) dpi = 96;
    cc_built b;
    if (cc_build(p, &b, err, errsz)) return NULL;
    CcCanvas *cv = cc_canvas_new(width, height);
    cc_fontset *fs = cc_fontset_new();
    CcImage *img = NULL;
    if (!cv || !fs) {
        snprintf(err, errsz, "render(): out of memory");
        goto done;
    }
    const cc_theme *th = &p->theme;
    resolved_theme r;
    resolve(th, &r);
    /* coord_flip(): the bottom axis shows the y scale and the left one x;
     * guides follow their aesthetic, theme elements their position */
    int flip = p->flip;
    const CcGuideAxis *gx = flip ? &p->guide_y : &p->guide_x, *gy = flip ? &p->guide_x : &p->guide_y;
    if (gx->set_ && gx->angle == gx->angle) angle_heuristic(&r.axis_text_x, gx->angle, 0);
    if (gy->set_ && gy->angle == gy->angle) angle_heuristic(&r.axis_text_y, gy->angle, 1);
    int ndx = ndodge(gx), ndy = ndodge(gy);
    const double pt = dpi / 72.0;         /* px per point */
    const double lw = CC_PT * dpi / 96.0; /* px per linewidth unit (mm) */
    const cc_facet_layout *fl = &b.facet;
    int nr = fl->nrow > 0 ? fl->nrow : 1, nc = fl->ncol > 0 ? fl->ncol : 1, np = b.npanels;

    /* labels */
    const char *title = p->title && *p->title ? p->title : NULL;
    const char *subtitle = p->subtitle && *p->subtitle ? p->subtitle : NULL;
    const char *caption = p->caption && *p->caption ? p->caption : NULL;
    /* a scale's name wins over labs(), which wins over the mapping */
    const char *xt = p->scale_name[0] ? p->scale_name[0] : p->aes_label[CC_A_X] ? p->aes_label[CC_A_X] : b.title[CC_A_X];
    const char *yt = p->scale_name[1] ? p->scale_name[1] : p->aes_label[CC_A_Y] ? p->aes_label[CC_A_Y] : b.title[CC_A_Y];
    int polar = p->polar;
    if (flip || polar == 2) { /* titles of the bottom (xt) and left (yt) axes */
        const char *t = xt;
        xt = yt, yt = t;
    }
    /* per panel: breaks and range of the bottom (h) and left (v) axes */
    const cc_breaks *hb[CC_FACET_MAX_PANELS], *vb[CC_FACET_MAX_PANELS];
    const double *hrange[CC_FACET_MAX_PANELS], *vrange[CC_FACET_MAX_PANELS];
    for (int q = 0; q < b.npanels; q++) {
        int sx = b.xslot[q], sy = b.yslot[q];
        hb[q] = flip ? &b.yb[sy] : &b.xb[sx], vb[q] = flip ? &b.xb[sx] : &b.yb[sy];
        hrange[q] = flip ? b.yr[sy] : b.xr[sx], vrange[q] = flip ? b.xr[sx] : b.yr[sy];
    }

    /* --- legends ----------------------------------------------------------- */
    cc_legend legends[CC_LEGEND_MAX];
    int nleg = th->legend_position == CC_LEGEND_NONE ? 0 : cc_legends_build(p, &b, legends, CC_LEGEND_MAX);
    int lpos = th->legend_position;
    int horiz = lpos == CC_LEGEND_TOP || lpos == CC_LEGEND_BOTTOM;
    if (th->legend_direction) horiz = th->legend_direction == 2;
    cc_size lsz[CC_LEGEND_MAX], block = { 0, 0 };
    double lspacing = th->legend_spacing * pt, lbox = th->legend_box_spacing * pt;
    for (int i = 0; i < nleg; i++) {
        lsz[i] = cc_legend_measure(fs, th, p, &b, &legends[i], dpi, horiz);
        if (lpos == CC_LEGEND_TOP || lpos == CC_LEGEND_BOTTOM) {
            block.w += lsz[i].w + (i ? lspacing : 0);
            block.h = fmax(block.h, lsz[i].h);
        } else {
            block.h += lsz[i].h + (i ? lspacing : 0);
            block.w = fmax(block.w, lsz[i].w);
        }
    }
    int have_leg = nleg > 0 && lpos != CC_LEGEND_INSIDE;

    /* --- axis and strip sizes ------------------------------------------------ */
    int ax[CC_FACET_MAX_PANELS], ay[CC_FACET_MAX_PANELS];
    double col_yaxis[CC_FACET_MAX_PANELS] = { 0 }, row_xaxis[CC_FACET_MAX_PANELS] = { 0 };
    for (int q = 0; q < np; q++) {
        panel_axes(p, &b, q, &ax[q], &ay[q]);
        int rr = fl->row[q], cc = fl->col[q];
        if (polar) {
            /* the r axis on the left; an empty axis below (a tick length and
             * an empty label: its margins and descent) */
            const cc_breaks *rbq = polar == 1 ? &b.yb[b.yslot[q]] : &b.xb[b.xslot[q]];
            if (ay[q]) col_yaxis[cc] = fmax(col_yaxis[cc], y_axis_width(fs, &r, rbq, pt, 1));
            const cc_text_el *te = &r.axis_text_x;
            double eh = te->blank ? 0
                                  : cc_text_g_descent(fs, te->face, te->size * pt) +
                                        (te->margin[0] + te->margin[2]) * pt;
            if (ax[q]) row_xaxis[rr] = fmax(row_xaxis[rr], (r.ticks_x.blank ? 0 : r.tick_len * pt) + eh);
            continue;
        }
        if (ay[q]) col_yaxis[cc] = fmax(col_yaxis[cc], y_axis_width(fs, &r, vb[q], pt, ndy));
        if (ax[q]) row_xaxis[rr] = fmax(row_xaxis[rr], x_axis_height(fs, &r, hb[q], pt, ndx));
    }
    double strip_h = cc_text_cell(fs, &r.strip_text_x, "Mg", pt).h;
    double strip_w = cc_text_cell(fs, &r.strip_text_y, "Mg", pt).w;
    int wrap = p->facet.type == CC_FACET_WRAP, grid = p->facet.type == CC_FACET_GRID;
    double wrap_strip = wrap ? fl->nlabels * strip_h : 0;
    double top_strip = grid ? fl->ncol_labels * strip_h : 0;
    double right_strip = grid ? fl->nrow_labels * strip_w : 0;
    double spacing = th->panel_spacing * pt;

    /* --- layout table ------------------------------------------------------ */
    cc_gtable g;
    cc_gt_init(&g);
    cc_gt_add_col(&g, th->plot_margin[3] * pt);
    int c_legl = cc_gt_add_col(&g, have_leg && lpos == CC_LEGEND_LEFT ? block.w + lbox : 0);
    int c_ytitle = cc_gt_add_col(&g, cc_text_cell(fs, &r.axis_title_y, yt, pt).w);
    int c_yaxis[CC_FACET_MAX_PANELS], c_panel[CC_FACET_MAX_PANELS];
    for (int c = 0; c < nc; c++) {
        if (c > 0) cc_gt_add_col(&g, spacing);
        c_yaxis[c] = cc_gt_add_col(&g, col_yaxis[c]);
        c_panel[c] = cc_gt_add_null_col(&g, 1);
    }
    int c_rstrip = cc_gt_add_col(&g, right_strip);
    int c_legr = cc_gt_add_col(&g, have_leg && lpos == CC_LEGEND_RIGHT ? block.w + lbox : 0);
    cc_gt_add_col(&g, th->plot_margin[1] * pt);
    cc_gt_add_row(&g, th->plot_margin[0] * pt);
    int r_title = cc_gt_add_row(&g, cc_text_cell(fs, &r.title, title, pt).h);
    int r_sub = cc_gt_add_row(&g, cc_text_cell(fs, &r.subtitle, subtitle, pt).h);
    int r_legt = cc_gt_add_row(&g, have_leg && lpos == CC_LEGEND_TOP ? block.h + lbox : 0);
    int r_tstrip = cc_gt_add_row(&g, top_strip);
    int r_strip[CC_FACET_MAX_PANELS], r_panel[CC_FACET_MAX_PANELS], r_xaxis[CC_FACET_MAX_PANELS];
    for (int rr = 0; rr < nr; rr++) {
        if (rr > 0) cc_gt_add_row(&g, spacing);
        r_strip[rr] = cc_gt_add_row(&g, wrap_strip);
        r_panel[rr] = cc_gt_add_null_row(&g, 1);
        r_xaxis[rr] = cc_gt_add_row(&g, row_xaxis[rr]);
    }
    int r_xtitle = cc_gt_add_row(&g, cc_text_cell(fs, &r.axis_title_x, xt, pt).h);
    int r_legb = cc_gt_add_row(&g, have_leg && lpos == CC_LEGEND_BOTTOM ? block.h + lbox : 0);
    int r_cap = cc_gt_add_row(&g, cc_text_cell(fs, &r.caption, caption, pt).h);
    cc_gt_add_row(&g, th->plot_margin[2] * pt);
    cc_box full = { 0, 0, width, height };
    if (p->ratio > 0) {
        /* coord_fixed(): panel height / width = ratio * y span / x span */
        if (p->facet.free_x || p->facet.free_y) {
            snprintf(err, errsz, "coord_fixed() does not support free facet scales");
            goto done;
        }
        double xs = b.xr[0][1] - b.xr[0][0], ys = b.yr[0][1] - b.yr[0][0];
        if (xs > 0 && ys > 0) g.respect = p->ratio * ys / xs;
    }
    if (polar) g.respect = 1; /* CoordPolar$aspect(): square panels */
    if (p->ctrans[0] || p->ctrans[1] || polar)
        for (int i = 0; i < p->nlayers; i++)
            if (p->layers[i].geom == &CC_GEOM_RASTER) {
                snprintf(err, errsz, "geom_raster() only works with coord_cartesian()");
                goto done;
            }
    cc_gt_layout(&g, full);
    int pc0 = c_panel[0], pc1 = c_panel[nc - 1], pr0 = r_panel[0], pr1 = r_panel[nr - 1];
    cc_box pa = cc_gt_cell(&g, pr0, pc0, pr1, pc1); /* the whole panel area */
    {
        cc_box p0 = cc_gt_cell(&g, pr0, pc0, pr0, pc0);
        if (p0.x1 - p0.x0 < 1 || p0.y1 - p0.y0 < 1) {
            snprintf(err, errsz, "render(): %dx%d is too small for the plot", width, height);
            goto done;
        }
    }
    int tl = th->title_position_plot ? c_ytitle : pc0;

    /* --- drawing ------------------------------------------------------------ */
    cc_canvas_clear(cv, cc_rgba8(255, 255, 255, 255));
    cc_draw_rect_el(cv, &r.plot_bg, lw, full);
    cc_draw_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.cv = cv;
    ctx.fs = fs;
    ctx.dpi = dpi;
    for (int q = 0; q < np; q++) {
        int rr = fl->row[q], cc = fl->col[q], sx = b.xslot[q], sy = b.yslot[q];
        cc_box panel = cc_gt_cell(&g, r_panel[rr], c_panel[cc], r_panel[rr], c_panel[cc]);
        /* the axis view: device x shows hrange, device y vrange */
        ctx.px0 = panel.x0, ctx.py0 = panel.y0, ctx.px1 = panel.x1, ctx.py1 = panel.y1;
        ctx.xr[0] = hrange[q][0], ctx.xr[1] = hrange[q][1];
        ctx.yr[0] = vrange[q][0], ctx.yr[1] = vrange[q][1];
        /* coord_trans() of the plot's x and y (continuous scales only) */
        int tpx = b.xs[sx].kind != CC_SCALE_DISC ? p->ctrans[0] : 0;
        int tpy = b.ys[sy].kind != CC_SCALE_DISC ? p->ctrans[1] : 0;
        ctx.tx = flip ? tpy : tpx, ctx.ty = flip ? tpx : tpy;
        cc_draw_rect_el(cv, &r.panel_bg, lw, panel);
        if (polar) {
            const cc_breaks *tbq = polar == 1 ? &b.xb[sx] : &b.yb[sy], *rbq = polar == 1 ? &b.yb[sy] : &b.xb[sx];
            ctx.polar = polar, ctx.start = p->polar_start, ctx.dir = p->polar_dir;
            draw_polar_grid(&ctx, &r, tbq, rbq, lw);
            cc_canvas_save(cv);
            cc_canvas_clip_rect(cv, panel.x0, panel.y0, panel.x1, panel.y1);
            for (int i = 0; i < p->nlayers; i++) {
                cc_draw_ctx f = ctx;
                f.swap = b.flipped[i]; /* a horizontal layer: frame (y, x) */
                p->layers[i].geom->draw(&f, cc_built_ld(&b, i, q), &p->layers[i]);
            }
            draw_polar_labels(&ctx, &r, tbq, pt);
            cc_canvas_restore(cv);
            cc_rect_el border = r.panel_border;
            border.fill.a = 0;
            cc_draw_rect_el(cv, &border, lw, panel);
            if (ax[q]) cc_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y1, panel.x1, panel.y1);
            if (ay[q]) {
                /* r breaks from the centre up: npc 0.5 + r_rescale() */
                const double *rg = polar == 1 ? b.yr[sy] : b.xr[sx];
                cc_draw_ctx a = ctx;
                a.polar = 0;
                double span = rg[1] - rg[0];
                if (!(span > 0)) span = 1;
                a.yr[0] = rg[0] - 1.25 * span, a.yr[1] = rg[0] + 1.25 * span;
                cc_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
                draw_y_axis(&a, &r, rbq, cc_gt_cell(&g, r_panel[rr], c_yaxis[cc], r_panel[rr], c_yaxis[cc]), pt,
                            lw, 1, 0);
            }
            goto strips;
        }
        draw_grid(&ctx, &r, hb[q], vb[q], lw);
        cc_canvas_save(cv);
        cc_canvas_clip_rect(cv, panel.x0, panel.y0, panel.x1, panel.y1);
        for (int i = 0; i < p->nlayers; i++) {
            /* the geom's own x is the plot's x, or y for a horizontal layer;
             * it runs up the panel when that and coord_flip disagree */
            const double *gxr = b.flipped[i] ? b.yr[sy] : b.xr[sx], *gyr = b.flipped[i] ? b.xr[sx] : b.yr[sy];
            cc_draw_ctx f = ctx;
            f.tx = b.flipped[i] ? tpy : tpx, f.ty = b.flipped[i] ? tpx : tpy;
            if (!(b.flipped[i] ^ flip)) {
                f.xr[0] = gxr[0], f.xr[1] = gxr[1], f.yr[0] = gyr[0], f.yr[1] = gyr[1];
                p->layers[i].geom->draw(&f, cc_built_ld(&b, i, q), &p->layers[i]);
                continue;
            }
            /* geom frame (u, v) -> device (px0 + px1 - v, py0 + py1 - u) */
            f.flip = 1;
            f.px0 = ctx.py0, f.px1 = ctx.py1, f.py0 = ctx.px0, f.py1 = ctx.px1;
            f.xr[0] = gxr[0], f.xr[1] = gxr[1], f.yr[0] = gyr[0], f.yr[1] = gyr[1];
            cc_canvas_save(cv);
            cc_canvas_transform(cv, (cc_affine){ 0, -1, -1, 0, ctx.px0 + ctx.px1, ctx.py0 + ctx.py1 });
            p->layers[i].geom->draw(&f, cc_built_ld(&b, i, q), &p->layers[i]);
            cc_canvas_restore(cv);
        }
        cc_canvas_restore(cv);
        cc_rect_el border = r.panel_border;
        border.fill.a = 0;
        cc_draw_rect_el(cv, &border, lw, panel);
        if (ax[q]) {
            cc_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y1, panel.x1, panel.y1);
            draw_x_axis(&ctx, &r, hb[q], cc_gt_cell(&g, r_xaxis[rr], c_panel[cc], r_xaxis[rr], c_panel[cc]),
                        pt, lw, ndx, gx->set_ && gx->check_overlap);
        }
        if (ay[q]) {
            cc_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
            draw_y_axis(&ctx, &r, vb[q], cc_gt_cell(&g, r_panel[rr], c_yaxis[cc], r_panel[rr], c_yaxis[cc]),
                        pt, lw, ndy, gy->set_ && gy->check_overlap);
        }
    strips:
        if (wrap && fl->nlabels > 0) {
            cc_box sb = cc_gt_cell(&g, r_strip[rr], c_panel[cc], r_strip[rr], c_panel[cc]);
            for (int k = 0; k < fl->nlabels; k++) {
                cc_box one = { sb.x0, sb.y0 + k * strip_h, sb.x1, sb.y0 + (k + 1) * strip_h };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_x, fl->label[q][k], pt, lw, one);
            }
        }
        if (grid && rr == 0 && fl->ncol_labels > 0) {
            cc_box sb = cc_gt_cell(&g, r_tstrip, c_panel[cc], r_tstrip, c_panel[cc]);
            for (int k = 0; k < fl->ncol_labels; k++) {
                cc_box one = { sb.x0, sb.y0 + k * strip_h, sb.x1, sb.y0 + (k + 1) * strip_h };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_x, fl->col_label[cc][k], pt, lw, one);
            }
        }
        if (grid && cc == nc - 1 && fl->nrow_labels > 0) {
            cc_box sb = cc_gt_cell(&g, r_panel[rr], c_rstrip, r_panel[rr], c_rstrip);
            for (int k = 0; k < fl->nrow_labels; k++) {
                cc_box one = { sb.x0 + k * strip_w, sb.y0, sb.x0 + (k + 1) * strip_w, sb.y1 };
                draw_strip(cv, fs, &r.strip_bg, &r.strip_text_y, fl->row_label[rr][k], pt, lw, one);
            }
        }
    }
    cc_text_in_cell(cv, fs, &r.axis_title_x, xt, pt, cc_gt_cell(&g, r_xtitle, pc0, r_xtitle, pc1));
    cc_text_in_cell(cv, fs, &r.axis_title_y, yt, pt, cc_gt_cell(&g, pr0, c_ytitle, pr1, c_ytitle));
    cc_text_in_cell(cv, fs, &r.title, title, pt, cc_gt_cell(&g, r_title, tl, r_title, pc1));
    cc_text_in_cell(cv, fs, &r.subtitle, subtitle, pt, cc_gt_cell(&g, r_sub, tl, r_sub, pc1));
    cc_text_in_cell(cv, fs, &r.caption, caption, pt, cc_gt_cell(&g, r_cap, tl, r_cap, pc1));

    /* --- legends ------------------------------------------------------------ */
    if (nleg > 0) {
        double bx = 0, by = 0, pcx = 0.5 * (pa.x0 + pa.x1), pcy = 0.5 * (pa.y0 + pa.y1);
        switch (lpos) {
        case CC_LEGEND_RIGHT:
            bx = cc_gt_cell(&g, pr0, c_legr, pr0, c_legr).x0 + lbox;
            by = pcy - block.h / 2;
            break;
        case CC_LEGEND_LEFT:
            bx = cc_gt_cell(&g, pr0, c_legl, pr0, c_legl).x0;
            by = pcy - block.h / 2;
            break;
        case CC_LEGEND_TOP:
            bx = pcx - block.w / 2;
            by = cc_gt_cell(&g, r_legt, pc0, r_legt, pc0).y0;
            break;
        case CC_LEGEND_BOTTOM:
            bx = pcx - block.w / 2;
            by = cc_gt_cell(&g, r_legb, pc0, r_legb, pc0).y0 + lbox;
            break;
        default: {
            double fx = th->legend_inside[0], fy = th->legend_inside[1];
            bx = pa.x0 + fx * (pa.x1 - pa.x0) - fx * block.w;
            by = pa.y1 - fy * (pa.y1 - pa.y0) - (1 - fy) * block.h;
            break;
        }
        }
        for (int i = 0; i < nleg; i++) {
            cc_box lb = { bx, by, bx + lsz[i].w, by + lsz[i].h };
            cc_legend_draw(&ctx, th, p, &b, &legends[i], lb, horiz);
            if (lpos == CC_LEGEND_TOP || lpos == CC_LEGEND_BOTTOM) bx += lsz[i].w + lspacing;
            else by += lsz[i].h + lspacing;
        }
    }

    img = cc_canvas_to_image(cv);
    if (!img) snprintf(err, errsz, "render(): out of memory");
done:
    cc_canvas_free(cv);
    cc_fontset_free(fs);
    cc_built_free(&b);
    return img;
}
