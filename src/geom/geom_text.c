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
static int setup_text(cy_ldata *d, const cy_layer *l, char *err, size_t errsz)
{
    double nx = l->params.nudge_x, ny = l->params.nudge_y;
    double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    for (int i = 0; i < d->n; i++) {
        if (x && nx == nx) x[i] += nx;
        if (y && ny == ny) y[i] += ny;
    }
    return 0;
}

static cy_font_face parse_face(const char *s)
{
    if (!s) return CY_FACE_PLAIN;
    if (strcmp(s, "bold") == 0 || strcmp(s, "2") == 0) return CY_FACE_BOLD;
    if (strcmp(s, "italic") == 0 || strcmp(s, "3") == 0) return CY_FACE_ITALIC;
    if (strcmp(s, "bold.italic") == 0 || strcmp(s, "4") == 0) return CY_FACE_BOLD_ITALIC;
    return CY_FACE_PLAIN;
}

/* Row i's label: the mapped value (numbers formatted), else .label. */
static const char *row_label(const cy_vec *lab, const CyLayerArgs *p, int i, char buf[CY_NUMBUF])
{
    if (lab->kind == CY_VEC_DISC) return cy_vec_label(lab, i);
    if (lab->kind == CY_VEC_NUM) {
        if (lab->num[i] != lab->num[i]) return NULL;
        cy_format_number(lab->num[i], buf);
        return buf;
    }
    return p->label;
}

static void draw_text(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y) return;
    const cy_vec *lab = &d->aes[CY_A_LABEL];
    const CyLayerArgs *p = &l->params;
    double hjust = p->hjust == p->hjust ? p->hjust : 0.5;
    double vjust = p->vjust == p->vjust ? p->vjust : 0.5;
    double angle = p->angle == p->angle ? p->angle : 0;
    double lineheight = p->lineheight == p->lineheight ? p->lineheight : 1.2;
    cy_font_face face = parse_face(p->fontface);
    for (int i = 0; i < d->n; i++) {
        if (x[i] != x[i] || y[i] != y[i]) continue; /* NA; Inf sits on the edge */
        char buf[CY_NUMBUF];
        const char *s = row_label(lab, p, i, buf);
        if (!s || !*s) continue;
        double size = cy_geom_size(d, l, i);
        if (!(size > 0)) continue;
        cy_rgba col = cy_with_alpha(cy_geom_colour(d, l, i), cy_geom_alpha(d, l, i));
        double ax, ay;
        cy_map_xy(c, x[i], y[i], &ax, &ay);
        cy_geom_upright_begin(c, ax, ay);
        cy_canvas_text(c->cv, c->fs, face, cy_pt_px(c, size * CY_PT), lineheight, s, ax, ay, hjust, vjust, angle, col);
        cy_geom_upright_end(c);
    }
}

const cy_geom CY_GEOM_TEXT = {
    .name = "text",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .setup_data = setup_text,
    .draw = draw_text,
    .draw_key = cy_draw_key_text,
    .def = { .colour = "ink", .fill = "NA", .linetype = "solid", .size = 3.88,
             .linewidth = NAN, .alpha = NAN, .shape = NAN, .stroke = NAN }, .aes_used = CY_AES_USED_TEXT,
};

/* Rounded rectangle (grid's roundrectGrob): corner radius r, at most half
 * the shorter side. */
static void path_roundrect(CyPath *p, double x, double y, double w, double h, double r)
{
    r = fmin(r, 0.5 * fmin(w, h));
    if (!(r > 0)) {
        cy_path_rect(p, x, y, w, h);
        return;
    }
    const double pi = 3.14159265358979323846;
    cy_path_move_to(p, x + r, y);
    cy_path_arc(p, x + w - r, y + r, r, -pi / 2, 0);
    cy_path_arc(p, x + w - r, y + h - r, r, 0, pi / 2);
    cy_path_arc(p, x + r, y + h - r, r, pi / 2, pi);
    cy_path_arc(p, x + r, y + r, r, pi, 1.5 * pi);
    cy_path_close(p);
}

typedef struct {
    double size_pt;           /* font size */
    double lineheight, hjust, vjust, angle;
    double padding, r, border; /* in lines, lines, mm */
    cy_font_face face;
    cy_rgba text, fill, line;
} label_style;

/*
 * ggplot2 3.5's labelGrob: the text inside a rounded box `padding` larger on
 * each side, the box justified on the anchor (x, y) by (hjust, vjust) and
 * rotated about it. The bottom padding gives way to the font's descent, so
 * descenders stay inside the box; the box is raised by (1 - vjust) descent.
 */
