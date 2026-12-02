/*
 * Tests of the fluent runtime with a toy type, "Counter".
 * SPDX-License-Identifier: MIT
 */
#include "runtime/chain.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

typedef struct Counter Counter;

/* Optional/named arguments for ->scale(): value = value * mul + add.
 * mul = 0 means the default, 1. */
typedef struct {
    int _cy;
    int mul;
    int add;
    const char *label;
} CounterScaleArgs;
#define scale(...) scale_(CY_ARGS(CounterScaleArgs, __VA_ARGS__))
static const char *last_label;

/* Trapped methods: M(return type, name, (params), value returned by the trap) */
#define COUNTER_METHODS(M)                                                     \
    M(Counter *, keep, (void), &counter_sink)                                  \
    M(Counter *, add, (int k), &counter_sink)                                  \
    M(Counter *, div, (int k), &counter_sink)                                  \
    M(int, get, (void), -1)                                                    \
    M(Counter *, scale_, (CounterScaleArgs a), &counter_sink)

struct Counter {
    CyObj obj;
    Counter *(*bind)(Counter *self); /* never trapped */
    COUNTER_METHODS(CY_METHOD_MEMBER)
    int value;
};
typedef struct { COUNTER_METHODS(CY_METHOD_MEMBER) } CounterMethods;

static int destroyed;
static void counter_destroy(CyObj *o)
{
    destroyed++;
    free(o);
}

CY_DEFINE_TOP_SLOT(counter_top)
static cy_type COUNTER;  /* tentative definition, completed below (non-const:
                            * MSVC warns on const tentative definitions) */
static Counter counter_sink;

#define M(r, n, p, t) CY_TRAP_FN(COUNTER, r, n, p, t)
COUNTER_METHODS(M)
#undef M

static Counter *self_(void) { return (Counter *)cy_obj_self(&COUNTER); }
static Counter *impl_keep(void) { return (Counter *)cy_obj_keep_current(&COUNTER); }
static Counter *impl_add(int k)
{
    Counter *self = self_();
    if (cy_obj_failed(&self->obj)) return self; /* sticky */
    self->value += k;
    return self;
}
static Counter *impl_div(int k)
{
    Counter *self = self_();
    if (cy_obj_failed(&self->obj)) return self;
    if (k == 0) {
        cy_obj_fail(&self->obj, "div(): division by zero (value %d)", self->value);
        return self;
    }
    self->value /= k;
    return self;
}
static int impl_get(void) { return self_()->value; }
static Counter *impl_scale_(CounterScaleArgs a)
{
    Counter *self = self_();
    if (cy_obj_failed(&self->obj)) return self;
    self->value = self->value * (a.mul ? a.mul : 1) + a.add;
    last_label = a.label;
    return self;
}
static Counter *m_bind(Counter *self) { return (Counter *)cy_obj_bind(&self->obj); }

static const CounterMethods counter_live = { COUNTER_METHODS(CY_LIVE_ENTRY) };
static const CounterMethods counter_traps = { COUNTER_METHODS(CY_TRAP_ENTRY) };

static cy_type COUNTER = {
    "Counter", 0xC0FFEEu, counter_top, counter_destroy,
    offsetof(Counter, keep), sizeof(CounterMethods),
    &counter_live, &counter_traps, &counter_sink.obj,
};
static Counter counter_sink = {
    .obj = { .magic_ = 0xC0FFEEu, .refs_ = 1 << 29, .failed_ = 1, .type_ = &COUNTER },
    .bind = m_bind,
    COUNTER_METHODS(CY_SINK_ENTRY)
};

/* the method block must be laid out exactly like CounterMethods */
_Static_assert(offsetof(Counter, scale_) - offsetof(Counter, keep) ==
                   offsetof(CounterMethods, scale_),
               "Counter method block layout");

