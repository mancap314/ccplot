/*
 * Tests of the fluent runtime with a toy type, "Counter".
 * SPDX-License-Identifier: MIT
 */
#include "runtime/chain.h"
#include "test.h"

#include <stdlib.h>

typedef struct Counter Counter;
struct Counter {
    CcObj obj;
    Counter *(*bind)(Counter *self);
    Counter *(*keep)(void);
    Counter *(*add)(int k);
    Counter *(*div)(int k);
    int value;
};

static int destroyed;
static void counter_destroy(CcObj *o)
{
    destroyed++;
    free(o);
}

CC_DEFINE_TOP_SLOT(counter_top)
static const cc_type COUNTER = { "Counter", 0xC0FFEEu, counter_top, counter_destroy };

static Counter *m_bind(Counter *self) { return (Counter *)cc_obj_bind(&self->obj); }
static Counter *m_keep(void) { return (Counter *)cc_obj_keep_current(&COUNTER); }
static Counter *m_add(int k)
{
    Counter *self = (Counter *)cc_obj_current(&COUNTER);
    if (cc_obj_failed(&self->obj)) return self; /* sticky */
    self->value += k;
    return self;
}
static Counter *m_div(int k)
{
    Counter *self = (Counter *)cc_obj_current(&COUNTER);
    if (cc_obj_failed(&self->obj)) return self;
    if (k == 0) {
        cc_obj_fail(&self->obj, "div(): division by zero (value %d)", self->value);
        return self;
    }
    self->value /= k;
    return self;
}

static Counter *counter_new(int v)
{
    Counter *c = calloc(1, sizeof *c);
    cc_obj_init(&c->obj, &COUNTER);
    c->bind = m_bind;
    c->keep = m_keep;
    c->add = m_add;
    c->div = m_div;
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

static void test_dollar_macros(void)
{
    destroyed = 0;
    /* chain on a new object, keep it with ->$$ */
    Counter *p = counter_new(10)->add(1)->add(2)->$$;
    CHECK_EQ_INT(p->value, 13);
    CHECK_EQ_INT(p->obj.refs_, 1);

    /* a second object becomes current ... */
    Counter *q = counter_new(100)->add(5)->$$;
    CHECK_EQ_INT(q->value, 105);
    CHECK(current() == q);

    /* ... and $(p) re-binds p so its chain continues on p, not q */
    $(p)->add(7);
    CHECK_EQ_INT(p->value, 20);
    CHECK_EQ_INT(q->value, 105);
    cc_bind(q)->add(1); /* the '$'-free spelling */
    CHECK_EQ_INT(q->value, 106);

    cc_obj_release(&q->obj);
    CHECK(current() == p); /* p is current again after q goes away */
    cc_obj_release(&p->obj);
    CHECK_EQ_INT(destroyed, 2);
    CHECK(current() == NULL);
}

static void test_sticky_errors(void)
{
    ccplot_clear_error();
    CHECK_STR_EQ(ccplot_last_error(), "");
    Counter *c = counter_new(10)->div(2)->div(0)->add(100)->div(1)->$$;
    CHECK(ccplot_failed(c));
    CHECK_EQ_INT(c->value, 5); /* nothing ran after the failure */
    CHECK_STR_EQ(ccplot_last_error(), "Counter: div(): division by zero (value 5)");

    /* a second error does not overwrite the first */
    Counter *d = counter_new(1)->div(0)->$$;
    CHECK(ccplot_failed(d));
    CHECK_STR_EQ(ccplot_last_error(), "Counter: div(): division by zero (value 5)");
    ccplot_clear_error();
    CHECK_STR_EQ(ccplot_last_error(), "");

    Counter *ok = counter_new(1)->add(1)->$$;
    CHECK(!ccplot_failed(ok));
    CHECK(ccplot_failed(NULL));

    cc_obj_release(&ok->obj);
    cc_obj_release(&d->obj);
    cc_obj_release(&c->obj);
    cc_error("plain %s", "message");
    CHECK_STR_EQ(ccplot_last_error(), "plain message");
    ccplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_self_stack),
          TEST_CASE(test_sticky_errors),
          TEST_CASE(test_refcount_and_ephemeral),
          TEST_CASE(test_dollar_macros))
