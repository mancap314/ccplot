/* SPDX-License-Identifier: MIT */
#include "theme/theme.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Element tree                                                              */
/* ------------------------------------------------------------------------ */

static const struct {
    const char *name;
    cc_el_kind kind;
    cc_el_id parent;
} TREE[CC_EL_COUNT] = {
    [CC_EL_LINE] = { "line", CC_KIND_LINE, CC_EL_COUNT },
    [CC_EL_RECT] = { "rect", CC_KIND_RECT, CC_EL_COUNT },
    [CC_EL_TEXT] = { "text", CC_KIND_TEXT, CC_EL_COUNT },
    [CC_EL_TITLE] = { "title", CC_KIND_TEXT, CC_EL_TEXT },
    [CC_EL_AXIS_LINE] = { "axis.line", CC_KIND_LINE, CC_EL_LINE },
    [CC_EL_AXIS_LINE_X] = { "axis.line.x", CC_KIND_LINE, CC_EL_AXIS_LINE },
    [CC_EL_AXIS_LINE_Y] = { "axis.line.y", CC_KIND_LINE, CC_EL_AXIS_LINE },
    [CC_EL_AXIS_TEXT] = { "axis.text", CC_KIND_TEXT, CC_EL_TEXT },
    [CC_EL_AXIS_TEXT_X] = { "axis.text.x", CC_KIND_TEXT, CC_EL_AXIS_TEXT },
    [CC_EL_AXIS_TEXT_Y] = { "axis.text.y", CC_KIND_TEXT, CC_EL_AXIS_TEXT },
    [CC_EL_AXIS_TICKS] = { "axis.ticks", CC_KIND_LINE, CC_EL_LINE },
    [CC_EL_AXIS_TICKS_X] = { "axis.ticks.x", CC_KIND_LINE, CC_EL_AXIS_TICKS },
    [CC_EL_AXIS_TICKS_Y] = { "axis.ticks.y", CC_KIND_LINE, CC_EL_AXIS_TICKS },
    [CC_EL_AXIS_TITLE] = { "axis.title", CC_KIND_TEXT, CC_EL_TITLE },
    [CC_EL_AXIS_TITLE_X] = { "axis.title.x", CC_KIND_TEXT, CC_EL_AXIS_TITLE },
    [CC_EL_AXIS_TITLE_Y] = { "axis.title.y", CC_KIND_TEXT, CC_EL_AXIS_TITLE },
    [CC_EL_LEGEND_BACKGROUND] = { "legend.background", CC_KIND_RECT, CC_EL_RECT },
    /* ggplot2 3.5: legend keys inherit from the panel background */
    [CC_EL_LEGEND_KEY] = { "legend.key", CC_KIND_RECT, CC_EL_PANEL_BACKGROUND },
    [CC_EL_LEGEND_TEXT] = { "legend.text", CC_KIND_TEXT, CC_EL_TEXT },
    [CC_EL_LEGEND_TITLE] = { "legend.title", CC_KIND_TEXT, CC_EL_TITLE },
    [CC_EL_PANEL_BACKGROUND] = { "panel.background", CC_KIND_RECT, CC_EL_RECT },
    [CC_EL_PANEL_BORDER] = { "panel.border", CC_KIND_RECT, CC_EL_RECT },
    [CC_EL_PANEL_GRID] = { "panel.grid", CC_KIND_LINE, CC_EL_LINE },
    [CC_EL_PANEL_GRID_MAJOR] = { "panel.grid.major", CC_KIND_LINE, CC_EL_PANEL_GRID },
    [CC_EL_PANEL_GRID_MINOR] = { "panel.grid.minor", CC_KIND_LINE, CC_EL_PANEL_GRID },
    [CC_EL_PANEL_GRID_MAJOR_X] = { "panel.grid.major.x", CC_KIND_LINE, CC_EL_PANEL_GRID_MAJOR },
    [CC_EL_PANEL_GRID_MAJOR_Y] = { "panel.grid.major.y", CC_KIND_LINE, CC_EL_PANEL_GRID_MAJOR },
    [CC_EL_PANEL_GRID_MINOR_X] = { "panel.grid.minor.x", CC_KIND_LINE, CC_EL_PANEL_GRID_MINOR },
    [CC_EL_PANEL_GRID_MINOR_Y] = { "panel.grid.minor.y", CC_KIND_LINE, CC_EL_PANEL_GRID_MINOR },
    [CC_EL_PLOT_BACKGROUND] = { "plot.background", CC_KIND_RECT, CC_EL_RECT },
    [CC_EL_PLOT_TITLE] = { "plot.title", CC_KIND_TEXT, CC_EL_TITLE },
    [CC_EL_PLOT_SUBTITLE] = { "plot.subtitle", CC_KIND_TEXT, CC_EL_TITLE },
    [CC_EL_PLOT_CAPTION] = { "plot.caption", CC_KIND_TEXT, CC_EL_TITLE },
    [CC_EL_STRIP_BACKGROUND] = { "strip.background", CC_KIND_RECT, CC_EL_RECT },
    [CC_EL_STRIP_TEXT] = { "strip.text", CC_KIND_TEXT, CC_EL_TEXT },
    [CC_EL_STRIP_TEXT_X] = { "strip.text.x", CC_KIND_TEXT, CC_EL_STRIP_TEXT },
    [CC_EL_STRIP_TEXT_Y] = { "strip.text.y", CC_KIND_TEXT, CC_EL_STRIP_TEXT },
};

