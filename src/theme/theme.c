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
    cy_el_kind kind;
    cy_el_id parent;
} TREE[CY_EL_COUNT] = {
    [CY_EL_LINE] = { "line", CY_KIND_LINE, CY_EL_COUNT },
    [CY_EL_RECT] = { "rect", CY_KIND_RECT, CY_EL_COUNT },
    [CY_EL_TEXT] = { "text", CY_KIND_TEXT, CY_EL_COUNT },
    [CY_EL_TITLE] = { "title", CY_KIND_TEXT, CY_EL_TEXT },
    [CY_EL_AXIS_LINE] = { "axis.line", CY_KIND_LINE, CY_EL_LINE },
    [CY_EL_AXIS_LINE_X] = { "axis.line.x", CY_KIND_LINE, CY_EL_AXIS_LINE },
    [CY_EL_AXIS_LINE_Y] = { "axis.line.y", CY_KIND_LINE, CY_EL_AXIS_LINE },
    [CY_EL_AXIS_TEXT] = { "axis.text", CY_KIND_TEXT, CY_EL_TEXT },
    [CY_EL_AXIS_TEXT_X] = { "axis.text.x", CY_KIND_TEXT, CY_EL_AXIS_TEXT },
    [CY_EL_AXIS_TEXT_Y] = { "axis.text.y", CY_KIND_TEXT, CY_EL_AXIS_TEXT },
    [CY_EL_AXIS_TICKS] = { "axis.ticks", CY_KIND_LINE, CY_EL_LINE },
    [CY_EL_AXIS_TICKS_X] = { "axis.ticks.x", CY_KIND_LINE, CY_EL_AXIS_TICKS },
    [CY_EL_AXIS_TICKS_Y] = { "axis.ticks.y", CY_KIND_LINE, CY_EL_AXIS_TICKS },
    [CY_EL_AXIS_TITLE] = { "axis.title", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_AXIS_TITLE_X] = { "axis.title.x", CY_KIND_TEXT, CY_EL_AXIS_TITLE },
    [CY_EL_AXIS_TITLE_Y] = { "axis.title.y", CY_KIND_TEXT, CY_EL_AXIS_TITLE },
    [CY_EL_LEGEND_BACKGROUND] = { "legend.background", CY_KIND_RECT, CY_EL_RECT },
    /* ggplot2 3.5: legend keys inherit from the panel background */
    [CY_EL_LEGEND_KEY] = { "legend.key", CY_KIND_RECT, CY_EL_PANEL_BACKGROUND },
    [CY_EL_LEGEND_TEXT] = { "legend.text", CY_KIND_TEXT, CY_EL_TEXT },
    [CY_EL_LEGEND_TITLE] = { "legend.title", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_PANEL_BACKGROUND] = { "panel.background", CY_KIND_RECT, CY_EL_RECT },
    [CY_EL_PANEL_BORDER] = { "panel.border", CY_KIND_RECT, CY_EL_RECT },
    [CY_EL_PANEL_GRID] = { "panel.grid", CY_KIND_LINE, CY_EL_LINE },
    [CY_EL_PANEL_GRID_MAJOR] = { "panel.grid.major", CY_KIND_LINE, CY_EL_PANEL_GRID },
    [CY_EL_PANEL_GRID_MINOR] = { "panel.grid.minor", CY_KIND_LINE, CY_EL_PANEL_GRID },
    [CY_EL_PANEL_GRID_MAJOR_X] = { "panel.grid.major.x", CY_KIND_LINE, CY_EL_PANEL_GRID_MAJOR },
    [CY_EL_PANEL_GRID_MAJOR_Y] = { "panel.grid.major.y", CY_KIND_LINE, CY_EL_PANEL_GRID_MAJOR },
    [CY_EL_PANEL_GRID_MINOR_X] = { "panel.grid.minor.x", CY_KIND_LINE, CY_EL_PANEL_GRID_MINOR },
    [CY_EL_PANEL_GRID_MINOR_Y] = { "panel.grid.minor.y", CY_KIND_LINE, CY_EL_PANEL_GRID_MINOR },
    [CY_EL_PLOT_BACKGROUND] = { "plot.background", CY_KIND_RECT, CY_EL_RECT },
    [CY_EL_PLOT_TITLE] = { "plot.title", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_PLOT_SUBTITLE] = { "plot.subtitle", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_PLOT_CAPTION] = { "plot.caption", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_PLOT_TAG] = { "plot.tag", CY_KIND_TEXT, CY_EL_TITLE },
    [CY_EL_STRIP_BACKGROUND] = { "strip.background", CY_KIND_RECT, CY_EL_RECT },
    [CY_EL_STRIP_TEXT] = { "strip.text", CY_KIND_TEXT, CY_EL_TEXT },
    [CY_EL_STRIP_TEXT_X] = { "strip.text.x", CY_KIND_TEXT, CY_EL_STRIP_TEXT },
    [CY_EL_STRIP_TEXT_Y] = { "strip.text.y", CY_KIND_TEXT, CY_EL_STRIP_TEXT },
};

