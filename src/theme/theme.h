/*
 * Themes: elements, inheritance and the built-in complete themes
 * (ggplot2's theme system).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_THEME_THEME_H
#define CY_THEME_THEME_H

#include "cyplot.h"
#include "raster/color.h"
#include "raster/fonts.h"

/* Theme elements, with ggplot2's names. */
typedef enum {
    CY_EL_LINE, CY_EL_RECT, CY_EL_TEXT, CY_EL_TITLE,
    CY_EL_AXIS_LINE, CY_EL_AXIS_LINE_X, CY_EL_AXIS_LINE_Y,
    CY_EL_AXIS_TEXT, CY_EL_AXIS_TEXT_X, CY_EL_AXIS_TEXT_Y,
    CY_EL_AXIS_TICKS, CY_EL_AXIS_TICKS_X, CY_EL_AXIS_TICKS_Y,
    CY_EL_AXIS_TITLE, CY_EL_AXIS_TITLE_X, CY_EL_AXIS_TITLE_Y,
    CY_EL_LEGEND_BACKGROUND, CY_EL_LEGEND_KEY, CY_EL_LEGEND_TEXT, CY_EL_LEGEND_TITLE,
    CY_EL_PANEL_BACKGROUND, CY_EL_PANEL_BORDER,
    CY_EL_PANEL_GRID, CY_EL_PANEL_GRID_MAJOR, CY_EL_PANEL_GRID_MINOR,
    CY_EL_PANEL_GRID_MAJOR_X, CY_EL_PANEL_GRID_MAJOR_Y,
    CY_EL_PANEL_GRID_MINOR_X, CY_EL_PANEL_GRID_MINOR_Y,
    CY_EL_PLOT_BACKGROUND, CY_EL_PLOT_TITLE, CY_EL_PLOT_SUBTITLE, CY_EL_PLOT_CAPTION, CY_EL_PLOT_TAG,
    CY_EL_STRIP_BACKGROUND, CY_EL_STRIP_TEXT, CY_EL_STRIP_TEXT_X, CY_EL_STRIP_TEXT_Y,
    CY_EL_COUNT
} cy_el_id;

typedef enum { CY_KIND_LINE = 1, CY_KIND_RECT = 2, CY_KIND_TEXT = 3 } cy_el_kind;

/* Property bits of a theme element. */
enum {
    CY_P_COLOUR = 1 << 0, CY_P_FILL = 1 << 1, CY_P_SIZE = 1 << 2, CY_P_LINEWIDTH = 1 << 3,
    CY_P_LINETYPE = 1 << 4, CY_P_FACE = 1 << 5, CY_P_HJUST = 1 << 6, CY_P_VJUST = 1 << 7,
    CY_P_ANGLE = 1 << 8, CY_P_LINEHEIGHT = 1 << 9, CY_P_MARGIN = 1 << 10, CY_P_LINEEND = 1 << 11
};

/* A (partial) element as stored in a theme. Unset properties inherit. */
typedef struct {
    int defined;        /* 0: the element is NULL (inherits everything) */
    int blank;          /* element_blank() */
    int inherit_blank;  /* blank when a parent is blank (complete themes) */
    unsigned set;       /* CY_P_* bits */
    cy_rgba colour, fill;
    double size;        /* points; relative when size_rel */
    int size_rel;
    double linewidth;   /* ggplot linewidth units (mm); relative when lw_rel */
    int lw_rel;
    char linetype[16];
    int lineend;        /* 0 butt, 1 round, 2 square */
    cy_font_face face;
    double hjust, vjust, angle, lineheight;
    double margin[4];   /* t, r, b, l in points */
} cy_element;

/* Resolved elements (all properties known). */
typedef struct {
    int blank;
    cy_font_face face;
    cy_rgba colour;
    double size, hjust, vjust, angle, lineheight;
    double margin[4];
} cy_text_el;

typedef struct {
    int blank;
    cy_rgba colour;
    double linewidth;
    char linetype[16];
    int lineend;
} cy_line_el;