cc_el_kind cc_el_kind_of(cc_el_id id) { return TREE[id].kind; }
cc_el_id cc_el_parent(cc_el_id id) { return TREE[id].parent; }
const char *cc_el_name(cc_el_id id) { return TREE[id].name; }

/* ------------------------------------------------------------------------ */
/* Resolution (ggplot2's calc_element / combine_elements)                    */
/* ------------------------------------------------------------------------ */

static cc_element calc(const cc_theme *t, cc_el_id id)
{
    const cc_element *e = &t->el[id];
    if (e->defined && e->blank) return *e;
    cc_el_id p = TREE[id].parent;
    cc_element parent;
    memset(&parent, 0, sizeof parent);
    if (p != CC_EL_COUNT) parent = calc(t, p);
    if (!e->defined) return parent; /* NULL: everything from the parents */
    if (p == CC_EL_COUNT || !parent.defined) return *e;
    if (parent.blank) {
        if (e->inherit_blank) return parent; /* blank propagates */
        return *e;                           /* keeps only its own props */
    }
    cc_element m = *e;
    unsigned miss = parent.set & ~e->set;
    if (miss & CC_P_COLOUR) m.colour = parent.colour;
    if (miss & CC_P_FILL) m.fill = parent.fill;
    if (miss & CC_P_LINETYPE) memcpy(m.linetype, parent.linetype, sizeof m.linetype);
    if (miss & CC_P_LINEEND) m.lineend = parent.lineend;
    if (miss & CC_P_FACE) m.face = parent.face;
    if (miss & CC_P_HJUST) m.hjust = parent.hjust;
    if (miss & CC_P_VJUST) m.vjust = parent.vjust;
    if (miss & CC_P_ANGLE) m.angle = parent.angle;
    if (miss & CC_P_LINEHEIGHT) m.lineheight = parent.lineheight;
    if (miss & CC_P_MARGIN) memcpy(m.margin, parent.margin, sizeof m.margin);
    /* sizes: absolute from the parent, or relative to it (rel()) */
    if (!(e->set & CC_P_SIZE)) {
        if (parent.set & CC_P_SIZE) m.size = parent.size, m.size_rel = 0;
    } else if (e->size_rel && (parent.set & CC_P_SIZE)) {
        m.size = e->size * parent.size;
        m.size_rel = 0;
    }
    if (!(e->set & CC_P_LINEWIDTH)) {
        if (parent.set & CC_P_LINEWIDTH) m.linewidth = parent.linewidth, m.lw_rel = 0;
    } else if (e->lw_rel && (parent.set & CC_P_LINEWIDTH)) {
        m.linewidth = e->linewidth * parent.linewidth;
        m.lw_rel = 0;
    }
    m.set = e->set | parent.set;
    return m;
}

static cc_rgba black(void) { return cc_rgba8(0, 0, 0, 255); }

