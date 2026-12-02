/*
 * geom_text (ggplot2's GeomText).
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"
#include "scale/format.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* position_nudge as ggplot2 applies it for geom_text(nudge_x, nudge_y):
 * before scale training, so nudged positions extend the axes. */
static int setup_text(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    double nx = l->params.nudge_x, ny = l->params.nudge_y;
    double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    for (int i = 0; i < d->n; i++) {
        if (x && nx == nx) x[i] += nx;
        if (y && ny == ny) y[i] += ny;
    }
    return 0;
}

static cc_font_face parse_face(const char *s)
{
    if (!s) return CC_FACE_PLAIN;
    if (strcmp(s, "bold") == 0 || strcmp(s, "2") == 0) return CC_FACE_BOLD;
    if (strcmp(s, "italic") == 0 || strcmp(s, "3") == 0) return CC_FACE_ITALIC;
    if (strcmp(s, "bold.italic") == 0 || strcmp(s, "4") == 0) return CC_FACE_BOLD_ITALIC;
    return CC_FACE_PLAIN;
}

/* Row i's label: the mapped value (numbers formatted), else .label. */
static const char *row_label(const cc_vec *lab, const CcLayerArgs *p, int i, char buf[CC_NUMBUF])
{
    if (lab->kind == CC_VEC_DISC) return cc_vec_label(lab, i);
    if (lab->kind == CC_VEC_NUM) {
        if (lab->num[i] != lab->num[i]) return NULL;
        cc_format_number(lab->num[i], buf);
        return buf;
    }
    return p->label;
}

static void draw_text(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return;
    const cc_vec *lab = &d->aes[CC_A_LABEL];
    const CcLayerArgs *p = &l->params;
    double hjust = p->hjust == p->hjust ? p->hjust : 0.5;
    double vjust = p->vjust == p->vjust ? p->vjust : 0.5;
    double angle = p->angle == p->angle ? p->angle : 0;
    double lineheight = p->lineheight == p->lineheight ? p->lineheight : 1.2;
    cc_font_face face = parse_face(p->fontface);
    for (int i = 0; i < d->n; i++) {
        if (x[i] != x[i] || y[i] != y[i]) continue; /* NA; Inf sits on the edge */
        char buf[CC_NUMBUF];
        const char *s = row_label(lab, p, i, buf);
        if (!s || !*s) continue;
        double size = cc_geom_size(d, l, i);
        if (!(size > 0)) continue;
        cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, i), cc_geom_alpha(d, l, i));
        double ax, ay;
        cc_map_xy(c, x[i], y[i], &ax, &ay);
        cc_geom_upright_begin(c, ax, ay);
        cc_canvas_text(c->cv, c->fs, face, cc_pt_px(c, size * CC_PT), lineheight, s, ax, ay, hjust, vjust, angle, col);
        cc_geom_upright_end(c);
    }
}

const cc_geom CC_GEOM_TEXT = {
    .name = "text",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_text,
    .draw = draw_text,
    .draw_key = cc_draw_key_text,
    .def = { .colour = "ink", .fill = "NA", .linetype = "solid", .size = 3.88,
             .linewidth = NAN, .alpha = NAN, .shape = NAN, .stroke = NAN }, .aes_used = CC_AES_USED_TEXT,
};

/* Rounded rectangle (grid's roundrectGrob): corner radius r, at most half
 * the shorter side. */
static void path_roundrect(CcPath *p, double x, double y, double w, double h, double r)
{
    r = fmin(r, 0.5 * fmin(w, h));
    if (!(r > 0)) {
        cc_path_rect(p, x, y, w, h);
        return;
    }
    const double pi = 3.14159265358979323846;
    cc_path_move_to(p, x + r, y);
    cc_path_arc(p, x + w - r, y + r, r, -pi / 2, 0);
    cc_path_arc(p, x + w - r, y + h - r, r, 0, pi / 2);
    cc_path_arc(p, x + r, y + h - r, r, pi / 2, pi);
    cc_path_arc(p, x + r, y + r, r, pi, 1.5 * pi);
    cc_path_close(p);
}

typedef struct {
    double size_pt;           /* font size */
    double lineheight, hjust, vjust, angle;
    double padding, r, border; /* in lines, lines, mm */
    cc_font_face face;
    cc_rgba text, fill, line;
} label_style;

/*
 * ggplot2 3.5's labelGrob: the text inside a rounded box `padding` larger on
 * each side, the box justified on the anchor (x, y) by (hjust, vjust) and
 * rotated about it. The bottom padding gives way to the font's descent, so
 * descenders stay inside the box; the box is raised by (1 - vjust) descent.
 */