cy_el_kind cy_el_kind_of(cy_el_id id) { return TREE[id].kind; }
cy_el_id cy_el_parent(cy_el_id id) { return TREE[id].parent; }
const char *cy_el_name(cy_el_id id) { return TREE[id].name; }

/* ------------------------------------------------------------------------ */
/* Resolution (ggplot2's calc_element / combine_elements)                    */
/* ------------------------------------------------------------------------ */

static cy_element calc(const cy_theme *t, cy_el_id id)
{
    const cy_element *e = &t->el[id];
    if (e->defined && e->blank) return *e;
    cy_el_id p = TREE[id].parent;
    cy_element parent;
    memset(&parent, 0, sizeof parent);
    if (p != CY_EL_COUNT) parent = calc(t, p);
    if (!e->defined) return parent; /* NULL: everything from the parents */
    if (p == CY_EL_COUNT || !parent.defined) return *e;
    if (parent.blank) {
        if (e->inherit_blank) return parent; /* blank propagates */
        return *e;                           /* keeps only its own props */
    }
    cy_element m = *e;
    unsigned miss = parent.set & ~e->set;
    if (miss & CY_P_COLOUR) m.colour = parent.colour;
    if (miss & CY_P_FILL) m.fill = parent.fill;
    if (miss & CY_P_LINETYPE) memcpy(m.linetype, parent.linetype, sizeof m.linetype);
    if (miss & CY_P_LINEEND) m.lineend = parent.lineend;
    if (miss & CY_P_FACE) m.face = parent.face;
    if (miss & CY_P_HJUST) m.hjust = parent.hjust;
    if (miss & CY_P_VJUST) m.vjust = parent.vjust;
    if (miss & CY_P_ANGLE) m.angle = parent.angle;
    if (miss & CY_P_LINEHEIGHT) m.lineheight = parent.lineheight;
    if (miss & CY_P_MARGIN) memcpy(m.margin, parent.margin, sizeof m.margin);
    /* sizes: absolute from the parent, or relative to it (rel()) */
    if (!(e->set & CY_P_SIZE)) {
        if (parent.set & CY_P_SIZE) m.size = parent.size, m.size_rel = 0;
    } else if (e->size_rel && (parent.set & CY_P_SIZE)) {
        m.size = e->size * parent.size;
        m.size_rel = 0;
    }
    if (!(e->set & CY_P_LINEWIDTH)) {
        if (parent.set & CY_P_LINEWIDTH) m.linewidth = parent.linewidth, m.lw_rel = 0;
    } else if (e->lw_rel && (parent.set & CY_P_LINEWIDTH)) {
        m.linewidth = e->linewidth * parent.linewidth;
        m.lw_rel = 0;
    }
    m.set = e->set | parent.set;
    return m;
}

static cy_rgba black(void) { return cy_rgba8(0, 0, 0, 255); }

cy_text_el cy_theme_text(const cy_theme *t, cy_el_id id)
{
    cy_element e = calc(t, id);
    cy_text_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.face = e.set & CY_P_FACE ? e.face : CY_FACE_PLAIN;
    r.colour = e.set & CY_P_COLOUR ? e.colour : black();
    r.size = e.set & CY_P_SIZE && !e.size_rel ? e.size : t->base_size;
    r.hjust = e.set & CY_P_HJUST ? e.hjust : 0.5;
    r.vjust = e.set & CY_P_VJUST ? e.vjust : 0.5;
    r.angle = e.set & CY_P_ANGLE ? e.angle : 0;
    r.lineheight = e.set & CY_P_LINEHEIGHT ? e.lineheight : 0.9;
    if (e.set & CY_P_MARGIN) memcpy(r.margin, e.margin, sizeof r.margin);
    return r;
}