cc_text_el cc_theme_text(const cc_theme *t, cc_el_id id)
{
    cc_element e = calc(t, id);
    cc_text_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.face = e.set & CC_P_FACE ? e.face : CC_FACE_PLAIN;
    r.colour = e.set & CC_P_COLOUR ? e.colour : black();
    r.size = e.set & CC_P_SIZE && !e.size_rel ? e.size : t->base_size;
    r.hjust = e.set & CC_P_HJUST ? e.hjust : 0.5;
    r.vjust = e.set & CC_P_VJUST ? e.vjust : 0.5;
    r.angle = e.set & CC_P_ANGLE ? e.angle : 0;
    r.lineheight = e.set & CC_P_LINEHEIGHT ? e.lineheight : 0.9;
    if (e.set & CC_P_MARGIN) memcpy(r.margin, e.margin, sizeof r.margin);
    return r;
}

cc_line_el cc_theme_line(const cc_theme *t, cc_el_id id)
{
    cc_element e = calc(t, id);
    cc_line_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.colour = e.set & CC_P_COLOUR ? e.colour : black();
    r.linewidth = e.set & CC_P_LINEWIDTH && !e.lw_rel ? e.linewidth : t->base_size / 22;
    snprintf(r.linetype, sizeof r.linetype, "%s", e.set & CC_P_LINETYPE ? e.linetype : "solid");
    r.lineend = e.set & CC_P_LINEEND ? e.lineend : 0;
    return r;
}

cc_rect_el cc_theme_rect(const cc_theme *t, cc_el_id id)
{
    cc_element e = calc(t, id);
    cc_rect_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.fill = e.set & CC_P_FILL ? e.fill : cc_rgba8(255, 255, 255, 255);
    r.colour = e.set & CC_P_COLOUR ? e.colour : black();
    r.linewidth = e.set & CC_P_LINEWIDTH && !e.lw_rel ? e.linewidth : t->base_size / 22;
    snprintf(r.linetype, sizeof r.linetype, "%s", e.set & CC_P_LINETYPE ? e.linetype : "solid");
    return r;
}

/* ------------------------------------------------------------------------ */
/* Builders for theme definitions                                            */
/* ------------------------------------------------------------------------ */

cc_element cc_el_blank(void)
{
    cc_element e;
    memset(&e, 0, sizeof e);
    e.defined = 1;
    e.blank = 1;
    e.inherit_blank = 1;
    return e;
}

/* Replaces element `id` with an empty element (ggplot's %+replace%). */
static cc_element *put(cc_theme *t, cc_el_id id)
{
    cc_element *e = &t->el[id];
    memset(e, 0, sizeof *e);
    e->defined = 1;
    e->inherit_blank = 1; /* elements of complete themes */
    return e;
}

static void blank(cc_theme *t, cc_el_id id) { t->el[id] = cc_el_blank(); }

static void colour(cc_element *e, const char *c)
{
    cc_color_parse(c, &e->colour);
    e->set |= CC_P_COLOUR;
}

static void fill(cc_element *e, const char *c)
{
    cc_color_parse(c, &e->fill);
    e->set |= CC_P_FILL;
}

static void size(cc_element *e, double v) { e->size = v, e->size_rel = 0, e->set |= CC_P_SIZE; }
static void size_rel(cc_element *e, double f) { e->size = f, e->size_rel = 1, e->set |= CC_P_SIZE; }
static void lw(cc_element *e, double v) { e->linewidth = v, e->lw_rel = 0, e->set |= CC_P_LINEWIDTH; }
static void lw_rel(cc_element *e, double f) { e->linewidth = f, e->lw_rel = 1, e->set |= CC_P_LINEWIDTH; }
static void hjust(cc_element *e, double v) { e->hjust = v, e->set |= CC_P_HJUST; }
static void vjust(cc_element *e, double v) { e->vjust = v, e->set |= CC_P_VJUST; }
static void angle(cc_element *e, double v) { e->angle = v, e->set |= CC_P_ANGLE; }

static void colour_c(cc_element *e, cc_rgba c)
{
    e->colour = c;
    e->set |= CC_P_COLOUR;
}

static void fill_c(cc_element *e, cc_rgba c)
{
    e->fill = c;
    e->set |= CC_P_FILL;
}

