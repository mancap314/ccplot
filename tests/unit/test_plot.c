/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "grammar/plot.h"
#include "test.h"

#include <string.h>

static int df_depth(void) { return cy_obj_stack_depth(&CY_DATAFRAME_TYPE); }

static void test_cyplot_entry_point(void)
{
    cyplot_clear_error();
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))->$$;
    REQUIRE(!cyplot_failed(p));
    cy_plot_impl *d = p->impl_;
    CHECK_EQ_INT(cy_df_nrow(d->data), 32);
    CHECK_STR_EQ(d->mapping.x, "wt");
    CHECK_STR_EQ(d->mapping.y, "mpg");
    CHECK_STR_EQ(d->mapping.colour, "factor(cyl)");
    CHECK_EQ_INT(d->nlayers, 0);
    CHECK_EQ_INT(d->expand, 1);
    cyplot_free(p);
    CHECK_EQ_INT(df_depth(), 0); /* the ephemeral mtcars went with the plot */

    /* no data, no mapping */
    p = cyplot();
    CHECK(!cyplot_failed(p));
    CHECK(p->impl_->data == NULL);
    cyplot_free(p);

    /* `color` is folded into `colour` */
    p = cyplot(NULL, aes(.color = "cyl"));
    CHECK_STR_EQ(p->impl_->mapping.colour, "cyl");
    cyplot_free(p);
}

static void test_shared_data_and_errors(void)
{
    cyplot_clear_error();
    DataFrame *df = df_new()->col_d("x", (double[]){ 1, 2, 3 }, 3)->$$;
    Plot *a = cyplot(df, aes("x"))->$$;
    Plot *b = cyplot(df, aes("x"))->$$;
    cyplot_free(a);
    cyplot_free(b);
    CHECK_EQ_INT(cy_df_nrow(df), 3); /* still alive: the user kept it */
    df_free(df);
    CHECK_EQ_INT(df_depth(), 0);

    /* a failed data frame makes the plot fail */
    DataFrame *bad = read_csv(.text = "a,b\n1\n");
    Plot *p = cyplot(bad, aes("a"))->$$;
    CHECK(cyplot_failed(p));
    CHECK(strstr(cyplot_last_error(), "header has 2 fields but line 2 has 1") != NULL); /* first error kept */
    cyplot_free(p);
    cyplot_clear_error();
}

static void test_aes_fields_and_merge(void)
{
    CyAes plot_map = aes("wt", "mpg", .colour = "cyl", .size = "hp");
    CyAes layer_map = aes(.y = "qsec", .color = "gear", .shape = "am", .label = "model");
    /* positional x, y */
    CHECK_STR_EQ(cy_aes_get(&plot_map, CY_A_X), "wt");
    CHECK_STR_EQ(cy_aes_get(&plot_map, CY_A_Y), "mpg");
    /* `color` is an alias of `colour` */
    CHECK_STR_EQ(cy_aes_get(&layer_map, CY_A_COLOUR), "gear");
    CHECK(cy_aes_get(&layer_map, CY_A_FILL) == NULL);

    /* inherit.aes = TRUE: layer entries win, plot entries fill the gaps */
    CyAes m = cy_aes_merge(&plot_map, &layer_map, 1);
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_X), "wt");
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_Y), "qsec");
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_COLOUR), "gear");
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_SIZE), "hp");
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_SHAPE), "am");
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_LABEL), "model");
    /* inherit.aes = FALSE: only the layer's own */
    m = cy_aes_merge(&plot_map, &layer_map, 0);
    CHECK(cy_aes_get(&m, CY_A_X) == NULL);
    CHECK(cy_aes_get(&m, CY_A_SIZE) == NULL);
    CHECK_STR_EQ(cy_aes_get(&m, CY_A_Y), "qsec");

    /* every aesthetic has its ggplot2 name and round-trips through copy */
    CyAes all = aes(.x = "a", .y = "b", .colour = "c", .fill = "d", .size = "e", .shape = "f",
                    .alpha = "g", .linetype = "h", .linewidth = "i", .group = "j", .label = "k",
                    .weight = "l", .xmin = "m", .xmax = "n", .ymin = "o", .ymax = "p", .xend = "q",
                    .yend = "r", .xintercept = "s", .yintercept = "t", .intercept = "u",
                    .slope = "v", .lower = "w", .middle = "x", .upper = "y", .z = "z", .subgroup = "{");
    CyAes copy = cy_aes_copy(&all);
    for (int id = 0; id < CY_A_MAPPABLE; id++) {
        char expect[2] = { (char)('a' + id), 0 };
        CHECK_STR_EQ(cy_aes_get(&copy, (cy_aes_id)id), expect);
        CHECK(cy_aes_get(&copy, (cy_aes_id)id) != cy_aes_get(&all, (cy_aes_id)id));
    }
    CHECK_STR_EQ(cy_aes_name(CY_A_LINEWIDTH), "linewidth");
    CHECK_STR_EQ(cy_aes_name(CY_A_XINTERCEPT), "xintercept");
    CHECK_STR_EQ(cy_aes_name(CY_A_MIDDLE), "middle");
    CHECK_STR_EQ(cy_aes_name(CY_A_Z), "z");
    CHECK_STR_EQ(cy_aes_name(CY_A_SUBGROUP), "subgroup");
    /* internal aesthetics have names but no mapping */
    CHECK_STR_EQ(cy_aes_name(CY_A_YMAX_FINAL), "ymax_final");
    CHECK(cy_aes_get(&copy, CY_A_YMIN_FINAL) == NULL);
    CHECK(cy_aes_is_y(CY_A_LOWER) && cy_aes_is_y(CY_A_YMAX_FINAL) && !cy_aes_is_x(CY_A_UPPER));
    CHECK(cy_aes_is_x(CY_A_XEND) && !cy_aes_is_x(CY_A_Y) && cy_aes_is_y(CY_A_YINTERCEPT));
    cy_aes_free(&copy);
    /* empty strings count as unmapped */
    CyAes empty = aes(.x = "");
    CHECK(cy_aes_get(&empty, CY_A_X) == NULL);
}