static Counter *counter_new(int v)
{
    Counter *c = calloc(1, sizeof *c);
    cy_obj_init(&c->obj, &COUNTER);
    c->bind = m_bind;
    c->value = v;
    cy_obj_push(&c->obj); /* installs the live methods */
    return c;
}

static Counter *current(void) { return (Counter *)cy_obj_current(&COUNTER); }

static void test_self_stack(void)
{
    CHECK(current() == NULL);
    Counter *a = counter_new(1);
    CHECK(current() == a);
    Counter *b = counter_new(2);
    Counter *c = counter_new(3);
    CHECK(current() == c);
    CHECK_EQ_INT(cy_obj_stack_depth(&COUNTER), 3);

    /* re-binding an object already in the stack moves it to the top,
     * without duplicating it */
    cy_obj_push(&a->obj);
    CHECK(current() == a);
    CHECK_EQ_INT(cy_obj_stack_depth(&COUNTER), 3);
    cy_obj_push(&a->obj); /* idempotent */
    CHECK_EQ_INT(cy_obj_stack_depth(&COUNTER), 3);

    /* removing the top restores the one below (c, pushed before a) */
    cy_obj_remove(&a->obj);
    CHECK(current() == c);
    /* removing from the middle keeps the top */
    cy_obj_remove(&b->obj);
    CHECK(current() == c);
    CHECK_EQ_INT(cy_obj_stack_depth(&COUNTER), 1);
    cy_obj_remove(&c->obj);
    CHECK(current() == NULL);
    cy_obj_remove(&c->obj); /* not on the stack: no-op */
    free(a);
    free(b);
    free(c);
}

static void test_refcount_and_ephemeral(void)
{
    destroyed = 0;
    /* ephemeral: consumed by the end of a chain */
    Counter *e = counter_new(1);
    CHECK(cy_obj_is(&e->obj, &COUNTER));
    cy_obj_consume(&e->obj);
    CHECK_EQ_INT(destroyed, 1);
    CHECK(current() == NULL); /* destroying unlinks from the self stack */

    /* kept: survives consumption, freed by the last release */
    Counter *k = counter_new(2);
    cy_obj_retain(&k->obj);          /* the user keeps it ($$) */
    cy_obj_retain(&k->obj);          /* a container stores it too */
    cy_obj_consume(&k->obj);         /* not ephemeral: stays */
    CHECK_EQ_INT(destroyed, 1);
    cy_obj_release(&k->obj);         /* container drops it */
    CHECK_EQ_INT(destroyed, 1);
    CHECK(current() == k);
    cy_obj_release(&k->obj);         /* user frees it */
    CHECK_EQ_INT(destroyed, 2);
    CHECK(current() == NULL);

    /* releasing an ephemeral object frees it immediately */
    Counter *f = counter_new(3);
    cy_obj_release(&f->obj);
    CHECK_EQ_INT(destroyed, 3);

    /* NULL is accepted everywhere */
    cy_obj_release(NULL);
    cy_obj_consume(NULL);
    cy_obj_retain(NULL);
    cy_obj_destroy(NULL);
    CHECK(!cy_obj_is(NULL, &COUNTER));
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
    cy_bind(q)->add(1); /* the '$'-free spelling */
    CHECK_EQ_INT(q->value, 106);

    cy_obj_release(&q->obj);
    CHECK(current() == p); /* p is current again after q goes away */
    cy_obj_release(&p->obj);
    CHECK_EQ_INT(destroyed, 2);
    CHECK(current() == NULL);
}

