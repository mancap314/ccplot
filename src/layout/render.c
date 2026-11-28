/* SPDX-License-Identifier: MIT */
#include "layout/render.h"
#include "geom/geom.h"
#include "grammar/build.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * theme_grey(base_size = 11) values used until the theme system (Phase 4).
 * Sizes in points unless noted; line widths in ggplot linewidth units (mm).
 */
typedef struct {
    double base;          /* base font size */
    double half_line;     /* base / 2 */
    double line;          /* base_line_size = base / 22 */
    double axis_text;     /* rel(0.8) */
    double title;         /* plot.title rel(1.2) */
    double caption;       /* rel(0.8) */
    double tick_len;      /* half_line / 2 */
    double axis_text_gap; /* 0.8 * half_line / 2 */
    double lineheight;    /* 0.9 */
} mvp_theme;

static mvp_theme theme_grey(double base)
{
    mvp_theme t;
    t.base = base;
    t.half_line = base / 2;
    t.line = base / 22;
    t.axis_text = 0.8 * base;
    t.title = 1.2 * base;
    t.caption = 0.8 * base;
    t.tick_len = t.half_line / 2;
    t.axis_text_gap = 0.8 * t.half_line / 2;
    t.lineheight = 0.9;
    return t;
}

static cc_rgba col(const char *s)
{
    cc_rgba c;
    cc_color_parse(s, &c);
    return c;
}

/* Height of one line of text as ggplot measures it: "M" ascent + descent. */
static double text_h(cc_fontset *fs, double size_px)
{
    return cc_text_m_ascent(fs, CC_FACE_PLAIN, size_px) + cc_text_g_descent(fs, CC_FACE_PLAIN, size_px);
}