static const cc_rgba NA_COLOUR = { 0, 0, 0, 0 };

cc_rgba cc_col_mix(cc_rgba a, cc_rgba b, double amount)
{
    float va[4] = { a.r, a.g, a.b, a.a }, vb[4] = { b.r, b.g, b.b, b.a }, r[4];
    for (int k = 0; k < 4; k++) {
        double v = (va[k] * 255.0) * (1 - amount) + (vb[k] * 255.0) * amount;
        r[k] = (float)(floor(v + 0.5) / 255.0);
    }
    cc_rgba c = { r[0], r[1], r[2], r[3] };
    return c;
}

cc_rgba cc_theme_spec(const cc_theme *t, const char *spec)
{
    cc_rgba c = NA_COLOUR;
    if (!spec) return c;
    if (!strcmp(spec, "ink")) return t->ink;
    if (!strcmp(spec, "paper")) return t->paper;
    if (!strcmp(spec, "accent")) return t->accent;
    if (!strncmp(spec, "mix:", 4)) return cc_col_mix(t->ink, t->paper, atof(spec + 4));
    cc_color_parse(spec, &c);
    return c;
}

/* ink, paper and accent into a fresh theme */
static void set_ink(cc_theme *t, const cc_ink *ink)
{
    if (ink) {
        t->ink = ink->ink, t->paper = ink->paper, t->accent = ink->accent;
    } else {
        t->ink = cc_rgba8(0, 0, 0, 255);
        t->paper = cc_rgba8(255, 255, 255, 255);
        t->accent = cc_rgba8(0x33, 0x66, 0xFF, 255);
    }
}

static cc_rgba mix(const cc_theme *t, double amount) { return cc_col_mix(t->ink, t->paper, amount); }

static void margin(cc_element *e, double t_, double r_, double b_, double l_)
{
    e->margin[0] = t_, e->margin[1] = r_, e->margin[2] = b_, e->margin[3] = l_;
    e->set |= CC_P_MARGIN;
}

static double def(double v, double d) { return v == v && v > 0 ? v : d; }

/* ------------------------------------------------------------------------ */
/* Complete themes (values of ggplot2 4.0)                                   */
/* ------------------------------------------------------------------------ */

void cc_theme_grey(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink)
{
    memset(t, 0, sizeof *t);
    double bs = def(base_size, 11);
    double bl = def(base_line_size, bs / 22), br = def(base_rect_size, bs / 22);
    double h = bs / 2; /* half_line */
    t->base_size = bs;
    set_ink(t, ink);
    cc_element *e;

    e = put(t, CC_EL_LINE); colour_c(e, t->ink); lw(e, bl);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CC_P_LINETYPE | CC_P_LINEEND;
    e = put(t, CC_EL_RECT); fill_c(e, t->paper); colour_c(e, t->ink); lw(e, br);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CC_P_LINETYPE;
    e = put(t, CC_EL_TEXT); e->face = CC_FACE_PLAIN; e->set |= CC_P_FACE; colour_c(e, t->ink);
    size(e, bs); e->lineheight = 0.9; e->set |= CC_P_LINEHEIGHT; hjust(e, 0.5); vjust(e, 0.5);
    angle(e, 0); margin(e, 0, 0, 0, 0);

    blank(t, CC_EL_AXIS_LINE);
    e = put(t, CC_EL_AXIS_TEXT); size_rel(e, 0.8); colour_c(e, mix(t, 0.302));
    e = put(t, CC_EL_AXIS_TEXT_X); margin(e, 0.8 * h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CC_EL_AXIS_TEXT_Y); margin(e, 0, 0.8 * h / 2, 0, 0); hjust(e, 1);
    e = put(t, CC_EL_AXIS_TICKS); colour_c(e, mix(t, 0.2));
    e = put(t, CC_EL_AXIS_TITLE_X); margin(e, h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CC_EL_AXIS_TITLE_Y); angle(e, 90); margin(e, 0, h / 2, 0, 0); vjust(e, 1);

    e = put(t, CC_EL_LEGEND_BACKGROUND); colour(e, "NA");
    e = put(t, CC_EL_LEGEND_TEXT); size_rel(e, 0.8);
    e = put(t, CC_EL_LEGEND_TITLE); hjust(e, 0);

    e = put(t, CC_EL_PANEL_BACKGROUND); fill_c(e, mix(t, 0.92)); colour(e, "NA");
    blank(t, CC_EL_PANEL_BORDER);
    e = put(t, CC_EL_PANEL_GRID); colour_c(e, t->paper);
    e = put(t, CC_EL_PANEL_GRID_MINOR); lw_rel(e, 0.5);

    e = put(t, CC_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.85)); colour(e, "NA");
    e = put(t, CC_EL_STRIP_TEXT); colour_c(e, mix(t, 0.1)); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
    e = put(t, CC_EL_STRIP_TEXT_Y); angle(e, -90);

    e = put(t, CC_EL_PLOT_BACKGROUND); colour_c(e, t->paper);
    e = put(t, CC_EL_PLOT_TITLE); size_rel(e, 1.2); hjust(e, 0); vjust(e, 1); margin(e, 0, 0, h, 0);
    e = put(t, CC_EL_PLOT_SUBTITLE); hjust(e, 0); vjust(e, 1); margin(e, 0, 0, h, 0);
    e = put(t, CC_EL_PLOT_CAPTION); size_rel(e, 0.8); hjust(e, 1); vjust(e, 1); margin(e, h, 0, 0, 0);

    t->axis_ticks_length = h / 2;
    t->legend_key_size = 1.2 * 12 * 1.2; /* unit(1.2, "lines") at grid's fontsize 12 */
    t->legend_key_spacing = h;
    t->legend_spacing = 2 * h;
    t->legend_box_spacing = 2 * h;
    for (int k = 0; k < 4; k++) t->legend_margin[k] = h, t->plot_margin[k] = h;
    t->legend_position = CC_LEGEND_RIGHT;
    t->legend_inside[0] = t->legend_inside[1] = 0.5;
    t->panel_spacing = h;
}