cy_line_el cy_theme_line(const cy_theme *t, cy_el_id id)
{
    cy_element e = calc(t, id);
    cy_line_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.colour = e.set & CY_P_COLOUR ? e.colour : black();
    r.linewidth = e.set & CY_P_LINEWIDTH && !e.lw_rel ? e.linewidth : t->base_size / 22;
    snprintf(r.linetype, sizeof r.linetype, "%s", e.set & CY_P_LINETYPE ? e.linetype : "solid");
    r.lineend = e.set & CY_P_LINEEND ? e.lineend : 0;
    return r;
}

cy_rect_el cy_theme_rect(const cy_theme *t, cy_el_id id)
{
    cy_element e = calc(t, id);
    cy_rect_el r;
    memset(&r, 0, sizeof r);
    r.blank = e.blank || !e.defined;
    r.fill = e.set & CY_P_FILL ? e.fill : cy_rgba8(255, 255, 255, 255);
    r.colour = e.set & CY_P_COLOUR ? e.colour : black();
    r.linewidth = e.set & CY_P_LINEWIDTH && !e.lw_rel ? e.linewidth : t->base_size / 22;
    snprintf(r.linetype, sizeof r.linetype, "%s", e.set & CY_P_LINETYPE ? e.linetype : "solid");
    return r;
}

/* ------------------------------------------------------------------------ */
/* Builders for theme definitions                                            */
/* ------------------------------------------------------------------------ */

cy_element cy_el_blank(void)
{
    cy_element e;
    memset(&e, 0, sizeof e);
    e.defined = 1;
    e.blank = 1;
    e.inherit_blank = 1;
    return e;
}

/* Replaces element `id` with an empty element (ggplot's %+replace%). */
static cy_element *put(cy_theme *t, cy_el_id id)
{
    cy_element *e = &t->el[id];
    memset(e, 0, sizeof *e);
    e->defined = 1;
    e->inherit_blank = 1; /* elements of complete themes */
    return e;
}

static void blank(cy_theme *t, cy_el_id id) { t->el[id] = cy_el_blank(); }

static void colour(cy_element *e, const char *c)
{
    cy_color_parse(c, &e->colour);
    e->set |= CY_P_COLOUR;
}

static void fill(cy_element *e, const char *c)
{
    cy_color_parse(c, &e->fill);
    e->set |= CY_P_FILL;
}

static void size(cy_element *e, double v) { e->size = v, e->size_rel = 0, e->set |= CY_P_SIZE; }
static void size_rel(cy_element *e, double f) { e->size = f, e->size_rel = 1, e->set |= CY_P_SIZE; }
static void lw(cy_element *e, double v) { e->linewidth = v, e->lw_rel = 0, e->set |= CY_P_LINEWIDTH; }
static void lw_rel(cy_element *e, double f) { e->linewidth = f, e->lw_rel = 1, e->set |= CY_P_LINEWIDTH; }
static void hjust(cy_element *e, double v) { e->hjust = v, e->set |= CY_P_HJUST; }
static void vjust(cy_element *e, double v) { e->vjust = v, e->set |= CY_P_VJUST; }
static void angle(cy_element *e, double v) { e->angle = v, e->set |= CY_P_ANGLE; }

static void colour_c(cy_element *e, cy_rgba c)
{
    e->colour = c;
    e->set |= CY_P_COLOUR;
}

static void fill_c(cy_element *e, cy_rgba c)
{
    e->fill = c;
    e->set |= CY_P_FILL;
}

static const cy_rgba NA_COLOUR = { 0, 0, 0, 0 };

cy_rgba cy_col_mix(cy_rgba a, cy_rgba b, double amount)
{
    float va[4] = { a.r, a.g, a.b, a.a }, vb[4] = { b.r, b.g, b.b, b.a }, r[4];
    for (int k = 0; k < 4; k++) {
        double v = (va[k] * 255.0) * (1 - amount) + (vb[k] * 255.0) * amount;
        r[k] = (float)(floor(v + 0.5) / 255.0);
    }
    cy_rgba c = { r[0], r[1], r[2], r[3] };
    return c;
}

