/* SPDX-License-Identifier: MIT */
#include "theme/theme.h"
#include "test.h"

#include <string.h>

static void hex(cy_rgba c, char b[10]) { cy_color_to_hex(c, b); }

static void test_elements(void)
{
    /* kinds, names and the tree */
    CHECK_EQ_INT(cy_el_kind_of(CY_EL_AXIS_TEXT_X), CY_KIND_TEXT);
    CHECK_EQ_INT(cy_el_kind_of(CY_EL_PANEL_GRID_MINOR_Y), CY_KIND_LINE);
    CHECK_EQ_INT(cy_el_kind_of(CY_EL_LEGEND_KEY), CY_KIND_RECT);
    CHECK_STR_EQ(cy_el_name(CY_EL_AXIS_TITLE_Y), "axis.title.y");
    CHECK_EQ_INT(cy_el_parent(CY_EL_AXIS_TITLE_Y), CY_EL_AXIS_TITLE);
    CHECK_EQ_INT(cy_el_parent(CY_EL_AXIS_TITLE), CY_EL_TITLE);
    CHECK_EQ_INT(cy_el_parent(CY_EL_TITLE), CY_EL_TEXT);
    CHECK_EQ_INT(cy_el_parent(CY_EL_TEXT), CY_EL_COUNT);
    /* every element's ancestry ends at a root of the same kind */
    for (int id = 0; id < CY_EL_COUNT; id++) {
        cy_el_id p = (cy_el_id)id, last = p;
        int steps = 0;
        while (p != CY_EL_COUNT && steps < 10) last = p, p = cy_el_parent(p), steps++;
        CHECK(steps < 10);
        CHECK_EQ_INT(cy_el_kind_of(last), cy_el_kind_of((cy_el_id)id));
    }

    /* element_text / line / rect resolution and element_blank */
    cy_theme t;
    cy_theme_grey(&t, 11, CY_NA, CY_NA, NULL);
    char b[10];
    cy_line_el al = cy_theme_line(&t, CY_EL_AXIS_LINE_X); /* axis.line is blank */
    CHECK(al.blank);
    cy_rect_el pb = cy_theme_rect(&t, CY_EL_PANEL_BORDER);
    CHECK(pb.blank);
    cy_rect_el bg = cy_theme_rect(&t, CY_EL_PANEL_BACKGROUND);
    CHECK(!bg.blank);
    hex(bg.fill, b);   CHECK_STR_EQ(b, "#EBEBEB");   /* grey92 */
    hex(bg.colour, b); CHECK_STR_EQ(b, "#FFFFFF00"); /* NA */

    /* a user element (inherit.blank = FALSE) under a blank parent survives */
    t.el[CY_EL_AXIS_LINE_X] = t.el[CY_EL_LINE];
    t.el[CY_EL_AXIS_LINE_X].inherit_blank = 0;
    CHECK(!cy_theme_line(&t, CY_EL_AXIS_LINE_X).blank);
    /* ... whereas a complete-theme element (inherit.blank = TRUE) goes blank */
    t.el[CY_EL_AXIS_LINE_X].inherit_blank = 1;
    CHECK(cy_theme_line(&t, CY_EL_AXIS_LINE_X).blank);
}

static void test_inheritance_and_base_size(void)
{
    cy_theme t;
    char b[10];
    cy_theme_grey(&t, 11, CY_NA, CY_NA, NULL);
    /* axis.text.x <- axis.text (rel 0.8, grey30) <- text (11) */
    cy_text_el ax = cy_theme_text(&t, CY_EL_AXIS_TEXT_X);
    CHECK_NEAR(ax.size, 8.8, 1e-12);
    hex(ax.colour, b); CHECK_STR_EQ(b, "#4D4D4D");
    CHECK_NEAR(ax.vjust, 1, 0);
    CHECK_NEAR(ax.hjust, 0.5, 0);           /* from text */
    CHECK_NEAR(ax.margin[0], 2.2, 1e-12);   /* 0.8 * half_line / 2 */
    CHECK_EQ_INT(ax.face, CY_FACE_PLAIN);
    /* panel.grid.minor.x <- minor (rel 0.5) <- panel.grid (white) <- line */
    cy_line_el mg = cy_theme_line(&t, CY_EL_PANEL_GRID_MINOR_X);
    CHECK_NEAR(mg.linewidth, 0.25, 1e-12);
    hex(mg.colour, b); CHECK_STR_EQ(b, "#FFFFFF");
    /* nested rel(): a rel(0.5) child of rel(0.8) text */
    t.el[CY_EL_AXIS_TEXT_X].size = 0.5;
    t.el[CY_EL_AXIS_TEXT_X].size_rel = 1;
    t.el[CY_EL_AXIS_TEXT_X].set |= CY_P_SIZE;
    CHECK_NEAR(cy_theme_text(&t, CY_EL_AXIS_TEXT_X).size, 4.4, 1e-12);
    /* an absolute size cuts the chain */
    t.el[CY_EL_AXIS_TEXT_X].size = 9;
    t.el[CY_EL_AXIS_TEXT_X].size_rel = 0;
    CHECK_NEAR(cy_theme_text(&t, CY_EL_AXIS_TEXT_X).size, 9, 0);

    /* base_size scales everything relative; base_line_size the lines */
    cy_theme_grey(&t, 16, 1, CY_NA, NULL);
    CHECK_NEAR(cy_theme_text(&t, CY_EL_AXIS_TEXT_Y).size, 12.8, 1e-12);
    CHECK_NEAR(cy_theme_text(&t, CY_EL_PLOT_TITLE).size, 19.2, 1e-12);
    cy_text_el ay = cy_theme_text(&t, CY_EL_AXIS_TEXT_Y);
    CHECK_NEAR(ay.margin[1], 3.2, 1e-12);
    CHECK_NEAR(cy_theme_line(&t, CY_EL_PANEL_GRID_MAJOR).linewidth, 1, 0);
    CHECK_NEAR(cy_theme_line(&t, CY_EL_PANEL_GRID_MINOR).linewidth, 0.5, 0);
    CHECK_NEAR(cy_theme_rect(&t, CY_EL_RECT).linewidth, 16.0 / 22, 1e-12);
    CHECK_NEAR(t.axis_ticks_length, 4, 0);
    CHECK_NEAR(t.plot_margin[0], 8, 0);
}

TEST_MAIN(TEST_CASE(test_elements),
          TEST_CASE(test_inheritance_and_base_size))