static void test_sticky_errors(void)
{
    cyplot_clear_error();
    CHECK_STR_EQ(cyplot_last_error(), "");
    Counter *c = counter_new(10)->div(2)->div(0)->add(100)->div(1)->$$;
    CHECK(cyplot_failed(c));
    CHECK_EQ_INT(c->value, 5); /* nothing ran after the failure */
    CHECK_STR_EQ(cyplot_last_error(), "Counter: div(): division by zero (value 5)");

    /* a second error does not overwrite the first */
    Counter *d = counter_new(1)->div(0)->$$;
    CHECK(cyplot_failed(d));
    CHECK_STR_EQ(cyplot_last_error(), "Counter: div(): division by zero (value 5)");
    cyplot_clear_error();
    CHECK_STR_EQ(cyplot_last_error(), "");

    Counter *ok = counter_new(1)->add(1)->$$;
    CHECK(!cyplot_failed(ok));
    CHECK(cyplot_failed(NULL));

    cy_obj_release(&ok->obj);
    cy_obj_release(&d->obj);
    cy_obj_release(&c->obj);
    cy_error("plain %s", "message");
    CHECK_STR_EQ(cyplot_last_error(), "plain message");
    cyplot_clear_error();
}

static void test_wrong_self_is_trapped(void)
{
    cyplot_clear_error();
    Counter *p = counter_new(1)->$$;
    Counter *q = counter_new(2)->$$;
    CHECK_EQ_INT(q->get(), 2);

    /* p is stored but not current: its methods are traps */
    Counter *r = p->add(5)->add(1);
    CHECK(r == &counter_sink);
    CHECK_EQ_INT(p->value, 1);
    CHECK_EQ_INT(q->value, 2);          /* q was not silently modified */
    CHECK(strstr(cyplot_last_error(), "->add() called on a Counter that is not the current one") != NULL);
    CHECK(strstr(cyplot_last_error(), "$(obj)") != NULL);
    CHECK_EQ_INT(p->get(), -1);         /* non-chain return: trap value */
    cyplot_clear_error();

    /* re-binding makes p live and q trapped */
    CHECK_EQ_INT($(p)->add(5)->get(), 6);
    q->add(100);
    CHECK_EQ_INT(q->value, 2);
    CHECK(cyplot_last_error()[0] != 0);
    cyplot_clear_error();

    /* freeing the current object makes the one below live again */
    $(q);
    cy_obj_release(&q->obj);
    CHECK_EQ_INT(p->add(1)->get(), 7);
    CHECK_STR_EQ(cyplot_last_error(), "");
    cy_obj_release(&p->obj);

    /* no current object at all: methods return the sink with an error */
    CHECK(cy_obj_self(&COUNTER) == &counter_sink.obj);
    CHECK(strstr(cyplot_last_error(), "no current Counter") != NULL);
    cyplot_clear_error();
    /* the sink survives release and bind attempts */
    cy_obj_release(&counter_sink.obj);
    $(&counter_sink);
    CHECK(cy_obj_current(&COUNTER) == NULL);
    CHECK(cyplot_failed(&counter_sink));
}

static void test_named_arguments(void)
{
    Counter *c = counter_new(2)->$$;
    c->scale();                          /* all defaults: x * 1 + 0 */
    CHECK_EQ_INT(c->value, 2);
    c->scale(3);                         /* positional: mul */
    CHECK_EQ_INT(c->value, 6);
    c->scale(.add = 4);                  /* named only */
    CHECK_EQ_INT(c->value, 10);
    c->scale(2, 1);                      /* two positional */
    CHECK_EQ_INT(c->value, 21);
    c->scale(1, .label = "lbl", .add = -1); /* positional then named, any order */
    CHECK_EQ_INT(c->value, 20);
    CHECK_STR_EQ(last_label, "lbl");
    /* positional values that contain commas inside braces still work */
    int k = ((int[]){ 5, 6 })[1];
    c->scale(.add = ((int[]){ 0, k })[1]);
    CHECK_EQ_INT(c->value, 26);
    cy_obj_release(&c->obj);
}

TEST_MAIN(TEST_CASE(test_self_stack),
          TEST_CASE(test_named_arguments),
          TEST_CASE(test_wrong_self_is_trapped),
          TEST_CASE(test_sticky_errors),
          TEST_CASE(test_refcount_and_ephemeral),
          TEST_CASE(test_dollar_macros))
