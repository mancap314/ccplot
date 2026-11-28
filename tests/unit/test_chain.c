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

static void test_refcount_and_ephemeral(void)
{
    destroyed = 0;
    /* ephemeral: consumed by the end of a chain */
    Counter *e = counter_new(1);
    CHECK(cc_obj_is(&e->obj, &COUNTER));
    cc_obj_consume(&e->obj);
    CHECK_EQ_INT(destroyed, 1);
    CHECK(current() == NULL); /* destroying unlinks from the self stack */

    /* kept: survives consumption, freed by the last release */
    Counter *k = counter_new(2);
    cc_obj_retain(&k->obj);          /* the user keeps it ($$) */
    cc_obj_retain(&k->obj);          /* a container stores it too */
    cc_obj_consume(&k->obj);         /* not ephemeral: stays */
    CHECK_EQ_INT(destroyed, 1);
    cc_obj_release(&k->obj);         /* container drops it */
    CHECK_EQ_INT(destroyed, 1);
    CHECK(current() == k);
    cc_obj_release(&k->obj);         /* user frees it */
    CHECK_EQ_INT(destroyed, 2);
    CHECK(current() == NULL);

    /* releasing an ephemeral object frees it immediately */
    Counter *f = counter_new(3);
    cc_obj_release(&f->obj);
    CHECK_EQ_INT(destroyed, 3);

    /* NULL is accepted everywhere */
    cc_obj_release(NULL);
    cc_obj_consume(NULL);
    cc_obj_retain(NULL);
    cc_obj_destroy(NULL);
    CHECK(!cc_obj_is(NULL, &COUNTER));
}

TEST_MAIN(TEST_CASE(test_self_stack),
          TEST_CASE(test_refcount_and_ephemeral))