static void line_px(CcCanvas *cv, double x0, double y0, double x1, double y1, double w, cc_rgba c)
{
    double x[2] = { x0, x1 }, y[2] = { y0, y1 };
    cc_draw_polyline(cv, x, y, 2, c, w, NULL, 0);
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
    if (!cv || !fs) {
        cc_canvas_free(cv);
        cc_fontset_free(fs);
        cc_built_free(&b);
        snprintf(err, errsz, "render(): out of memory");
        return NULL;
    }
    const mvp_theme t = theme_grey(11);
    const double pt = dpi / 72.0;            /* px per point */
    const double lw = CC_PT * dpi / 96.0;    /* px per ggplot linewidth unit (mm) */
    cc_canvas_clear(cv, col("white"));

    /* --- titles and labels ------------------------------------------------ */
    const char *title = p->title, *subtitle = p->subtitle, *caption = p->caption;
    if (title && !*title) title = NULL; /* "" removes a title */
    if (subtitle && !*subtitle) subtitle = NULL;
    if (caption && !*caption) caption = NULL;
    const char *xtitle = p->aes_label[CC_A_X] ? p->aes_label[CC_A_X] : b.title[CC_A_X];
    const char *ytitle = p->aes_label[CC_A_Y] ? p->aes_label[CC_A_Y] : b.title[CC_A_Y];
    if (!xtitle) xtitle = "x";
    if (!ytitle) ytitle = "y";

    double s_axis = t.axis_text * pt, s_title = t.base * pt, s_ptitle = t.title * pt;
    double s_sub = t.base * pt, s_cap = t.caption * pt;
    double margin = t.half_line * pt;
    double tick = t.tick_len * pt, gap = t.axis_text_gap * pt;
    double title_gap = t.half_line / 2 * pt; /* axis.title margins */

    double h_ptitle = title ? text_h(fs, s_ptitle) + t.half_line * pt : 0;
    double h_sub = subtitle ? text_h(fs, s_sub) + t.half_line * pt : 0;
    double h_cap = caption ? t.half_line * pt + text_h(fs, s_cap) : 0;
    double h_xtitle = *xtitle ? title_gap + text_h(fs, s_title) : 0;
    double w_ytitle = *ytitle ? text_h(fs, s_title) + title_gap : 0;
    double h_xaxis = tick + gap + text_h(fs, s_axis);
    double w_yaxis = 0;
    for (int i = 0; i < b.yb.n; i++) {
        double w = cc_text_width(fs, CC_FACE_PLAIN, s_axis, b.yb.label[i]);
        if (w > w_yaxis) w_yaxis = w;
    }
    w_yaxis += tick + gap;

    cc_draw_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.cv = cv;
    ctx.fs = fs;
    ctx.dpi = dpi;
    ctx.px0 = margin + w_ytitle + w_yaxis;
    ctx.px1 = width - margin;
    ctx.py0 = margin + h_ptitle + h_sub;
    ctx.py1 = height - margin - h_cap - h_xtitle - h_xaxis;
    ctx.xr[0] = b.xr[0];
    ctx.xr[1] = b.xr[1];
    ctx.yr[0] = b.yr[0];
    ctx.yr[1] = b.yr[1];
    if (ctx.px1 - ctx.px0 < 1 || ctx.py1 - ctx.py0 < 1) {
        snprintf(err, errsz, "render(): %dx%d is too small for the plot", width, height);
        goto fail;
    }

    /* --- panel: background, grid ------------------------------------------ */
    CcPath bg;
    cc_path_init(&bg);
    cc_path_rect(&bg, ctx.px0, ctx.py0, ctx.px1 - ctx.px0, ctx.py1 - ctx.py0);
    cc_canvas_fill_path(cv, &bg, CC_FILL_NONZERO, col("grey92"));
    cc_path_free(&bg);
    cc_rgba white = col("white");
    for (int i = 0; i < b.xb.nminor; i++) {
        double x = cc_map_x(&ctx, b.xb.minor[i]);
        line_px(cv, x, ctx.py0, x, ctx.py1, 0.5 * t.line * lw, white);
    }
    for (int i = 0; i < b.yb.nminor; i++) {
        double y = cc_map_y(&ctx, b.yb.minor[i]);
        line_px(cv, ctx.px0, y, ctx.px1, y, 0.5 * t.line * lw, white);
    }
    for (int i = 0; i < b.xb.n; i++) {
        double x = cc_map_x(&ctx, b.xb.pos[i]);
        line_px(cv, x, ctx.py0, x, ctx.py1, t.line * lw, white);
    }
    for (int i = 0; i < b.yb.n; i++) {
        double y = cc_map_y(&ctx, b.yb.pos[i]);
        line_px(cv, ctx.px0, y, ctx.px1, y, t.line * lw, white);
    }

    /* --- layers (clipped to the panel) ------------------------------------ */
    cc_canvas_save(cv);
    cc_canvas_clip_rect(cv, ctx.px0, ctx.py0, ctx.px1, ctx.py1);
    for (int i = 0; i < p->nlayers; i++) p->layers[i].geom->draw(&ctx, &b.ld[i], &p->layers[i]);
    cc_canvas_restore(cv);

    /* --- axes ------------------------------------------------------------- */
    cc_rgba tick_c = col("grey20"), text_c = col("grey30"), black = col("black");
    for (int i = 0; i < b.xb.n; i++) {
        double x = cc_map_x(&ctx, b.xb.pos[i]);
        line_px(cv, x, ctx.py1, x, ctx.py1 + tick, t.line * lw, tick_c);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_axis, t.lineheight, b.xb.label[i], x,
                       ctx.py1 + tick + gap, 0.5, 1, 0, text_c);
    }
    for (int i = 0; i < b.yb.n; i++) {
        double y = cc_map_y(&ctx, b.yb.pos[i]);
        line_px(cv, ctx.px0 - tick, y, ctx.px0, y, t.line * lw, tick_c);
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_axis, t.lineheight, b.yb.label[i],
                       ctx.px0 - tick - gap, y, 1, 0.5, 0, text_c);
    }

    /* --- titles ----------------------------------------------------------- */
    if (*xtitle)
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_title, t.lineheight, xtitle, 0.5 * (ctx.px0 + ctx.px1),
                       ctx.py1 + h_xaxis + title_gap, 0.5, 1, 0, black);
    if (*ytitle)
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_title, t.lineheight, ytitle, margin,
                       0.5 * (ctx.py0 + ctx.py1), 0.5, 1, 90, black);
    if (title)
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_ptitle, t.lineheight, title, ctx.px0, margin, 0, 1, 0,
                       black);
    if (subtitle)
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_sub, t.lineheight, subtitle, ctx.px0, margin + h_ptitle,
                       0, 1, 0, black);
    if (caption)
        cc_canvas_text(cv, fs, CC_FACE_PLAIN, s_cap, t.lineheight, caption, ctx.px1,
                       height - margin - text_h(fs, s_cap), 1, 1, 0, black);

    CcImage *img = cc_canvas_to_image(cv);
    if (!img) snprintf(err, errsz, "render(): out of memory");
    cc_canvas_free(cv);
    cc_fontset_free(fs);
    cc_built_free(&b);
    return img;
fail:
    cc_canvas_free(cv);
    cc_fontset_free(fs);
    cc_built_free(&b);
    return NULL;
}