/* theme_bw: theme_grey with a white panel, grey20 border, grey92 grid. */
void cc_theme_bw(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                 const cc_ink *ink)
{
    cc_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    cc_element *e;
    e = put(t, CC_EL_PANEL_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
    e = put(t, CC_EL_PANEL_BORDER); fill(e, "NA"); colour_c(e, mix(t, 0.2));
    e = put(t, CC_EL_PANEL_GRID); colour_c(e, mix(t, 0.92));
    e = put(t, CC_EL_PANEL_GRID_MINOR); lw_rel(e, 0.5);
    e = put(t, CC_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.851)); colour_c(e, mix(t, 0.2));
}

/* theme_minimal: theme_bw without ticks, backgrounds or border. */
void cc_theme_minimal(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cc_ink *ink)
{
    cc_theme_bw(t, base_size, base_line_size, base_rect_size, ink);
    cc_element *e;
    blank(t, CC_EL_AXIS_TICKS);
    e = put(t, CC_EL_AXIS_TEXT_X); margin(e, 0.45 * t->base_size, 0, 0, 0); vjust(e, 1);
    e = put(t, CC_EL_AXIS_TEXT_Y); margin(e, 0, 0.45 * t->base_size, 0, 0); hjust(e, 1);
    blank(t, CC_EL_LEGEND_BACKGROUND);
    blank(t, CC_EL_LEGEND_KEY);
    blank(t, CC_EL_PANEL_BACKGROUND);
    blank(t, CC_EL_PANEL_BORDER);
    blank(t, CC_EL_STRIP_BACKGROUND);
    e = put(t, CC_EL_PLOT_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
}

/* theme_classic: theme_bw with axis lines and no grid or border. */
void cc_theme_classic(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cc_ink *ink)
{
    cc_theme_bw(t, base_size, base_line_size, base_rect_size, ink);
    cc_element *e;
    blank(t, CC_EL_PANEL_BORDER);
    blank(t, CC_EL_PANEL_GRID_MAJOR);
    blank(t, CC_EL_PANEL_GRID_MINOR);
    e = put(t, CC_EL_AXIS_TEXT); size_rel(e, 0.8);
    put(t, CC_EL_AXIS_TICKS);
    e = put(t, CC_EL_AXIS_LINE); e->lineend = 2; e->set |= CC_P_LINEEND;
    e = put(t, CC_EL_STRIP_BACKGROUND); lw_rel(e, 2);
}

/* theme_light: light grey border, grid and ticks on a white panel. */
void cc_theme_light(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                    const cc_ink *ink)
{
    cc_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    double h = t->base_size / 2;
    cc_element *e;
    e = put(t, CC_EL_PANEL_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
    e = put(t, CC_EL_PANEL_BORDER); fill(e, "NA"); colour_c(e, mix(t, 0.702)); lw_rel(e, 1);
    e = put(t, CC_EL_PANEL_GRID); colour_c(e, mix(t, 0.871));
    e = put(t, CC_EL_PANEL_GRID_MAJOR); lw_rel(e, 0.5);
    e = put(t, CC_EL_PANEL_GRID_MINOR); lw_rel(e, 0.25);
    e = put(t, CC_EL_AXIS_TICKS); colour_c(e, mix(t, 0.702)); lw_rel(e, 0.5);
    e = put(t, CC_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.702)); colour(e, "NA");
    e = put(t, CC_EL_STRIP_TEXT); colour_c(e, t->paper); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
}

/* theme_dark: grey50 panel with darker grid lines. */
void cc_theme_dark(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink)
{
    cc_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    double h = t->base_size / 2;
    cc_element *e;
    e = put(t, CC_EL_PANEL_BACKGROUND); fill_c(e, mix(t, 0.499)); colour(e, "NA");
    e = put(t, CC_EL_PANEL_GRID); colour_c(e, mix(t, 0.42));
    e = put(t, CC_EL_PANEL_GRID_MAJOR); lw_rel(e, 0.5);
    e = put(t, CC_EL_PANEL_GRID_MINOR); lw_rel(e, 0.25);
    e = put(t, CC_EL_AXIS_TICKS); colour_c(e, mix(t, 0.2)); lw_rel(e, 0.5);
    e = put(t, CC_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.15)); colour(e, "NA");
    e = put(t, CC_EL_STRIP_TEXT); colour_c(e, mix(t, 0.899)); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
}