cy_rgba cy_theme_spec(const cy_theme *t, const char *spec)
{
    cy_rgba c = NA_COLOUR;
    if (!spec) return c;
    if (!strcmp(spec, "ink")) return t->ink;
    if (!strcmp(spec, "paper")) return t->paper;
    if (!strcmp(spec, "accent")) return t->accent;
    if (!strncmp(spec, "mix:", 4)) return cy_col_mix(t->ink, t->paper, atof(spec + 4));
    cy_color_parse(spec, &c);
    return c;
}

/* ink, paper and accent into a fresh theme */
static void set_ink(cy_theme *t, const cy_ink *ink)
{
    if (ink) {
        t->ink = ink->ink, t->paper = ink->paper, t->accent = ink->accent;
    } else {
        t->ink = cy_rgba8(0, 0, 0, 255);
        t->paper = cy_rgba8(255, 255, 255, 255);
        t->accent = cy_rgba8(0x33, 0x66, 0xFF, 255);
    }
}

static cy_rgba mix(const cy_theme *t, double amount) { return cy_col_mix(t->ink, t->paper, amount); }

static void margin(cy_element *e, double t_, double r_, double b_, double l_)
{
    e->margin[0] = t_, e->margin[1] = r_, e->margin[2] = b_, e->margin[3] = l_;
    e->set |= CY_P_MARGIN;
}

static double def(double v, double d) { return v == v && v > 0 ? v : d; }

/* ------------------------------------------------------------------------ */
/* Complete themes (values of ggplot2 4.0)                                   */
/* ------------------------------------------------------------------------ */

void cy_theme_grey(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink)
{
    memset(t, 0, sizeof *t);
    double bs = def(base_size, 11);
    double bl = def(base_line_size, bs / 22), br = def(base_rect_size, bs / 22);
    double h = bs / 2; /* half_line */
    t->base_size = bs;
    set_ink(t, ink);
    cy_element *e;

    e = put(t, CY_EL_LINE); colour_c(e, t->ink); lw(e, bl);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CY_P_LINETYPE | CY_P_LINEEND;
    e = put(t, CY_EL_RECT); fill_c(e, t->paper); colour_c(e, t->ink); lw(e, br);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CY_P_LINETYPE;
    e = put(t, CY_EL_TEXT); e->face = CY_FACE_PLAIN; e->set |= CY_P_FACE; colour_c(e, t->ink);
    size(e, bs); e->lineheight = 0.9; e->set |= CY_P_LINEHEIGHT; hjust(e, 0.5); vjust(e, 0.5);
    angle(e, 0); margin(e, 0, 0, 0, 0);

    blank(t, CY_EL_AXIS_LINE);
    e = put(t, CY_EL_AXIS_TEXT); size_rel(e, 0.8); colour_c(e, mix(t, 0.302));
    e = put(t, CY_EL_AXIS_TEXT_X); margin(e, 0.8 * h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CY_EL_AXIS_TEXT_Y); margin(e, 0, 0.8 * h / 2, 0, 0); hjust(e, 1);
    e = put(t, CY_EL_AXIS_TICKS); colour_c(e, mix(t, 0.2));
    e = put(t, CY_EL_AXIS_TITLE_X); margin(e, h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CY_EL_AXIS_TITLE_Y); angle(e, 90); margin(e, 0, h / 2, 0, 0); vjust(e, 1);

    e = put(t, CY_EL_LEGEND_BACKGROUND); colour(e, "NA");
    e = put(t, CY_EL_LEGEND_TEXT); size_rel(e, 0.8);
    e = put(t, CY_EL_LEGEND_TITLE); hjust(e, 0);

    e = put(t, CY_EL_PANEL_BACKGROUND); fill_c(e, mix(t, 0.92)); colour(e, "NA");
    blank(t, CY_EL_PANEL_BORDER);
    e = put(t, CY_EL_PANEL_GRID); colour_c(e, t->paper);
    e = put(t, CY_EL_PANEL_GRID_MINOR); lw_rel(e, 0.5);

    e = put(t, CY_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.85)); colour(e, "NA");
    e = put(t, CY_EL_STRIP_TEXT); colour_c(e, mix(t, 0.1)); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
    e = put(t, CY_EL_STRIP_TEXT_Y); angle(e, -90);

    e = put(t, CY_EL_PLOT_BACKGROUND); colour_c(e, t->paper);
    e = put(t, CY_EL_PLOT_TITLE); size_rel(e, 1.2); hjust(e, 0); vjust(e, 1); margin(e, 0, 0, h, 0);
    e = put(t, CY_EL_PLOT_SUBTITLE); hjust(e, 0); vjust(e, 1); margin(e, 0, 0, h, 0);
    e = put(t, CY_EL_PLOT_CAPTION); size_rel(e, 0.8); hjust(e, 1); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CY_EL_PLOT_TAG); size_rel(e, 1.2); hjust(e, 0.5); vjust(e, 0.5);

    t->axis_ticks_length = h / 2;
    t->legend_key_size = 1.2 * 12 * 1.2; /* unit(1.2, "lines") at grid's fontsize 12 */
    t->legend_key_spacing = h;
    t->legend_spacing = 2 * h;
    t->legend_box_spacing = 2 * h;
    for (int k = 0; k < 4; k++) t->legend_margin[k] = h, t->plot_margin[k] = h;
    t->legend_position = CY_LEGEND_RIGHT;
    t->legend_inside[0] = t->legend_inside[1] = 0.5;
    t->panel_spacing = h;
    t->tag_position = CY_TAG_TOPLEFT;
    t->tag_xy[0] = t->tag_xy[1] = NAN;
    t->tag_location = -1;
}

