/* SPDX-License-Identifier: MIT */
#include "layout/render.h"
#include "geom/geom.h"
#include "grammar/build.h"
#include "layout/gtable.h"
#include "layout/legend.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Everything resolved from the theme for one render. */
typedef struct {
    cc_text_el title, subtitle, caption, axis_title_x, axis_title_y, axis_text_x, axis_text_y;
    cc_line_el ticks_x, ticks_y, axis_line_x, axis_line_y;
    cc_line_el grid_major_x, grid_major_y, grid_minor_x, grid_minor_y;
    cc_rect_el plot_bg, panel_bg, panel_border;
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

static void draw_grid(const cc_draw_ctx *c, const resolved_theme *r, const cc_built *b, double lw)
{
    /* order as in ggplot2's guide_grid: minor y, minor x, major y, major x */
    for (int i = 0; i < b->yb.nminor; i++) {
        double y = cc_map_y(c, b->yb.minor[i]);
        cc_draw_line_el(c->cv, &r->grid_minor_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < b->xb.nminor; i++) {
        double x = cc_map_x(c, b->xb.minor[i]);
        cc_draw_line_el(c->cv, &r->grid_minor_x, lw, x, c->py0, x, c->py1);
    }
    for (int i = 0; i < b->yb.n; i++) {
        double y = cc_map_y(c, b->yb.pos[i]);
        cc_draw_line_el(c->cv, &r->grid_major_y, lw, c->px0, y, c->px1, y);
    }
    for (int i = 0; i < b->xb.n; i++) {
        double x = cc_map_x(c, b->xb.pos[i]);
        cc_draw_line_el(c->cv, &r->grid_major_x, lw, x, c->py0, x, c->py1);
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
    const CcGuideAxis *gx = &p->guide_x, *gy = &p->guide_y;
    if (gx->set_ && gx->angle == gx->angle) angle_heuristic(&r.axis_text_x, gx->angle, 0);
    if (gy->set_ && gy->angle == gy->angle) angle_heuristic(&r.axis_text_y, gy->angle, 1);
    int ndx = ndodge(gx), ndy = ndodge(gy);
    const double pt = dpi / 72.0;         /* px per point */
    const double lw = CC_PT * dpi / 96.0; /* px per linewidth unit (mm) */

    /* labels */
    const char *title = p->title && *p->title ? p->title : NULL;
    const char *subtitle = p->subtitle && *p->subtitle ? p->subtitle : NULL;
    const char *caption = p->caption && *p->caption ? p->caption : NULL;
    const char *xt = p->aes_label[CC_A_X] ? p->aes_label[CC_A_X] : (b.title[CC_A_X] ? b.title[CC_A_X] : "x");
    const char *yt = p->aes_label[CC_A_Y] ? p->aes_label[CC_A_Y] : (b.title[CC_A_Y] ? b.title[CC_A_Y] : "y");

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
        if (lpos == CC_LEGEND_TOP || lpos == CC_LEGEND_BOTTOM) { /* side by side */
            block.w += lsz[i].w + (i ? lspacing : 0);
            block.h = fmax(block.h, lsz[i].h);
        } else { /* stacked */
            block.h += lsz[i].h + (i ? lspacing : 0);
            block.w = fmax(block.w, lsz[i].w);
        }
    }
    int have_leg = nleg > 0 && lpos != CC_LEGEND_INSIDE;

    /* --- layout table ------------------------------------------------------ */
    cc_gtable g;
    cc_gt_init(&g);
    int c_ml = cc_gt_add_col(&g, th->plot_margin[3] * pt);
    int c_legl = cc_gt_add_col(&g, have_leg && lpos == CC_LEGEND_LEFT ? block.w + lbox : 0);
    int c_ytitle = cc_gt_add_col(&g, cc_text_cell(fs, &r.axis_title_y, yt, pt).w);
    int c_yaxis = cc_gt_add_col(&g, y_axis_width(fs, &r, &b.yb, pt, ndy));
    int c_panel = cc_gt_add_null_col(&g, 1);
    int c_legr = cc_gt_add_col(&g, have_leg && lpos == CC_LEGEND_RIGHT ? block.w + lbox : 0);
    int c_mr = cc_gt_add_col(&g, th->plot_margin[1] * pt);
    int r_mt = cc_gt_add_row(&g, th->plot_margin[0] * pt);
    int r_title = cc_gt_add_row(&g, cc_text_cell(fs, &r.title, title, pt).h);
    int r_sub = cc_gt_add_row(&g, cc_text_cell(fs, &r.subtitle, subtitle, pt).h);
    int r_legt = cc_gt_add_row(&g, have_leg && lpos == CC_LEGEND_TOP ? block.h + lbox : 0);
    int r_panel = cc_gt_add_null_row(&g, 1);
    int r_xaxis = cc_gt_add_row(&g, x_axis_height(fs, &r, &b.xb, pt, ndx));
    int r_xtitle = cc_gt_add_row(&g, cc_text_cell(fs, &r.axis_title_x, xt, pt).h);
    int r_legb = cc_gt_add_row(&g, have_leg && lpos == CC_LEGEND_BOTTOM ? block.h + lbox : 0);
    int r_cap = cc_gt_add_row(&g, cc_text_cell(fs, &r.caption, caption, pt).h);
    int r_mb = cc_gt_add_row(&g, th->plot_margin[2] * pt);
    (void)c_ml; (void)c_mr; (void)r_mt; (void)r_mb;
    cc_box full = { 0, 0, width, height };
    cc_gt_layout(&g, full);
    cc_box panel = cc_gt_cell(&g, r_panel, c_panel, r_panel, c_panel);
    if (panel.x1 - panel.x0 < 1 || panel.y1 - panel.y0 < 1) {
        snprintf(err, errsz, "render(): %dx%d is too small for the plot", width, height);
        goto done;
    }
    /* titles align with the panel (plot.title.position = "panel") or the
     * whole plot ("plot") */
    int tl = th->title_position_plot ? c_ytitle : c_panel;

    cc_draw_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.cv = cv;
    ctx.fs = fs;
    ctx.dpi = dpi;
    ctx.px0 = panel.x0, ctx.py0 = panel.y0, ctx.px1 = panel.x1, ctx.py1 = panel.y1;
    ctx.xr[0] = b.xr[0], ctx.xr[1] = b.xr[1], ctx.yr[0] = b.yr[0], ctx.yr[1] = b.yr[1];

    /* --- drawing ------------------------------------------------------------ */
    cc_canvas_clear(cv, cc_rgba8(255, 255, 255, 255));
    cc_draw_rect_el(cv, &r.plot_bg, lw, full);
    cc_draw_rect_el(cv, &r.panel_bg, lw, panel);
    draw_grid(&ctx, &r, &b, lw);
    cc_canvas_save(cv);
    cc_canvas_clip_rect(cv, panel.x0, panel.y0, panel.x1, panel.y1);
    for (int i = 0; i < p->nlayers; i++) p->layers[i].geom->draw(&ctx, &b.ld[i], &p->layers[i]);
    cc_canvas_restore(cv);
    { /* panel.border is drawn over the layers (fill ignored) */
        cc_rect_el border = r.panel_border;
        border.fill.a = 0;
        cc_draw_rect_el(cv, &border, lw, panel);
    }
    cc_draw_line_el(cv, &r.axis_line_x, lw, panel.x0, panel.y1, panel.x1, panel.y1);
    cc_draw_line_el(cv, &r.axis_line_y, lw, panel.x0, panel.y0, panel.x0, panel.y1);
    draw_x_axis(&ctx, &r, &b.xb, cc_gt_cell(&g, r_xaxis, c_panel, r_xaxis, c_panel), pt, lw, ndx,
                gx->set_ && gx->check_overlap);
    draw_y_axis(&ctx, &r, &b.yb, cc_gt_cell(&g, r_panel, c_yaxis, r_panel, c_yaxis), pt, lw, ndy,
                gy->set_ && gy->check_overlap);
    cc_text_in_cell(cv, fs, &r.axis_title_x, xt, pt, cc_gt_cell(&g, r_xtitle, c_panel, r_xtitle, c_panel));
    cc_text_in_cell(cv, fs, &r.axis_title_y, yt, pt, cc_gt_cell(&g, r_panel, c_ytitle, r_panel, c_ytitle));
    cc_text_in_cell(cv, fs, &r.title, title, pt, cc_gt_cell(&g, r_title, tl, r_title, c_panel));
    cc_text_in_cell(cv, fs, &r.subtitle, subtitle, pt, cc_gt_cell(&g, r_sub, tl, r_sub, c_panel));
    cc_text_in_cell(cv, fs, &r.caption, caption, pt, cc_gt_cell(&g, r_cap, tl, r_cap, c_panel));

    /* --- legends ------------------------------------------------------------ */
    if (nleg > 0) {
        double bx = 0, by = 0, pcx = 0.5 * (panel.x0 + panel.x1), pcy = 0.5 * (panel.y0 + panel.y1);
        switch (lpos) {
        case CC_LEGEND_RIGHT:
            bx = cc_gt_cell(&g, r_panel, c_legr, r_panel, c_legr).x0 + lbox;
            by = pcy - block.h / 2;
            break;
        case CC_LEGEND_LEFT:
            bx = cc_gt_cell(&g, r_panel, c_legl, r_panel, c_legl).x0;
            by = pcy - block.h / 2;
            break;
        case CC_LEGEND_TOP:
            bx = pcx - block.w / 2;
            by = cc_gt_cell(&g, r_legt, c_panel, r_legt, c_panel).y0;
            break;
        case CC_LEGEND_BOTTOM:
            bx = pcx - block.w / 2;
            by = cc_gt_cell(&g, r_legb, c_panel, r_legb, c_panel).y0 + lbox;
            break;
        default: { /* inside: justification follows the position */
            double fx = th->legend_inside[0], fy = th->legend_inside[1];
            bx = panel.x0 + fx * (panel.x1 - panel.x0) - fx * block.w;
            by = panel.y1 - fy * (panel.y1 - panel.y0) - (1 - fy) * block.h;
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
