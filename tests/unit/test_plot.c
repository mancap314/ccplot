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

TEST_MAIN(TEST_CASE(test_ccplot_entry_point),
          TEST_CASE(test_shared_data_and_errors))