/* theme_bw: theme_grey with a white panel, grey20 border, grey92 grid. */
void cy_theme_bw(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                 const cy_ink *ink)
{
    cy_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    cy_element *e;
    e = put(t, CY_EL_PANEL_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
    e = put(t, CY_EL_PANEL_BORDER); fill(e, "NA"); colour_c(e, mix(t, 0.2));
    e = put(t, CY_EL_PANEL_GRID); colour_c(e, mix(t, 0.92));
    e = put(t, CY_EL_PANEL_GRID_MINOR); lw_rel(e, 0.5);
    e = put(t, CY_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.851)); colour_c(e, mix(t, 0.2));
}

/* theme_minimal: theme_bw without ticks, backgrounds or border. */
void cy_theme_minimal(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cy_ink *ink)
{
    cy_theme_bw(t, base_size, base_line_size, base_rect_size, ink);
    cy_element *e;
    blank(t, CY_EL_AXIS_TICKS);
    e = put(t, CY_EL_AXIS_TEXT_X); margin(e, 0.45 * t->base_size, 0, 0, 0); vjust(e, 1);
    e = put(t, CY_EL_AXIS_TEXT_Y); margin(e, 0, 0.45 * t->base_size, 0, 0); hjust(e, 1);
    blank(t, CY_EL_LEGEND_BACKGROUND);
    blank(t, CY_EL_LEGEND_KEY);
    blank(t, CY_EL_PANEL_BACKGROUND);
    blank(t, CY_EL_PANEL_BORDER);
    blank(t, CY_EL_STRIP_BACKGROUND);
    e = put(t, CY_EL_PLOT_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
}

/* theme_classic: theme_bw with axis lines and no grid or border. */
void cy_theme_classic(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cy_ink *ink)
{
    cy_theme_bw(t, base_size, base_line_size, base_rect_size, ink);
    cy_element *e;
    blank(t, CY_EL_PANEL_BORDER);
    blank(t, CY_EL_PANEL_GRID_MAJOR);
    blank(t, CY_EL_PANEL_GRID_MINOR);
    e = put(t, CY_EL_AXIS_TEXT); size_rel(e, 0.8);
    put(t, CY_EL_AXIS_TICKS);
    e = put(t, CY_EL_AXIS_LINE); e->lineend = 2; e->set |= CY_P_LINEEND;
    e = put(t, CY_EL_STRIP_BACKGROUND); lw_rel(e, 2);
}

/* theme_light: light grey border, grid and ticks on a white panel. */
void cy_theme_light(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                    const cy_ink *ink)
{
    cy_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    double h = t->base_size / 2;
    cy_element *e;
    e = put(t, CY_EL_PANEL_BACKGROUND); fill_c(e, t->paper); colour(e, "NA");
    e = put(t, CY_EL_PANEL_BORDER); fill(e, "NA"); colour_c(e, mix(t, 0.702)); lw_rel(e, 1);
    e = put(t, CY_EL_PANEL_GRID); colour_c(e, mix(t, 0.871));
    e = put(t, CY_EL_PANEL_GRID_MAJOR); lw_rel(e, 0.5);
    e = put(t, CY_EL_PANEL_GRID_MINOR); lw_rel(e, 0.25);
    e = put(t, CY_EL_AXIS_TICKS); colour_c(e, mix(t, 0.702)); lw_rel(e, 0.5);
    e = put(t, CY_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.702)); colour(e, "NA");
    e = put(t, CY_EL_STRIP_TEXT); colour_c(e, t->paper); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
}