/* theme_void: built from scratch; only text (titles, legend) remains. */
void cc_theme_void(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink)
{
    memset(t, 0, sizeof *t);
    double bs = def(base_size, 11), h = bs / 2;
    (void)base_line_size;
    (void)base_rect_size;
    t->base_size = bs;
    set_ink(t, ink);
    cc_element *e;
    blank(t, CC_EL_LINE);
    e = put(t, CC_EL_RECT); fill_c(e, t->paper); colour(e, "NA"); lw(e, 0);
    e->inherit_blank = 0;
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CC_P_LINETYPE;
    e = put(t, CC_EL_TEXT); e->face = CC_FACE_PLAIN; e->set |= CC_P_FACE; colour_c(e, t->ink);
    size(e, bs); e->lineheight = 0.9; e->set |= CC_P_LINEHEIGHT; hjust(e, 0.5); vjust(e, 0.5);
    angle(e, 0); margin(e, 0, 0, 0, 0);
    blank(t, CC_EL_AXIS_TEXT);
    blank(t, CC_EL_AXIS_TITLE);
    e = put(t, CC_EL_LEGEND_TEXT); size_rel(e, 0.8);
    e = put(t, CC_EL_LEGEND_TITLE); hjust(e, 0);
    e = put(t, CC_EL_STRIP_TEXT); size_rel(e, 0.8);
    e = put(t, CC_EL_PLOT_TITLE); size_rel(e, 1.2); hjust(e, 0); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CC_EL_PLOT_SUBTITLE); hjust(e, 0); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CC_EL_PLOT_CAPTION); size_rel(e, 0.8); hjust(e, 1); vjust(e, 1); margin(e, h, 0, 0, 0);
    blank(t, CC_EL_LEGEND_BACKGROUND);
    blank(t, CC_EL_STRIP_BACKGROUND);
    blank(t, CC_EL_PANEL_BACKGROUND);
    blank(t, CC_EL_PANEL_BORDER);
    put(t, CC_EL_PLOT_BACKGROUND);
    t->axis_ticks_length = 0;
    t->legend_key_size = 1.2 * 12 * 1.2;
    t->legend_key_spacing = h;
    t->legend_spacing = h;                       /* spacing */
    t->legend_box_spacing = 0.2 * 72.27 / 2.54;  /* 0.2 cm */
    for (int k = 0; k < 4; k++) t->legend_margin[k] = 0, t->plot_margin[k] = 0;
    t->legend_position = CC_LEGEND_RIGHT;
    t->legend_inside[0] = t->legend_inside[1] = 0.5;
    t->panel_spacing = h;
}

