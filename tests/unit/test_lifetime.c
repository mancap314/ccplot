/*
 * Object lifetime tests on the real DataFrame type. Under the linux-asan CI
 * job, LeakSanitizer turns any leak or use-after-free here into a failure.
 * SPDX-License-Identifier: MIT
 */
#include "data/frame.h"
#include "test.h"

static int depth(void) { return cc_obj_stack_depth(&CC_DATAFRAME_TYPE); }

static void test_keep_and_free_orders(void)
{
    CHECK_EQ_INT(depth(), 0);
    DataFrame *a = df_new()->col_d("x", (double[]){ 1, 2 }, 2)->$$;
    DataFrame *b = df_new()->col_s("s", (const char *[]){ "u", "v" }, 2)->$$;
    DataFrame *c = mtcars->$$;
    CHECK_EQ_INT(depth(), 3);
    /* free in creation order, middle first, ... */
    df_free(b);
    CHECK_EQ_INT(depth(), 2);
    CHECK(cc_obj_current(&CC_DATAFRAME_TYPE) == &c->obj);
    df_free(c);
    CHECK(cc_obj_current(&CC_DATAFRAME_TYPE) == &a->obj);
    $(a)->col_d("y", (double[]){ 3, 4 }, 2); /* still usable */
    CHECK_EQ_INT(cc_df_ncol(a), 2);
    df_free(a);
    CHECK_EQ_INT(depth(), 0);
    CHECK(cc_obj_current(&CC_DATAFRAME_TYPE) == NULL);
}

static void test_container_retains(void)
{
    /* a consumer (e.g. a plot storing its data) retains; the user releases */
    DataFrame *user = iris->$$;              /* refs 1 */
    cc_obj_retain(&user->obj);               /* container: refs 2 */
    df_free(user);                           /* user done: refs 1, alive */
    CHECK_EQ_INT(cc_df_nrow(user), 150);
    cc_obj_release(&user->obj);              /* container done: freed */
    CHECK_EQ_INT(depth(), 0);

    /* ephemeral data handed to a consumer that takes ownership */
    DataFrame *eph = mpg;                    /* refs 0 */
    cc_obj_retain(&eph->obj);                /* consumer owns it: refs 1 */
    cc_obj_consume(&eph->obj);               /* end of chain: not ephemeral now */
    CHECK_EQ_INT(cc_df_nrow(eph), 234);
    cc_obj_release(&eph->obj);               /* consumer done: freed */

    /* ephemeral data nobody took: consuming frees it */
    DataFrame *gone = df_new()->col_d("x", (double[]){ 1 }, 1);
    cc_obj_consume(&gone->obj);
    CHECK_EQ_INT(depth(), 0);
}

static void test_failed_and_repeated_cycles(void)
{
    ccplot_clear_error();
    DataFrame *bad = df_new()->col_d("a", (double[]){ 1, 2 }, 2)->col_d("b", (double[]){ 1 }, 1);
    CHECK(ccplot_failed(bad));
    df_free(bad);                       /* failed objects free normally */
    bad = read_csv(.text = "a,b\n1\n");
    df_free(bad);
    bad = cc_dataset("nope");
    df_free(bad);
    ccplot_clear_error();

    for (int i = 0; i < 1000; i++) {
        DataFrame *t = read_csv(.text = "g,x\na,1\nb,2\na,3\n", .strings_as_factors = 1)->$$;
        int ids[3], cols[1] = { 0 };
        if (cc_df_group_ids(t, cols, 1, ids) != 2) break;
        df_free(t);
    }
    CHECK_EQ_INT(depth(), 0);
    CHECK_STR_EQ(ccplot_last_error(), "");
}

TEST_MAIN(TEST_CASE(test_keep_and_free_orders),
          TEST_CASE(test_container_retains),
          TEST_CASE(test_failed_and_repeated_cycles))