/* theme_dark: grey50 panel with darker grid lines. */
void cy_theme_dark(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink)
{
    cy_theme_grey(t, base_size, base_line_size, base_rect_size, ink);
    double h = t->base_size / 2;
    cy_element *e;
    e = put(t, CY_EL_PANEL_BACKGROUND); fill_c(e, mix(t, 0.499)); colour(e, "NA");
    e = put(t, CY_EL_PANEL_GRID); colour_c(e, mix(t, 0.42));
    e = put(t, CY_EL_PANEL_GRID_MAJOR); lw_rel(e, 0.5);
    e = put(t, CY_EL_PANEL_GRID_MINOR); lw_rel(e, 0.25);
    e = put(t, CY_EL_AXIS_TICKS); colour_c(e, mix(t, 0.2)); lw_rel(e, 0.5);
    e = put(t, CY_EL_STRIP_BACKGROUND); fill_c(e, mix(t, 0.15)); colour(e, "NA");
    e = put(t, CY_EL_STRIP_TEXT); colour_c(e, mix(t, 0.899)); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
}

/* theme_void: built from scratch; only text (titles, legend) remains. */
void cy_theme_void(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink)
{
    memset(t, 0, sizeof *t);
    double bs = def(base_size, 11), h = bs / 2;
    (void)base_line_size;
    (void)base_rect_size;
    t->base_size = bs;
    set_ink(t, ink);
    cy_element *e;
    blank(t, CY_EL_LINE);
    e = put(t, CY_EL_RECT); fill_c(e, t->paper); colour(e, "NA"); lw(e, 0);
    e->inherit_blank = 0;
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CY_P_LINETYPE;
    e = put(t, CY_EL_TEXT); e->face = CY_FACE_PLAIN; e->set |= CY_P_FACE; colour_c(e, t->ink);
    size(e, bs); e->lineheight = 0.9; e->set |= CY_P_LINEHEIGHT; hjust(e, 0.5); vjust(e, 0.5);
    angle(e, 0); margin(e, 0, 0, 0, 0);
    blank(t, CY_EL_AXIS_TEXT);
    blank(t, CY_EL_AXIS_TITLE);
    e = put(t, CY_EL_LEGEND_TEXT); size_rel(e, 0.8);
    e = put(t, CY_EL_LEGEND_TITLE); hjust(e, 0);
    e = put(t, CY_EL_STRIP_TEXT); size_rel(e, 0.8);
    e = put(t, CY_EL_PLOT_TITLE); size_rel(e, 1.2); hjust(e, 0); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CY_EL_PLOT_SUBTITLE); hjust(e, 0); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CY_EL_PLOT_CAPTION); size_rel(e, 0.8); hjust(e, 1); vjust(e, 1); margin(e, h, 0, 0, 0);
    e = put(t, CY_EL_PLOT_TAG); size_rel(e, 1.2); hjust(e, 0.5); vjust(e, 0.5);
    blank(t, CY_EL_LEGEND_BACKGROUND);
    blank(t, CY_EL_STRIP_BACKGROUND);
    blank(t, CY_EL_PANEL_BACKGROUND);
    blank(t, CY_EL_PANEL_BORDER);
    put(t, CY_EL_PLOT_BACKGROUND);
    t->axis_ticks_length = 0;
    t->legend_key_size = 1.2 * 12 * 1.2;
    t->legend_key_spacing = h;
    t->legend_spacing = h;                       /* spacing */
    t->legend_box_spacing = 0.2 * 72.27 / 2.54;  /* 0.2 cm */
    for (int k = 0; k < 4; k++) t->legend_margin[k] = 0, t->plot_margin[k] = 0;
    t->legend_position = CY_LEGEND_RIGHT;
    t->legend_inside[0] = t->legend_inside[1] = 0.5;
    t->panel_spacing = h;
    t->tag_position = CY_TAG_TOPLEFT;
    t->tag_xy[0] = t->tag_xy[1] = NAN;
    t->tag_location = -1;
}