typedef struct {
    int blank;
    cy_rgba fill, colour;
    double linewidth;
    char linetype[16];
} cy_rect_el;

typedef enum {
    CY_LEGEND_RIGHT, CY_LEGEND_LEFT, CY_LEGEND_TOP, CY_LEGEND_BOTTOM, CY_LEGEND_NONE,
    CY_LEGEND_INSIDE
} cy_legend_pos;

/* plot.tag.position and plot.tag.location */
enum { CY_TAG_TOPLEFT, CY_TAG_TOP, CY_TAG_TOPRIGHT, CY_TAG_LEFT, CY_TAG_RIGHT,
       CY_TAG_BOTTOMLEFT, CY_TAG_BOTTOM, CY_TAG_BOTTOMRIGHT };
enum { CY_TAG_LOC_MARGIN, CY_TAG_LOC_PLOT, CY_TAG_LOC_PANEL };

typedef struct {
    cy_element el[CY_EL_COUNT];
    double base_size;
    /* settings (points unless noted) */
    double axis_ticks_length;
    double legend_key_size;
    double legend_key_spacing;
    double legend_spacing;
    double legend_box_spacing;
    double legend_margin[4];
    cy_legend_pos legend_position;
    double legend_inside[2];      /* npc position of an inside legend */
    int legend_direction;         /* 0 auto, 1 vertical, 2 horizontal */
    int legend_byrow;             /* legend keys fill rows first */
    double plot_margin[4];
    int title_position_plot;      /* plot.title.position = "plot" */
    int caption_position_plot;    /* plot.caption.position = "plot" */
    int tag_position;             /* plot.tag.position: CY_TAG_* */
    double tag_xy[2];             /* ... or a point in npc (NaN: none) */
    int tag_location;             /* plot.tag.location: CY_TAG_LOC_*, or -1 (default) */
    double panel_spacing;
    /* ggplot2 4.0: the colours the theme and the geom defaults derive from */
    cy_rgba ink, paper, accent;
} cy_theme;

/* ink, paper and accent of a complete theme (NULL: black, white, #3366FF) */
typedef struct {
    cy_rgba ink, paper, accent;
} cy_ink;

/* scales::col_mix(): a * (1 - amount) + b * amount on 0-255 RGBA, rounded */
cy_rgba cy_col_mix(cy_rgba a, cy_rgba b, double amount);

/* A colour spec of the theme: "ink", "paper", "accent", "mix:<amount>"
 * (col_mix(ink, paper, amount)), else a colour name or "NA". */
cy_rgba cy_theme_spec(const cy_theme *t, const char *spec);

cy_el_kind cy_el_kind_of(cy_el_id id);
cy_el_id cy_el_parent(cy_el_id id); /* CY_EL_COUNT for roots */
const char *cy_el_name(cy_el_id id);

/* Resolution through the inheritance tree (ggplot2's calc_element). */
cy_text_el cy_theme_text(const cy_theme *t, cy_el_id id);
cy_line_el cy_theme_line(const cy_theme *t, cy_el_id id);
cy_rect_el cy_theme_rect(const cy_theme *t, cy_el_id id);

/* Applies theme() overrides (merge semantics). 0, or -1 with `err` set. */
int cy_theme_apply(cy_theme *t, const CyThemeArgs *a, char *err, size_t errsz);

/* Element constructors for theme definitions. */
cy_element cy_el_blank(void);

/* Complete themes, as in ggplot2 4.0 (base_line_size = base_rect_size =
 * base_size / 22 unless given; element colours mixed from ink and paper). */
void cy_theme_grey(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink);
void cy_theme_bw(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                 const cy_ink *ink);
void cy_theme_minimal(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cy_ink *ink);
void cy_theme_classic(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                      const cy_ink *ink);
void cy_theme_light(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                    const cy_ink *ink);
void cy_theme_dark(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink);
void cy_theme_void(cy_theme *t, double base_size, double base_line_size, double base_rect_size,
                   const cy_ink *ink);

#endif /* CY_THEME_THEME_H */
