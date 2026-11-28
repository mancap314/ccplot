/* SPDX-License-Identifier: MIT */
#include "layout/render.h"
#include "geom/geom.h"
#include "grammar/build.h"
#include "layout/gtable.h"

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

/* Height of the bottom axis: ticks + the tallest label cell. */
static double x_axis_height(cc_fontset *fs, const resolved_theme *r, const cc_breaks *b, double pt)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cc_size s = cc_text_cell(fs, &r->axis_text_x, b->label[i], pt);
        if (s.h > lab) lab = s.h;
    }
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    return tick + lab;
}

/* Width of the left axis: ticks + the widest label cell. */
static double y_axis_width(cc_fontset *fs, const resolved_theme *r, const cc_breaks *b, double pt)
{
    double lab = 0;
    for (int i = 0; i < b->n; i++) {
        cc_size s = cc_text_cell(fs, &r->axis_text_y, b->label[i], pt);
        if (s.w > lab) lab = s.w;
    }
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    return tick + lab;
}

/* Bottom axis: ticks down from the panel, labels in the cell below them. */
static void draw_x_axis(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *b,
                        cc_box area, double pt, double lw)
{
    double tick = r->ticks_x.blank ? 0 : r->tick_len * pt;
    for (int i = 0; i < b->n; i++) {
        double x = cc_map_x(c, b->pos[i]);
        cc_draw_line_el(c->cv, &r->ticks_x, lw, x, area.y0, x, area.y0 + tick);
        cc_box cell = { x, area.y0 + tick, x, area.y1 };
        /* the label cell is centred on the break horizontally */
        cc_size s = cc_text_cell(c->fs, &r->axis_text_x, b->label[i], pt);
        double hn, vn;
        cc_rotate_just(r->axis_text_x.angle, r->axis_text_x.hjust, r->axis_text_x.vjust, &hn, &vn);
        cell.x0 = x - hn * s.w;
        cell.x1 = cell.x0 + s.w;
        cc_text_in_cell(c->cv, c->fs, &r->axis_text_x, b->label[i], pt, cell);
    }
}

/* Left axis: ticks left of the panel, labels in the cell before them. */
static void draw_y_axis(const cc_draw_ctx *c, const resolved_theme *r, const cc_breaks *b,
                        cc_box area, double pt, double lw)
{
    double tick = r->ticks_y.blank ? 0 : r->tick_len * pt;
    for (int i = 0; i < b->n; i++) {
        double y = cc_map_y(c, b->pos[i]);
        cc_draw_line_el(c->cv, &r->ticks_y, lw, area.x1 - tick, y, area.x1, y);
        cc_size s = cc_text_cell(c->fs, &r->axis_text_y, b->label[i], pt);
        double hn, vn;
        cc_rotate_just(r->axis_text_y.angle, r->axis_text_y.hjust, r->axis_text_y.vjust, &hn, &vn);
        cc_box cell = { area.x0, y - (1 - vn) * s.h, area.x1 - tick, 0 };
        cell.y1 = cell.y0 + s.h;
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
    const double pt = dpi / 72.0;         /* px per point */
    const double lw = CC_PT * dpi / 96.0; /* px per linewidth unit (mm) */

    /* labels */
    const char *title = p->title && *p->title ? p->title : NULL;
    const char *subtitle = p->subtitle && *p->subtitle ? p->subtitle : NULL;
    const char *caption = p->caption && *p->caption ? p->caption : NULL;
    const char *xt = p->aes_label[CC_A_X] ? p->aes_label[CC_A_X] : (b.title[CC_A_X] ? b.title[CC_A_X] : "x");
    const char *yt = p->aes_label[CC_A_Y] ? p->aes_label[CC_A_Y] : (b.title[CC_A_Y] ? b.title[CC_A_Y] : "y");

    /* --- layout table ------------------------------------------------------ */
    cc_gtable g;
    cc_gt_init(&g);
    int c_ml = cc_gt_add_col(&g, th->plot_margin[3] * pt);
    int c_ytitle = cc_gt_add_col(&g, cc_text_cell(fs, &r.axis_title_y, yt, pt).w);
    int c_yaxis = cc_gt_add_col(&g, y_axis_width(fs, &r, &b.yb, pt));
    int c_panel = cc_gt_add_null_col(&g, 1);
    int c_mr = cc_gt_add_col(&g, th->plot_margin[1] * pt);
    int r_mt = cc_gt_add_row(&g, th->plot_margin[0] * pt);
    int r_title = cc_gt_add_row(&g, cc_text_cell(fs, &r.title, title, pt).h);
    int r_sub = cc_gt_add_row(&g, cc_text_cell(fs, &r.subtitle, subtitle, pt).h);
    int r_panel = cc_gt_add_null_row(&g, 1);
    int r_xaxis = cc_gt_add_row(&g, x_axis_height(fs, &r, &b.xb, pt));
    int r_xtitle = cc_gt_add_row(&g, cc_text_cell(fs, &r.axis_title_x, xt, pt).h);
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
    draw_x_axis(&ctx, &r, &b.xb, cc_gt_cell(&g, r_xaxis, c_panel, r_xaxis, c_panel), pt, lw);
    draw_y_axis(&ctx, &r, &b.yb, cc_gt_cell(&g, r_panel, c_yaxis, r_panel, c_yaxis), pt, lw);
    cc_text_in_cell(cv, fs, &r.axis_title_x, xt, pt, cc_gt_cell(&g, r_xtitle, c_panel, r_xtitle, c_panel));
    cc_text_in_cell(cv, fs, &r.axis_title_y, yt, pt, cc_gt_cell(&g, r_panel, c_ytitle, r_panel, c_ytitle));
    cc_text_in_cell(cv, fs, &r.title, title, pt, cc_gt_cell(&g, r_title, tl, r_title, c_panel));
    cc_text_in_cell(cv, fs, &r.subtitle, subtitle, pt, cc_gt_cell(&g, r_sub, tl, r_sub, c_panel));
    cc_text_in_cell(cv, fs, &r.caption, caption, pt, cc_gt_cell(&g, r_cap, tl, r_cap, c_panel));

    img = cc_canvas_to_image(cv);
    if (!img) snprintf(err, errsz, "render(): out of memory");
done:
    cc_canvas_free(cv);
    cc_fontset_free(fs);
    cc_built_free(&b);
    return img;
}