/* ------------------------------------------------------------------------ */
/* theme() overrides (ggplot2's add_theme / merge_element)                  */
/* ------------------------------------------------------------------------ */

_Static_assert(offsetof(CyThemeArgs, strip_text_y) - offsetof(CyThemeArgs, line) ==
                   (CY_EL_COUNT - 1) * sizeof(CyElement),
               "CyThemeArgs elements must follow the theme tree order");

static int given(double v) { return v == v; }

static const char *const LEGEND_POS[6] = { "right", "left", "top", "bottom", "none", "inside" };

/* A user element converted to the internal form. */
static int convert(const CyElement *u, cy_el_id id, cy_element *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    out->defined = 1;
    out->inherit_blank = u->inherit_blank;
    if (u->kind_ == 4) {
        out->blank = 1;
        return 0;
    }
    int want = TREE[id].kind == CY_KIND_TEXT ? 1 : TREE[id].kind == CY_KIND_LINE ? 2 : 3;
    if (u->kind_ != want) {
        snprintf(err, errsz, "theme(): %s needs element_%s()", TREE[id].name,
                 want == 1 ? "text" : want == 2 ? "line" : "rect");
        return -1;
    }
    const char *col = u->colour ? u->colour : u->color;
    if (col) {
        if (cy_color_parse(col, &out->colour)) {
            snprintf(err, errsz, "theme(): %s: invalid colour \"%s\"", TREE[id].name, col);
            return -1;
        }
        out->set |= CY_P_COLOUR;
    }
    if (u->fill) {
        if (cy_color_parse(u->fill, &out->fill)) {
            snprintf(err, errsz, "theme(): %s: invalid fill \"%s\"", TREE[id].name, u->fill);
            return -1;
        }
        out->set |= CY_P_FILL;
    }
    if (given(u->size)) out->size = fabs(u->size), out->size_rel = u->size < 0, out->set |= CY_P_SIZE;
    if (given(u->linewidth))
        out->linewidth = fabs(u->linewidth), out->lw_rel = u->linewidth < 0, out->set |= CY_P_LINEWIDTH;
    if (given(u->hjust)) out->hjust = u->hjust, out->set |= CY_P_HJUST;
    if (given(u->vjust)) out->vjust = u->vjust, out->set |= CY_P_VJUST;
    if (given(u->angle)) out->angle = u->angle, out->set |= CY_P_ANGLE;
    if (given(u->lineheight)) out->lineheight = u->lineheight, out->set |= CY_P_LINEHEIGHT;
    if (given(u->margin[0]) || given(u->margin[1]) || given(u->margin[2]) || given(u->margin[3])) {
        for (int k = 0; k < 4; k++) out->margin[k] = given(u->margin[k]) ? u->margin[k] : 0;
        out->set |= CY_P_MARGIN;
    }
    if (u->linetype) {
        snprintf(out->linetype, sizeof out->linetype, "%s", u->linetype);
        out->set |= CY_P_LINETYPE;
    }
    if (u->lineend) {
        out->lineend = strcmp(u->lineend, "round") == 0 ? 1 : strcmp(u->lineend, "square") == 0 ? 2 : 0;
        out->set |= CY_P_LINEEND;
    }
    if (u->face) {
        const char *f = u->face;
        out->face = strcmp(f, "bold") == 0          ? CY_FACE_BOLD
                    : strcmp(f, "italic") == 0      ? CY_FACE_ITALIC
                    : strcmp(f, "bold.italic") == 0 ? CY_FACE_BOLD_ITALIC
                                                    : CY_FACE_PLAIN;
        out->set |= CY_P_FACE;
    }
    return 0;
}

