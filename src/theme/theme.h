/*
 * Themes: elements, inheritance and the built-in complete themes
 * (ggplot2's theme system).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_THEME_THEME_H
#define CC_THEME_THEME_H

#include "ccplot.h"
#include "raster/color.h"
#include "raster/fonts.h"

/* Theme elements, with ggplot2's names. */
typedef enum {
    CC_EL_LINE, CC_EL_RECT, CC_EL_TEXT, CC_EL_TITLE,
    CC_EL_AXIS_LINE, CC_EL_AXIS_LINE_X, CC_EL_AXIS_LINE_Y,
    CC_EL_AXIS_TEXT, CC_EL_AXIS_TEXT_X, CC_EL_AXIS_TEXT_Y,
    CC_EL_AXIS_TICKS, CC_EL_AXIS_TICKS_X, CC_EL_AXIS_TICKS_Y,
    CC_EL_AXIS_TITLE, CC_EL_AXIS_TITLE_X, CC_EL_AXIS_TITLE_Y,
    CC_EL_LEGEND_BACKGROUND, CC_EL_LEGEND_KEY, CC_EL_LEGEND_TEXT, CC_EL_LEGEND_TITLE,
    CC_EL_PANEL_BACKGROUND, CC_EL_PANEL_BORDER,
    CC_EL_PANEL_GRID, CC_EL_PANEL_GRID_MAJOR, CC_EL_PANEL_GRID_MINOR,
    CC_EL_PANEL_GRID_MAJOR_X, CC_EL_PANEL_GRID_MAJOR_Y,
    CC_EL_PANEL_GRID_MINOR_X, CC_EL_PANEL_GRID_MINOR_Y,
    CC_EL_PLOT_BACKGROUND, CC_EL_PLOT_TITLE, CC_EL_PLOT_SUBTITLE, CC_EL_PLOT_CAPTION,
    CC_EL_STRIP_BACKGROUND, CC_EL_STRIP_TEXT, CC_EL_STRIP_TEXT_X, CC_EL_STRIP_TEXT_Y,
    CC_EL_COUNT
} cc_el_id;

typedef enum { CC_KIND_LINE = 1, CC_KIND_RECT = 2, CC_KIND_TEXT = 3 } cc_el_kind;

/* Property bits of a theme element. */
enum {
    CC_P_COLOUR = 1 << 0, CC_P_FILL = 1 << 1, CC_P_SIZE = 1 << 2, CC_P_LINEWIDTH = 1 << 3,
    CC_P_LINETYPE = 1 << 4, CC_P_FACE = 1 << 5, CC_P_HJUST = 1 << 6, CC_P_VJUST = 1 << 7,
    CC_P_ANGLE = 1 << 8, CC_P_LINEHEIGHT = 1 << 9, CC_P_MARGIN = 1 << 10, CC_P_LINEEND = 1 << 11
};

/* A (partial) element as stored in a theme. Unset properties inherit. */
typedef struct {
    int defined;        /* 0: the element is NULL (inherits everything) */
    int blank;          /* element_blank() */
    int inherit_blank;  /* blank when a parent is blank (complete themes) */
    unsigned set;       /* CC_P_* bits */
    cc_rgba colour, fill;
    double size;        /* points; relative when size_rel */
    int size_rel;
    double linewidth;   /* ggplot linewidth units (mm); relative when lw_rel */
    int lw_rel;
    char linetype[16];
    int lineend;        /* 0 butt, 1 round, 2 square */
    cc_font_face face;
    double hjust, vjust, angle, lineheight;
    double margin[4];   /* t, r, b, l in points */
} cc_element;

/* Resolved elements (all properties known). */
typedef struct {
    int blank;
    cc_font_face face;
    cc_rgba colour;
    double size, hjust, vjust, angle, lineheight;
    double margin[4];
} cc_text_el;

typedef struct {
    int blank;
    cc_rgba colour;
    double linewidth;
    char linetype[16];
    int lineend;
} cc_line_el;

typedef struct {
    int blank;
    cc_rgba fill, colour;
    double linewidth;
    char linetype[16];
} cc_rect_el;

typedef enum {
    CC_LEGEND_RIGHT, CC_LEGEND_LEFT, CC_LEGEND_TOP, CC_LEGEND_BOTTOM, CC_LEGEND_NONE,
    CC_LEGEND_INSIDE
} cc_legend_pos;

typedef struct {
    cc_element el[CC_EL_COUNT];
    double base_size;
    /* settings (points unless noted) */
    double axis_ticks_length;
    double legend_key_size;
    double legend_key_spacing;
    double legend_spacing;
    double legend_box_spacing;
    double legend_margin[4];
    cc_legend_pos legend_position;
    double legend_inside[2];      /* npc position of an inside legend */
    int legend_direction;         /* 0 auto, 1 vertical, 2 horizontal */
    int legend_byrow;             /* legend keys fill rows first */
    double plot_margin[4];
    int title_position_plot;      /* plot.title.position = "plot" */
    int caption_position_plot;    /* plot.caption.position = "plot" */
    double panel_spacing;
    /* ggplot2 4.0: the colours the theme and the geom defaults derive from */
    cc_rgba ink, paper, accent;
} cc_theme;

/* ink, paper and accent of a complete theme (NULL: black, white, #3366FF) */
typedef struct {
    cc_rgba ink, paper, accent;
} cc_ink;

/* scales::col_mix(): a * (1 - amount) + b * amount on 0-255 RGBA, rounded */
cc_rgba cc_col_mix(cc_rgba a, cc_rgba b, double amount);

/* A colour spec of the theme: "ink", "paper", "accent", "mix:<amount>"
 * (col_mix(ink, paper, amount)), else a colour name or "NA". */
cc_rgba cc_theme_spec(const cc_theme *t, const char *spec);

cc_el_kind cc_el_kind_of(cc_el_id id);
cc_el_id cc_el_parent(cc_el_id id); /* CC_EL_COUNT for roots */
const char *cc_el_name(cc_el_id id);

/* Resolution through the inheritance tree (ggplot2's calc_element). */
cc_text_el cc_theme_text(const cc_theme *t, cc_el_id id);
cc_line_el cc_theme_line(const cc_theme *t, cc_el_id id);
cc_rect_el cc_theme_rect(const cc_theme *t, cc_el_id id);

/* Applies theme() overrides (merge semantics). 0, or -1 with `err` set. */
int cc_theme_apply(cc_theme *t, const CcThemeArgs *a, char *err, size_t errsz);

/* Element constructors for theme definitions. */
cc_element cc_el_blank(void);

/* Complete themes, as in ggplot2 4.0 (base_line_size = base_rect_size =
 * base_size / 22 unless given; element colours mixed from ink and paper). */
void cc_theme_grey(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink);
void cc_theme_bw(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                 const cc_ink *ink);
void cc_theme_minimal(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cc_ink *ink);
void cc_theme_classic(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cc_ink *ink);
void cc_theme_light(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                    const cc_ink *ink);
void cc_theme_dark(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink);
void cc_theme_void(cc_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cc_ink *ink);

#endif /* CC_THEME_THEME_H */