static void draw_label_box(const cy_draw_ctx *c, const label_style *st, const char *s, double x,
                           double y)
{
    double size = cy_pt_px(c, st->size_pt);
    /* "lines" in a viewport with the label's font size (lineheight 1.2) */
    double line = cy_pt_px(c, st->size_pt * 1.2);
    double pad = st->padding * line;
    cy_text_metrics m = cy_text_measure(c->fs, st->face, size, st->lineheight, s);
    double asc = (m.nlines - 1) * cy_text_line_step(st->lineheight, size) + cy_text_m_ascent(c->fs, st->face, size);
    double desc = cy_text_g_descent(c->fs, st->face, size);
    double ptop = fmax(pad, desc), pbot = fmax(pad - desc, 0);
    double w = m.width + 2 * pad, h = asc + desc + ptop + pbot;
    /* box in the label's frame: anchor at the origin, y down */
    double bx = -st->hjust * w;
    double by = -((1 - st->vjust) * desc - st->vjust * h) - h;

    cy_geom_upright_begin(c, x, y);
    cy_canvas_save(c->cv);
    cy_canvas_translate(c->cv, x, y);
    if (st->angle != 0) cy_canvas_rotate_deg(c->cv, st->angle);
    CyPath p;
    cy_path_init(&p);
    path_roundrect(&p, bx, by, w, h, st->r * line);
    if (st->fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, st->fill);
    double lw = cy_lwd_px(c, st->border * CY_PT);
    if (st->line.a > 0 && lw > 0) {
        cy_stroke_style ss = cy_stroke_style_default(lw);
        cy_canvas_stroke_path(c->cv, &p, &ss, st->line);
    }
    cy_path_free(&p);
    /* text: last baseline pbot + desc above the box bottom */
    cy_canvas_text(c->cv, c->fs, st->face, size, st->lineheight, s, bx + pad + st->hjust * m.width,
                   by + h - pbot - desc, st->hjust, 0, 0, st->text);
    cy_canvas_restore(c->cv);
    cy_geom_upright_end(c);
}

static double or_default(double v, double def) { return v == v ? v : def; }

static void draw_label(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y) return;
    const cy_vec *lab = &d->aes[CY_A_LABEL];
    const CyLayerArgs *p = &l->params;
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
        char buf[CY_NUMBUF];
        const char *s = row_label(lab, p, i, buf);
        if (!s || !*s) continue;
        double size = cy_geom_size(d, l, i);
        if (!(size > 0)) continue;
        st.size_pt = size * CY_PT;
        /* ggplot2 >= 3.5: alpha applies to the fill only */
        /* ggplot2 4.0: border.colour and text.colour, else the colour */
        cy_rgba col = cy_geom_colour(d, l, i);
        st.text = st.line = col;
        const char *bc = p->border_colour ? p->border_colour : p->border_color;
        const char *tc = p->text_colour ? p->text_colour : p->text_color;
        if (bc && cy_color_parse(bc, &st.line) != 0) st.line = col;
        if (tc && cy_color_parse(tc, &st.text) != 0) st.text = col;
        st.fill = cy_with_alpha(cy_geom_fill(d, l, i), cy_geom_alpha(d, l, i));
        double ax, ay;
        cy_map_xy(c, x[i], y[i], &ax, &ay);
        draw_label_box(c, &st, s, ax, ay);
    }
}

/* draw_key_label: an "a" in its box, centred in the key. */
static void draw_key_label(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0,
                           double x1, double y1)
{
    label_style st;
    st.size_pt = or_default(k->size, 3.88) * CY_PT;
    st.lineheight = 1.2;
    st.hjust = st.vjust = 0.5;
    st.angle = 0;
    st.padding = or_default(k->label_padding, 0.25);
    st.r = or_default(k->label_r, 0.15);
    st.border = or_default(k->label_size, 0.25);
    st.face = k->face;
    st.text = st.line = k->colour;
    st.fill = cy_with_alpha(k->fill, k->alpha);
    draw_label_box(c, &st, k->label ? k->label : "a", 0.5 * (x0 + x1), 0.5 * (y0 + y1));
}

const cy_geom CY_GEOM_LABEL = {
    .name = "label",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .setup_data = setup_text,
    .draw = draw_label,
    .draw_key = draw_key_label,
    .def = { .colour = "ink", .fill = "paper", .linetype = "solid", .size = 3.88,
             .linewidth = NAN, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_TEXT | CY_AES_BIT(CY_A_FILL),
};