/* merge_element(new, old): new's properties win, old fills the rest. */
static void merge_into(cy_element *old, const cy_element *nw)
{
    if (nw->blank || !old->defined || old->blank) {
        *old = *nw;
        return;
    }
    cy_element m = *old;
    unsigned s = nw->set;
    if (s & CY_P_COLOUR) m.colour = nw->colour;
    if (s & CY_P_FILL) m.fill = nw->fill;
    if (s & CY_P_SIZE) m.size = nw->size, m.size_rel = nw->size_rel;
    if (s & CY_P_LINEWIDTH) m.linewidth = nw->linewidth, m.lw_rel = nw->lw_rel;
    if (s & CY_P_LINETYPE) memcpy(m.linetype, nw->linetype, sizeof m.linetype);
    if (s & CY_P_LINEEND) m.lineend = nw->lineend;
    if (s & CY_P_FACE) m.face = nw->face;
    if (s & CY_P_HJUST) m.hjust = nw->hjust;
    if (s & CY_P_VJUST) m.vjust = nw->vjust;
    if (s & CY_P_ANGLE) m.angle = nw->angle;
    if (s & CY_P_LINEHEIGHT) m.lineheight = nw->lineheight;
    if (s & CY_P_MARGIN) memcpy(m.margin, nw->margin, sizeof m.margin);
    m.set |= s;
    m.inherit_blank = nw->inherit_blank;
    *old = m;
}

int cy_theme_apply(cy_theme *t, const CyThemeArgs *a, char *err, size_t errsz)
{
    const CyElement *els = &a->line;
    cy_element conv[CY_EL_COUNT];
    for (int id = 0; id < CY_EL_COUNT; id++) /* validate everything first */
        if (els[id].kind_ && convert(&els[id], (cy_el_id)id, &conv[id], err, errsz)) return -1;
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
    static const char *const TAG_POS[8] = { "topleft", "top", "topright", "left", "right",
                                            "bottomleft", "bottom", "bottomright" };
    static const char *const TAG_LOC[3] = { "margin", "plot", "panel" };
    int tag_pos = -1, tag_loc = -1;
    if (a->plot_tag_position) {
        for (int k = 0; k < 8; k++)
            if (strcmp(a->plot_tag_position, TAG_POS[k]) == 0) tag_pos = k;
        if (tag_pos < 0) {
            snprintf(err, errsz,
                     "theme(): plot_tag_position must be \"topleft\", \"top\", \"topright\", \"left\", "
                     "\"right\", \"bottomleft\", \"bottom\" or \"bottomright\", not \"%s\"",
                     a->plot_tag_position);
            return -1;
        }
    }
    if (a->plot_tag_location) {
        for (int k = 0; k < 3; k++)
            if (strcmp(a->plot_tag_location, TAG_LOC[k]) == 0) tag_loc = k;
        if (tag_loc < 0) {
            snprintf(err, errsz, "theme(): plot_tag_location must be \"margin\", \"plot\" or \"panel\", not \"%s\"",
                     a->plot_tag_location);
            return -1;
        }
    }
    int tag_xy = given(a->plot_tag_position_xy[0]) || given(a->plot_tag_position_xy[1]);
    if (tag_xy && !(given(a->plot_tag_position_xy[0]) && given(a->plot_tag_position_xy[1]))) {
        snprintf(err, errsz, "theme(): plot_tag_position_xy needs both x and y");
        return -1;
    }
    if (tag_xy && tag_loc == CY_TAG_LOC_MARGIN) {
        snprintf(err, errsz, "theme(): plot_tag_position_xy cannot be used with plot_tag_location = \"margin\"");
        return -1;
    }
    for (int id = 0; id < CY_EL_COUNT; id++)
        if (els[id].kind_) merge_into(&t->el[id], &conv[id]);
    if (tag_pos >= 0) t->tag_position = tag_pos, t->tag_xy[0] = t->tag_xy[1] = NAN;
    if (tag_xy) t->tag_xy[0] = a->plot_tag_position_xy[0], t->tag_xy[1] = a->plot_tag_position_xy[1];
    if (tag_loc >= 0) t->tag_location = tag_loc;
    if (pos >= 0) t->legend_position = (cy_legend_pos)pos;
    if (given(a->legend_position_inside[0]) && given(a->legend_position_inside[1])) {
        t->legend_inside[0] = a->legend_position_inside[0];
        t->legend_inside[1] = a->legend_position_inside[1];
        if (pos < 0) t->legend_position = CY_LEGEND_INSIDE;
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
