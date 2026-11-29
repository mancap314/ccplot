/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "grammar/plot.h"
#include "test.h"

#include <string.h>

static int df_depth(void) { return cc_obj_stack_depth(&CC_DATAFRAME_TYPE); }

static void test_ccplot_entry_point(void)
{
    ccplot_clear_error();
    Plot *p = ccplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))->$$;
    REQUIRE(!ccplot_failed(p));
    cc_plot_impl *d = p->impl_;
    CHECK_EQ_INT(cc_df_nrow(d->data), 32);
    CHECK_STR_EQ(d->mapping.x, "wt");
    CHECK_STR_EQ(d->mapping.y, "mpg");
    CHECK_STR_EQ(d->mapping.colour, "factor(cyl)");
    CHECK_EQ_INT(d->nlayers, 0);
    CHECK_EQ_INT(d->expand, 1);
    ccplot_free(p);
    CHECK_EQ_INT(df_depth(), 0); /* the ephemeral mtcars went with the plot */

    /* no data, no mapping */
    p = ccplot();
    CHECK(!ccplot_failed(p));
    CHECK(p->impl_->data == NULL);
    ccplot_free(p);

    /* `color` is folded into `colour` */
    p = ccplot(NULL, aes(.color = "cyl"));
    CHECK_STR_EQ(p->impl_->mapping.colour, "cyl");
    ccplot_free(p);
}

static void test_shared_data_and_errors(void)
{
    ccplot_clear_error();
    DataFrame *df = df_new()->col_d("x", (double[]){ 1, 2, 3 }, 3)->$$;
    Plot *a = ccplot(df, aes("x"))->$$;
    Plot *b = ccplot(df, aes("x"))->$$;
    ccplot_free(a);
    ccplot_free(b);
    CHECK_EQ_INT(cc_df_nrow(df), 3); /* still alive: the user kept it */
    df_free(df);
    CHECK_EQ_INT(df_depth(), 0);

    /* a failed data frame makes the plot fail */
    DataFrame *bad = read_csv(.text = "a,b\n1\n");
    Plot *p = ccplot(bad, aes("a"))->$$;
    CHECK(ccplot_failed(p));
    CHECK(strstr(ccplot_last_error(), "header has 2 fields but line 2 has 1") != NULL); /* first error kept */
    ccplot_free(p);
    ccplot_clear_error();
}

static void test_aes_fields_and_merge(void)
{
    CcAes plot_map = aes("wt", "mpg", .colour = "cyl", .size = "hp");
    CcAes layer_map = aes(.y = "qsec", .color = "gear", .shape = "am", .label = "model");
    /* positional x, y */
    CHECK_STR_EQ(cc_aes_get(&plot_map, CC_A_X), "wt");
    CHECK_STR_EQ(cc_aes_get(&plot_map, CC_A_Y), "mpg");
    /* `color` is an alias of `colour` */
    CHECK_STR_EQ(cc_aes_get(&layer_map, CC_A_COLOUR), "gear");
    CHECK(cc_aes_get(&layer_map, CC_A_FILL) == NULL);

    /* inherit.aes = TRUE: layer entries win, plot entries fill the gaps */
    CcAes m = cc_aes_merge(&plot_map, &layer_map, 1);
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_X), "wt");
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_Y), "qsec");
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_COLOUR), "gear");
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_SIZE), "hp");
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_SHAPE), "am");
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_LABEL), "model");
    /* inherit.aes = FALSE: only the layer's own */
    m = cc_aes_merge(&plot_map, &layer_map, 0);
    CHECK(cc_aes_get(&m, CC_A_X) == NULL);
    CHECK(cc_aes_get(&m, CC_A_SIZE) == NULL);
    CHECK_STR_EQ(cc_aes_get(&m, CC_A_Y), "qsec");

    /* every aesthetic has its ggplot2 name and round-trips through copy */
    CcAes all = aes(.x = "a", .y = "b", .colour = "c", .fill = "d", .size = "e", .shape = "f",
                    .alpha = "g", .linetype = "h", .linewidth = "i", .group = "j", .label = "k",
                    .weight = "l", .xmin = "m", .xmax = "n", .ymin = "o", .ymax = "p", .xend = "q",
                    .yend = "r", .xintercept = "s", .yintercept = "t", .intercept = "u",
                    .slope = "v", .lower = "w", .middle = "x", .upper = "y", .z = "z");
    CcAes copy = cc_aes_copy(&all);
    for (int id = 0; id < CC_A_MAPPABLE; id++) {
        char expect[2] = { (char)('a' + id), 0 };
        CHECK_STR_EQ(cc_aes_get(&copy, (cc_aes_id)id), expect);
        CHECK(cc_aes_get(&copy, (cc_aes_id)id) != cc_aes_get(&all, (cc_aes_id)id));
    }
    CHECK_STR_EQ(cc_aes_name(CC_A_LINEWIDTH), "linewidth");
    CHECK_STR_EQ(cc_aes_name(CC_A_XINTERCEPT), "xintercept");
    CHECK_STR_EQ(cc_aes_name(CC_A_MIDDLE), "middle");
    CHECK_STR_EQ(cc_aes_name(CC_A_Z), "z");
    /* internal aesthetics have names but no mapping */
    CHECK_STR_EQ(cc_aes_name(CC_A_YMAX_FINAL), "ymax_final");
    CHECK(cc_aes_get(&copy, CC_A_YMIN_FINAL) == NULL);
    CHECK(cc_aes_is_y(CC_A_LOWER) && cc_aes_is_y(CC_A_YMAX_FINAL) && !cc_aes_is_x(CC_A_UPPER));
    CHECK(cc_aes_is_x(CC_A_XEND) && !cc_aes_is_x(CC_A_Y) && cc_aes_is_y(CC_A_YINTERCEPT));
    cc_aes_free(&copy);
    /* empty strings count as unmapped */
    CcAes empty = aes(.x = "");
    CHECK(cc_aes_get(&empty, CC_A_X) == NULL);
}