/* ------------------------------------------------------------------------ */
/* theme() overrides (ggplot2's add_theme / merge_element)                  */
/* ------------------------------------------------------------------------ */

_Static_assert(offsetof(CcThemeArgs, strip_text_y) - offsetof(CcThemeArgs, line) ==
                   (CC_EL_COUNT - 1) * sizeof(CcElement),
               "CcThemeArgs elements must follow the theme tree order");

static int given(double v) { return v == v; }

static const char *const LEGEND_POS[6] = { "right", "left", "top", "bottom", "none", "inside" };

/* A user element converted to the internal form. */
static int convert(const CcElement *u, cc_el_id id, cc_element *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    out->defined = 1;
    out->inherit_blank = u->inherit_blank;
    if (u->kind_ == 4) {
        out->blank = 1;
        return 0;
    }
    int want = TREE[id].kind == CC_KIND_TEXT ? 1 : TREE[id].kind == CC_KIND_LINE ? 2 : 3;
    if (u->kind_ != want) {
        snprintf(err, errsz, "theme(): %s needs element_%s()", TREE[id].name,
                 want == 1 ? "text" : want == 2 ? "line" : "rect");
        return -1;
    }
    const char *col = u->colour ? u->colour : u->color;
    if (col) {
        if (cc_color_parse(col, &out->colour)) {
            snprintf(err, errsz, "theme(): %s: invalid colour \"%s\"", TREE[id].name, col);
            return -1;
        }
        out->set |= CC_P_COLOUR;
    }
    if (u->fill) {
        if (cc_color_parse(u->fill, &out->fill)) {
            snprintf(err, errsz, "theme(): %s: invalid fill \"%s\"", TREE[id].name, u->fill);
            return -1;
        }
        out->set |= CC_P_FILL;
    }
    if (given(u->size)) out->size = fabs(u->size), out->size_rel = u->size < 0, out->set |= CC_P_SIZE;
    if (given(u->linewidth))
        out->linewidth = fabs(u->linewidth), out->lw_rel = u->linewidth < 0, out->set |= CC_P_LINEWIDTH;
    if (given(u->hjust)) out->hjust = u->hjust, out->set |= CC_P_HJUST;
    if (given(u->vjust)) out->vjust = u->vjust, out->set |= CC_P_VJUST;
    if (given(u->angle)) out->angle = u->angle, out->set |= CC_P_ANGLE;
    if (given(u->lineheight)) out->lineheight = u->lineheight, out->set |= CC_P_LINEHEIGHT;
    if (given(u->margin[0]) || given(u->margin[1]) || given(u->margin[2]) || given(u->margin[3])) {
        for (int k = 0; k < 4; k++) out->margin[k] = given(u->margin[k]) ? u->margin[k] : 0;
        out->set |= CC_P_MARGIN;
    }
    if (u->linetype) {
        snprintf(out->linetype, sizeof out->linetype, "%s", u->linetype);
        out->set |= CC_P_LINETYPE;
    }
    if (u->lineend) {
        out->lineend = strcmp(u->lineend, "round") == 0 ? 1 : strcmp(u->lineend, "square") == 0 ? 2 : 0;
        out->set |= CC_P_LINEEND;
    }
    if (u->face) {
        const char *f = u->face;
        out->face = strcmp(f, "bold") == 0          ? CC_FACE_BOLD
                    : strcmp(f, "italic") == 0      ? CC_FACE_ITALIC
                    : strcmp(f, "bold.italic") == 0 ? CC_FACE_BOLD_ITALIC
                                                    : CC_FACE_PLAIN;
        out->set |= CC_P_FACE;
    }
    return 0;
}