static void draw_label_box(const cc_draw_ctx *c, const label_style *st, const char *s, double x,
                           double y)
{
    double size = cc_pt_px(c, st->size_pt);
    /* "lines" in a viewport with the label's font size (lineheight 1.2) */
    double line = cc_pt_px(c, st->size_pt * 1.2);
    double pad = st->padding * line;
    cc_text_metrics m = cc_text_measure(c->fs, st->face, size, st->lineheight, s);
    double asc = (m.nlines - 1) * st->lineheight * size + cc_text_m_ascent(c->fs, st->face, size);
    double desc = cc_text_g_descent(c->fs, st->face, size);
    double ptop = fmax(pad, desc), pbot = fmax(pad - desc, 0);
    double w = m.width + 2 * pad, h = asc + desc + ptop + pbot;
    /* box in the label's frame: anchor at the origin, y down */
    double bx = -st->hjust * w;
    double by = -((1 - st->vjust) * desc - st->vjust * h) - h;

    cc_geom_upright_begin(c, x, y);
    cc_canvas_save(c->cv);
    cc_canvas_translate(c->cv, x, y);
    if (st->angle != 0) cc_canvas_rotate_deg(c->cv, st->angle);
    CcPath p;
    cc_path_init(&p);
    path_roundrect(&p, bx, by, w, h, st->r * line);
    if (st->fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, st->fill);
    double lw = cc_lwd_px(c, st->border * CC_PT);
    if (st->line.a > 0 && lw > 0) {
        cc_stroke_style ss = cc_stroke_style_default(lw);
        cc_canvas_stroke_path(c->cv, &p, &ss, st->line);
    }
    cc_path_free(&p);
    /* text: last baseline pbot + desc above the box bottom */
    cc_canvas_text(c->cv, c->fs, st->face, size, st->lineheight, s, bx + pad + st->hjust * m.width,
                   by + h - pbot - desc, st->hjust, 0, 0, st->text);
    cc_canvas_restore(c->cv);
    cc_geom_upright_end(c);
}

static double or_default(double v, double def) { return v == v ? v : def; }

static void draw_label(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return;
    const cc_vec *lab = &d->aes[CC_A_LABEL];
    const CcLayerArgs *p = &l->params;
    label_style st;
    st.lineheight = or_default(p->lineheight, 1.2);
    st.hjust = or_default(p->hjust, 0.5);
    st.vjust = or_default(p->vjust, 0.5);
    st.angle = or_default(p->angle, 0);
    st.padding = or_default(p->label_padding, 0.25);
    st.r = or_default(p->label_r, 0.15);
    st.border = or_default(p->linewidth, or_default(p->label_size, 0.25)); /* label_size: deprecated */
    st.face = parse_face(p->fontface);
    /* row by row, each box with its text, as ggplot2 draws them */
    for (int i = 0; i < d->n; i++) {
        if (x[i] != x[i] || y[i] != y[i]) continue; /* NA; Inf sits on the edge */
        char buf[CC_NUMBUF];
        const char *s = row_label(lab, p, i, buf);
        if (!s || !*s) continue;
        double size = cc_geom_size(d, l, i);
        if (!(size > 0)) continue;
        st.size_pt = size * CC_PT;
        /* ggplot2 >= 3.5: alpha applies to the fill only */
        /* ggplot2 4.0: border.colour and text.colour, else the colour */
        cc_rgba col = cc_geom_colour(d, l, i);
        st.text = st.line = col;
        const char *bc = p->border_colour ? p->border_colour : p->border_color;
        const char *tc = p->text_colour ? p->text_colour : p->text_color;
        if (bc && cc_color_parse(bc, &st.line) != 0) st.line = col;
        if (tc && cc_color_parse(tc, &st.text) != 0) st.text = col;
        st.fill = cc_with_alpha(cc_geom_fill(d, l, i), cc_geom_alpha(d, l, i));
        double ax, ay;
        cc_map_xy(c, x[i], y[i], &ax, &ay);
        draw_label_box(c, &st, s, ax, ay);
    }
}

/* draw_key_label: an "a" in its box, centred in the key. */
static void draw_key_label(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0,
                           double x1, double y1)
{
    label_style st;
    st.size_pt = or_default(k->size, 3.88) * CC_PT;
    st.lineheight = 1.2;
    st.hjust = st.vjust = 0.5;
    st.angle = 0;
    st.padding = or_default(k->label_padding, 0.25);
    st.r = or_default(k->label_r, 0.15);
    st.border = or_default(k->label_size, 0.25);
    st.face = k->face;
    st.text = st.line = k->colour;
    st.fill = cc_with_alpha(k->fill, k->alpha);
    draw_label_box(c, &st, k->label ? k->label : "a", 0.5 * (x0 + x1), 0.5 * (y0 + y1));
}

const cc_geom CC_GEOM_LABEL = {
    .name = "label",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_text,
    .draw = draw_label,
    .draw_key = draw_key_label,
    .def = { .colour = "ink", .fill = "paper", .linetype = "solid", .size = 3.88,
             .linewidth = NAN, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_TEXT | CC_AES_BIT(CC_A_FILL),
};
