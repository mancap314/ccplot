/*
 * Tests of the fluent runtime with a toy type, "Counter".
 * SPDX-License-Identifier: MIT
 */
#include "runtime/chain.h"
#include "test.h"

#include <stdlib.h>

typedef struct Counter {
    CcObj obj;
    int value;
} Counter;

static int destroyed;
static void counter_destroy(CcObj *o)
{
    destroyed++;
    free(o);
}

CC_DEFINE_TOP_SLOT(counter_top)
static const cc_type COUNTER = { "Counter", 0xC0FFEEu, counter_top, counter_destroy };

static Counter *counter_new(int v)
{
    Counter *c = calloc(1, sizeof *c);
    cc_obj_init(&c->obj, &COUNTER);
    c->value = v;
    cc_obj_push(&c->obj);
    return c;
}

static Counter *current(void) { return (Counter *)cc_obj_current(&COUNTER); }

static void test_self_stack(void)
{
    CHECK(current() == NULL);
    Counter *a = counter_new(1);
    CHECK(current() == a);
    Counter *b = counter_new(2);
    Counter *c = counter_new(3);
    CHECK(current() == c);
    CHECK_EQ_INT(cc_obj_stack_depth(&COUNTER), 3);

    /* re-binding an object already in the stack moves it to the top,
     * without duplicating it */
    cc_obj_push(&a->obj);
    CHECK(current() == a);
    CHECK_EQ_INT(cc_obj_stack_depth(&COUNTER), 3);
    cc_obj_push(&a->obj); /* idempotent */
    CHECK_EQ_INT(cc_obj_stack_depth(&COUNTER), 3);

    /* removing the top restores the one below (c, pushed before a) */
    cc_obj_remove(&a->obj);
    CHECK(current() == c);
    /* removing from the middle keeps the top */
    cc_obj_remove(&b->obj);
    CHECK(current() == c);
    CHECK_EQ_INT(cc_obj_stack_depth(&COUNTER), 1);
    cc_obj_remove(&c->obj);
    CHECK(current() == NULL);
    cc_obj_remove(&c->obj); /* not on the stack: no-op */
    free(a);
    free(b);
    free(c);
}

TEST_MAIN(TEST_CASE(test_self_stack))