/* merge_element(new, old): new's properties win, old fills the rest. */
static void merge_into(cc_element *old, const cc_element *nw)
{
    if (nw->blank || !old->defined || old->blank) {
        *old = *nw;
        return;
    }
    cc_element m = *old;
    unsigned s = nw->set;
    if (s & CC_P_COLOUR) m.colour = nw->colour;
    if (s & CC_P_FILL) m.fill = nw->fill;
    if (s & CC_P_SIZE) m.size = nw->size, m.size_rel = nw->size_rel;
    if (s & CC_P_LINEWIDTH) m.linewidth = nw->linewidth, m.lw_rel = nw->lw_rel;
    if (s & CC_P_LINETYPE) memcpy(m.linetype, nw->linetype, sizeof m.linetype);
    if (s & CC_P_LINEEND) m.lineend = nw->lineend;
    if (s & CC_P_FACE) m.face = nw->face;
    if (s & CC_P_HJUST) m.hjust = nw->hjust;
    if (s & CC_P_VJUST) m.vjust = nw->vjust;
    if (s & CC_P_ANGLE) m.angle = nw->angle;
    if (s & CC_P_LINEHEIGHT) m.lineheight = nw->lineheight;
    if (s & CC_P_MARGIN) memcpy(m.margin, nw->margin, sizeof m.margin);
    m.set |= s;
    m.inherit_blank = nw->inherit_blank;
    *old = m;
}

int cc_theme_apply(cc_theme *t, const CcThemeArgs *a, char *err, size_t errsz)
{
    const CcElement *els = &a->line;
    cc_element conv[CC_EL_COUNT];
    for (int id = 0; id < CC_EL_COUNT; id++) /* validate everything first */
        if (els[id].kind_ && convert(&els[id], (cc_el_id)id, &conv[id], err, errsz)) return -1;
    int pos = -1;
    if (a->legend_position) {
        for (int k = 0; k < 6; k++)
            if (strcmp(a->legend_position, LEGEND_POS[k]) == 0) pos = k;
        if (pos < 0) {
            snprintf(err, errsz, "theme(): unknown legend_position \"%s\"", a->legend_position);
            return -1;
        }
    }
    const char *pos_names[2] = { a->plot_title_position, a->plot_caption_position };
    for (int k = 0; k < 2; k++)
        if (pos_names[k] && strcmp(pos_names[k], "panel") != 0 && strcmp(pos_names[k], "plot") != 0) {
            snprintf(err, errsz, "theme(): plot_%s_position must be \"panel\" or \"plot\", not \"%s\"",
                     k ? "caption" : "title", pos_names[k]);
            return -1;
        }
    for (int id = 0; id < CC_EL_COUNT; id++)
        if (els[id].kind_) merge_into(&t->el[id], &conv[id]);
    if (pos >= 0) t->legend_position = (cc_legend_pos)pos;
    if (given(a->legend_position_inside[0]) && given(a->legend_position_inside[1])) {
        t->legend_inside[0] = a->legend_position_inside[0];
        t->legend_inside[1] = a->legend_position_inside[1];
        if (pos < 0) t->legend_position = CC_LEGEND_INSIDE;
    }
    if (a->legend_byrow >= 0) t->legend_byrow = a->legend_byrow != 0;
    if (a->legend_direction)
        t->legend_direction = strcmp(a->legend_direction, "horizontal") == 0 ? 2
                              : strcmp(a->legend_direction, "vertical") == 0 ? 1
                                                                              : 0;
    if (a->plot_title_position) t->title_position_plot = strcmp(a->plot_title_position, "plot") == 0;
    if (a->plot_caption_position) t->caption_position_plot = strcmp(a->plot_caption_position, "plot") == 0;
    if (given(a->legend_key_size)) t->legend_key_size = a->legend_key_size;
    if (given(a->legend_spacing)) t->legend_spacing = a->legend_spacing;
    if (given(a->legend_box_spacing)) t->legend_box_spacing = a->legend_box_spacing;
    if (given(a->axis_ticks_length)) t->axis_ticks_length = a->axis_ticks_length;
    for (int k = 0; k < 4; k++) {
        if (given(a->plot_margin[k])) t->plot_margin[k] = a->plot_margin[k];
        if (given(a->legend_margin[k])) t->legend_margin[k] = a->legend_margin[k];
    }
    return 0;
}