static void test_stage_parse(void)
{
    cc_stage st;
    char err[160];
    CHECK(cc_stage_parse("hwy", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_START);
    CHECK(cc_stage_parse("factor(cyl)", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_START);
    CHECK(cc_stage_parse("'stat(x)'", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_START);
    CHECK(cc_stage_parse("after_stat(count)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count");
    CHECK(cc_stage_parse(" after_stat( density ) ", &st, err, sizeof err) == 0);
    CHECK_STR_EQ(st.expr, "density");
    CHECK(cc_stage_parse("stat(level)", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "level");
    CHECK(cc_stage_parse("..prop..", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "prop");
    /* expressions: inside after_stat(), around it, with ..dots.. */
    CHECK(cc_stage_parse("after_stat(count / max(count))", &st, err, sizeof err) == 0);
    CHECK(st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count/max(count)");
    CHECK(cc_stage_parse("100 * after_stat(prop)", &st, err, sizeof err) == 0 && st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "100 * prop");
    CHECK(cc_stage_parse("..count../sum(..count..)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CC_STAGE_AFTER_STAT);
    CHECK_STR_EQ(st.expr, "count/sum(count)");
    CHECK(cc_stage_parse("after_scale(colour)", &st, err, sizeof err) == 0);
    CHECK(st.kind == CC_STAGE_AFTER_SCALE && st.src == CC_A_COLOUR && st.alpha != st.alpha);
    CHECK(cc_stage_parse("after_scale(alpha(fill, 0.4))", &st, err, sizeof err) == 0);
    CHECK(st.kind == CC_STAGE_AFTER_SCALE && st.src == CC_A_FILL);
    CHECK_NEAR(st.alpha, 0.4, 0);
    CHECK(cc_stage_parse("after_scale(alpha(color,.5))", &st, err, sizeof err) == 0 && st.src == CC_A_COLOUR);
    /* outside the after_scale() subset */
    CHECK(cc_stage_parse("after_scale(alpha(size, 2))", &st, err, sizeof err) == -1);
    CHECK(cc_stage_parse("after_scale(fill", &st, err, sizeof err) == -1);
    CHECK(strstr(err, "after_scale() supports") != NULL);

    /* titles: make_labels() */
    char t[64];
    cc_aes_label("after_stat(count / max(count))", CC_A_Y, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "count/max(count)");
    cc_aes_label("..density..", CC_A_Y, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "density");
    cc_aes_label("displ*2", CC_A_X, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "displ * 2");
    cc_aes_label("'fixed'", CC_A_COLOUR, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "colour");
    cc_aes_label("3", CC_A_SIZE, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "size");
    cc_aes_label("my col", CC_A_X, NULL, t, sizeof t); /* not an expression: as written */
    CHECK_STR_EQ(t, "my col");
    DataFrame *df = df_new()->col_d("a-b", (double[]){ 1 }, 1)->$$;
    cc_aes_label("a-b", CC_A_X, df, t, sizeof t); /* a column, as written */
    CHECK_STR_EQ(t, "a-b");
    cc_aes_label("a-b", CC_A_X, NULL, t, sizeof t);
    CHECK_STR_EQ(t, "a - b");
    df_free(df);

    /* in a plot: an unknown computed variable, a bad expression */
    Image *img = ccplot(mpg, aes("hwy", .y = "after_stat(dens)"))->geom_histogram()->render(200, 150);
    CHECK(img == NULL);
    CHECK(strstr(ccplot_last_error(), "stat_bin computes no variable \"dens\"") != NULL);
    ccplot_clear_error();
    img = ccplot(mpg, aes("hwy", .y = "after_stat(count + 'a')"))->geom_histogram()->render(200, 150);
    CHECK(img == NULL);
    CHECK(strstr(ccplot_last_error(), "aes y = \"after_stat(count + 'a')\": non-numeric argument") != NULL);
    ccplot_clear_error();
    img = ccplot(mpg, aes("hwy", .y = "after_stat(1 + count)"))->geom_histogram()->render(200, 150);
    CHECK(img != NULL);
    image_free(img);
}

TEST_MAIN(TEST_CASE(test_stage_parse),
          TEST_CASE(test_ccplot_entry_point),
          TEST_CASE(test_aes_fields_and_merge),
          TEST_CASE(test_shared_data_and_errors))
