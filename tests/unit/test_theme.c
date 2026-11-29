/* SPDX-License-Identifier: MIT */
#include "theme/theme.h"
#include "test.h"

#include <string.h>

static void hex(cc_rgba c, char b[10]) { cc_color_to_hex(c, b); }

static void test_elements(void)
{
    /* kinds, names and the tree */
    CHECK_EQ_INT(cc_el_kind_of(CC_EL_AXIS_TEXT_X), CC_KIND_TEXT);
    CHECK_EQ_INT(cc_el_kind_of(CC_EL_PANEL_GRID_MINOR_Y), CC_KIND_LINE);
    CHECK_EQ_INT(cc_el_kind_of(CC_EL_LEGEND_KEY), CC_KIND_RECT);
    CHECK_STR_EQ(cc_el_name(CC_EL_AXIS_TITLE_Y), "axis.title.y");
    CHECK_EQ_INT(cc_el_parent(CC_EL_AXIS_TITLE_Y), CC_EL_AXIS_TITLE);
    CHECK_EQ_INT(cc_el_parent(CC_EL_AXIS_TITLE), CC_EL_TITLE);
    CHECK_EQ_INT(cc_el_parent(CC_EL_TITLE), CC_EL_TEXT);
    CHECK_EQ_INT(cc_el_parent(CC_EL_TEXT), CC_EL_COUNT);
    /* every element's ancestry ends at a root of the same kind */
    for (int id = 0; id < CC_EL_COUNT; id++) {
        cc_el_id p = (cc_el_id)id, last = p;
        int steps = 0;
        while (p != CC_EL_COUNT && steps < 10) last = p, p = cc_el_parent(p), steps++;
        CHECK(steps < 10);
        CHECK_EQ_INT(cc_el_kind_of(last), cc_el_kind_of((cc_el_id)id));
    }

    /* element_text / line / rect resolution and element_blank */
    cc_theme t;
    cc_theme_grey(&t, 11, CC_NA, CC_NA, NULL);
    char b[10];
    cc_line_el al = cc_theme_line(&t, CC_EL_AXIS_LINE_X); /* axis.line is blank */
    CHECK(al.blank);
    cc_rect_el pb = cc_theme_rect(&t, CC_EL_PANEL_BORDER);
    CHECK(pb.blank);
    cc_rect_el bg = cc_theme_rect(&t, CC_EL_PANEL_BACKGROUND);
    CHECK(!bg.blank);
    hex(bg.fill, b);   CHECK_STR_EQ(b, "#EBEBEB");   /* grey92 */
    hex(bg.colour, b); CHECK_STR_EQ(b, "#FFFFFF00"); /* NA */

    /* a user element (inherit.blank = FALSE) under a blank parent survives */
    t.el[CC_EL_AXIS_LINE_X] = t.el[CC_EL_LINE];
    t.el[CC_EL_AXIS_LINE_X].inherit_blank = 0;
    CHECK(!cc_theme_line(&t, CC_EL_AXIS_LINE_X).blank);
    /* ... whereas a complete-theme element (inherit.blank = TRUE) goes blank */
    t.el[CC_EL_AXIS_LINE_X].inherit_blank = 1;
    CHECK(cc_theme_line(&t, CC_EL_AXIS_LINE_X).blank);
}

static void test_inheritance_and_base_size(void)
{
    cc_theme t;
    char b[10];
    cc_theme_grey(&t, 11, CC_NA, CC_NA, NULL);
    /* axis.text.x <- axis.text (rel 0.8, grey30) <- text (11) */
    cc_text_el ax = cc_theme_text(&t, CC_EL_AXIS_TEXT_X);
    CHECK_NEAR(ax.size, 8.8, 1e-12);
    hex(ax.colour, b); CHECK_STR_EQ(b, "#4D4D4D");
    CHECK_NEAR(ax.vjust, 1, 0);
    CHECK_NEAR(ax.hjust, 0.5, 0);           /* from text */
    CHECK_NEAR(ax.margin[0], 2.2, 1e-12);   /* 0.8 * half_line / 2 */
    CHECK_EQ_INT(ax.face, CC_FACE_PLAIN);
    /* panel.grid.minor.x <- minor (rel 0.5) <- panel.grid (white) <- line */
    cc_line_el mg = cc_theme_line(&t, CC_EL_PANEL_GRID_MINOR_X);
    CHECK_NEAR(mg.linewidth, 0.25, 1e-12);
    hex(mg.colour, b); CHECK_STR_EQ(b, "#FFFFFF");
    /* nested rel(): a rel(0.5) child of rel(0.8) text */
    t.el[CC_EL_AXIS_TEXT_X].size = 0.5;
    t.el[CC_EL_AXIS_TEXT_X].size_rel = 1;
    t.el[CC_EL_AXIS_TEXT_X].set |= CC_P_SIZE;
    CHECK_NEAR(cc_theme_text(&t, CC_EL_AXIS_TEXT_X).size, 4.4, 1e-12);
    /* an absolute size cuts the chain */
    t.el[CC_EL_AXIS_TEXT_X].size = 9;
    t.el[CC_EL_AXIS_TEXT_X].size_rel = 0;
    CHECK_NEAR(cc_theme_text(&t, CC_EL_AXIS_TEXT_X).size, 9, 0);

    /* base_size scales everything relative; base_line_size the lines */
    cc_theme_grey(&t, 16, 1, CC_NA, NULL);
    CHECK_NEAR(cc_theme_text(&t, CC_EL_AXIS_TEXT_Y).size, 12.8, 1e-12);
    CHECK_NEAR(cc_theme_text(&t, CC_EL_PLOT_TITLE).size, 19.2, 1e-12);
    cc_text_el ay = cc_theme_text(&t, CC_EL_AXIS_TEXT_Y);
    CHECK_NEAR(ay.margin[1], 3.2, 1e-12);
    CHECK_NEAR(cc_theme_line(&t, CC_EL_PANEL_GRID_MAJOR).linewidth, 1, 0);
    CHECK_NEAR(cc_theme_line(&t, CC_EL_PANEL_GRID_MINOR).linewidth, 0.5, 0);
    CHECK_NEAR(cc_theme_rect(&t, CC_EL_RECT).linewidth, 16.0 / 22, 1e-12);
    CHECK_NEAR(t.axis_ticks_length, 4, 0);
    CHECK_NEAR(t.plot_margin[0], 8, 0);
}

TEST_MAIN(TEST_CASE(test_elements),
          TEST_CASE(test_inheritance_and_base_size))