static void test_stage_parse(void)
{
    cy_stage st;
    char err[160];
    CHECK(cy_stage_parse("hwy", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_START);
    CHECK(cy_stage_parse("factor(cyl)", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_START);
    CHECK(cy_stage_parse("'stat(x)'", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_START);
    CHECK(cy_stage_parse("after_stat(count)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count");
    CHECK(cy_stage_parse(" after_stat( density ) ", &st, err, sizeof err) == 0);
    CHECK_STR_EQ(st.expr, "density");
    CHECK(cy_stage_parse("stat(level)", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "level");
    CHECK(cy_stage_parse("..prop..", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "prop");
    /* expressions: inside after_stat(), around it, with ..dots.. */
    CHECK(cy_stage_parse("after_stat(count / max(count))", &st, err, sizeof err) == 0);
    CHECK(st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count/max(count)");
    CHECK(cy_stage_parse("100 * after_stat(prop)", &st, err, sizeof err) == 0 && st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "100 * prop");
    CHECK(cy_stage_parse("..count../sum(..count..)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CY_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count/sum(count)");
    CHECK(cy_stage_parse("after_scale(colour)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CY_STAGE_AFTER_SCALE && st.src == CY_A_COLOUR && st.alpha != st.alpha);
    CHECK(cy_stage_parse("after_scale(alpha(fill, 0.4))", &st, err, sizeof err) == 0);
    CHECK(st.kind == CY_STAGE_AFTER_SCALE && st.src == CY_A_FILL);
    CHECK_NEAR(st.alpha, 0.4, 0);
    CHECK(cy_stage_parse("after_scale(alpha(color,.5))", &st, err, sizeof err) == 0 && st.src == CY_A_COLOUR);
    /* outside the after_scale() subset */
    CHECK(cy_stage_parse("after_scale(alpha(size, 2))", &st, err, sizeof err) == -1);
    CHECK(cy_stage_parse("after_scale(fill", &st, err, sizeof err) == -1);
    CHECK(strstr(err, "after_scale() supports") != NULL);

    /* titles: make_labels() */
    char t[64];
    cy_aes_label("after_stat(count / max(count))", CY_A_Y, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "count/max(count)");
    cy_aes_label("..density..", CY_A_Y, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "density");
    cy_aes_label("displ*2", CY_A_X, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "displ * 2");
    cy_aes_label("'fixed'", CY_A_COLOUR, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "colour");
    cy_aes_label("3", CY_A_SIZE, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "size");
    cy_aes_label("my col", CY_A_X, NULL, t, sizeof t); /* not an expression: as written */
    CHECK_STR_EQ(t, "my col");
    DataFrame *df = df_new()->col_d("a-b", (double[]){ 1 }, 1)->$$;
    cy_aes_label("a-b", CY_A_X, df, t, sizeof t); /* a column, as written */
    CHECK_STR_EQ(t, "a-b");
    cy_aes_label("a-b", CY_A_X, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "a - b");
    df_free(df);

    /* in a plot: an unknown computed variable, a bad expression */
    Image *img = cyplot(mpg, aes("hwy", .y = "after_stat(dens)"))->geom_histogram()->render(200, 150);
    CHECK(img == NULL);
    CHECK(strstr(cyplot_last_error(), "stat_bin computes no variable \"dens\"") != NULL);
    cyplot_clear_error();
    img = cyplot(mpg, aes("hwy", .y = "after_stat(count + 'a')"))->geom_histogram()->render(200, 150);
    CHECK(img == NULL);
    CHECK(strstr(cyplot_last_error(), "aes y = \"after_stat(count + 'a')\": non-numeric argument") != NULL);
    cyplot_clear_error();
    img = cyplot(mpg, aes("hwy", .y = "after_stat(1 + count)"))->geom_histogram()->render(200, 150);
    CHECK(img != NULL);
    image_free(img);
}

TEST_MAIN(TEST_CASE(test_stage_parse),
          TEST_CASE(test_cyplot_entry_point),
          TEST_CASE(test_aes_fields_and_merge),
          TEST_CASE(test_shared_data_and_errors))
