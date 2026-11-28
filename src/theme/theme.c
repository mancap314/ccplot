/* SPDX-License-Identifier: MIT */
#include "theme/theme.h"

#include <math.h>
#include <stdio.h>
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

static void margin(cc_element *e, double t_, double r_, double b_, double l_)
{
    e->margin[0] = t_, e->margin[1] = r_, e->margin[2] = b_, e->margin[3] = l_;
    e->set |= CC_P_MARGIN;
}

static double def(double v, double d) { return v == v && v > 0 ? v : d; }

/* ------------------------------------------------------------------------ */
/* Complete themes (values of ggplot2 3.5)                                   */
/* ------------------------------------------------------------------------ */

void cc_theme_grey(cc_theme *t, double base_size, double base_line_size, double base_rect_size)
{
    memset(t, 0, sizeof *t);
    double bs = def(base_size, 11);
    double bl = def(base_line_size, bs / 22), br = def(base_rect_size, bs / 22);
    double h = bs / 2; /* half_line */
    t->base_size = bs;
    cc_element *e;

    e = put(t, CC_EL_LINE); colour(e, "black"); lw(e, bl);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CC_P_LINETYPE | CC_P_LINEEND;
    e = put(t, CC_EL_RECT); fill(e, "white"); colour(e, "black"); lw(e, br);
    snprintf(e->linetype, sizeof e->linetype, "solid"); e->set |= CC_P_LINETYPE;
    e = put(t, CC_EL_TEXT); e->face = CC_FACE_PLAIN; e->set |= CC_P_FACE; colour(e, "black");
    size(e, bs); e->lineheight = 0.9; e->set |= CC_P_LINEHEIGHT; hjust(e, 0.5); vjust(e, 0.5);
    angle(e, 0); margin(e, 0, 0, 0, 0);

    blank(t, CC_EL_AXIS_LINE);
    e = put(t, CC_EL_AXIS_TEXT); size_rel(e, 0.8); colour(e, "grey30");
    e = put(t, CC_EL_AXIS_TEXT_X); margin(e, 0.8 * h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CC_EL_AXIS_TEXT_Y); margin(e, 0, 0.8 * h / 2, 0, 0); hjust(e, 1);
    e = put(t, CC_EL_AXIS_TICKS); colour(e, "grey20");
    e = put(t, CC_EL_AXIS_TITLE_X); margin(e, h / 2, 0, 0, 0); vjust(e, 1);
    e = put(t, CC_EL_AXIS_TITLE_Y); angle(e, 90); margin(e, 0, h / 2, 0, 0); vjust(e, 1);

    e = put(t, CC_EL_LEGEND_BACKGROUND); colour(e, "NA");
    e = put(t, CC_EL_LEGEND_TEXT); size_rel(e, 0.8);
    e = put(t, CC_EL_LEGEND_TITLE); hjust(e, 0);

    e = put(t, CC_EL_PANEL_BACKGROUND); fill(e, "grey92"); colour(e, "NA");
    blank(t, CC_EL_PANEL_BORDER);
    e = put(t, CC_EL_PANEL_GRID); colour(e, "white");
    e = put(t, CC_EL_PANEL_GRID_MINOR); lw_rel(e, 0.5);

    e = put(t, CC_EL_STRIP_BACKGROUND); fill(e, "grey85"); colour(e, "NA");
    e = put(t, CC_EL_STRIP_TEXT); colour(e, "grey10"); size_rel(e, 0.8);
    margin(e, 0.8 * h, 0.8 * h, 0.8 * h, 0.8 * h);
    e = put(t, CC_EL_STRIP_TEXT_Y); angle(e, -90);

    e = put(t, CC_EL_PLOT_BACKGROUND); colour(e, "white");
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
