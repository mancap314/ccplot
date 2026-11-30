/* SPDX-License-Identifier: MIT */
#include "runtime/chain.h"

#include <stdarg.h>
#include <stdio.h>

/* Per-thread last error; the first error wins until cleared. */
static CC_THREAD_LOCAL char last_error[512];

/*
 * Reference counts change atomically, so that a kept object (a data frame)
 * can be shared by plots on several threads. Sinks are shared by every
 * thread and never written: they are failed from the start and own no
 * references.
 */
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
typedef char cc_long_is_int_[sizeof(long) == sizeof(int) ? 1 : -1];
static int refs_add(int *r, int d) { return (int)_InterlockedExchangeAdd((volatile long *)r, d) + d; }
static int refs_get(const int *r) { return (int)_InterlockedOr((volatile long *)(int *)r, 0); }
#else
static int refs_add(int *r, int d) { return __atomic_add_fetch(r, d, __ATOMIC_ACQ_REL); }
static int refs_get(const int *r) { return __atomic_load_n(r, __ATOMIC_ACQUIRE); }
#endif
static int is_sink(const CcObj *o) { return o->type_ && o == o->type_->sink; }

void cc_obj_init(CcObj *o, const cc_type *t)
{
    o->magic_ = t->magic;
    o->refs_ = 0;
    o->failed_ = 0;
    o->on_stack_ = 0;
    o->prev_self_ = NULL;
    o->type_ = t;
}

/* Unlinks `o` from the intrusive stack starting at *top. */
static void unlink_obj(CcObj **top, CcObj *o)
{
    for (CcObj **pp = top; *pp; pp = &(*pp)->prev_self_) {
        if (*pp == o) {
            *pp = o->prev_self_;
            o->prev_self_ = NULL;
            o->on_stack_ = 0;
            return;
        }
    }
}

#include <string.h>

/* Copies a method table into the object's method block. */
static void install(CcObj *o, const void *table)
{
    const cc_type *t = o->type_;
    if (!table || t->methods_size == 0 || o == t->sink) return;
    memcpy((char *)o + t->methods_offset, table, t->methods_size);
}

void cc_obj_push(CcObj *o)
{
    const cc_type *t = o->type_;
    if (o == t->sink) return;
    CcObj **top = t->top();
    if (*top == o) {
        install(o, t->live_methods);
        return;
    }
    if (o->on_stack_) unlink_obj(top, o); /* never in the stack twice */
    if (*top) install(*top, t->trap_methods);
    o->prev_self_ = *top;
    *top = o;
    o->on_stack_ = 1;
    install(o, t->live_methods);
}

void cc_obj_remove(CcObj *o)
{
    if (!o->on_stack_) return;
    CcObj **top = o->type_->top();
    int was_top = *top == o;
    unlink_obj(top, o);
    install(o, o->type_->trap_methods);
    if (was_top && *top) install(*top, o->type_->live_methods);
}

CcObj *cc_obj_self(const cc_type *t)
{
    CcObj *o = *t->top();
    if (o) return o;
    cc_error("%s: no current %s (it was freed, or never created)", t->name, t->name);
    return t->sink;
}

void cc_obj_trap(const cc_type *t, const char *method)
{
    /* members behind argument macros end in '_' (col_d_); report what the
     * user wrote (col_d) */
    int len = (int)strlen(method);
    if (len > 1 && method[len - 1] == '_') len--;
    cc_error("%s: ->%.*s() called on a %s that is not the current one; "
             "re-bind it first with $(obj) or cc_bind(obj)",
             t->name, len, method, t->name);
}

CcObj *cc_obj_current(const cc_type *t) { return *t->top(); }

int cc_obj_stack_depth(const cc_type *t)
{
    int n = 0;
    for (CcObj *o = *t->top(); o; o = o->prev_self_) n++;
    return n;
}

void cc_obj_retain(CcObj *o)
{
    if (o && !is_sink(o)) refs_add(&o->refs_, 1);
}

void cc_obj_destroy(CcObj *o)
{
    if (!o || o->magic_ == 0 || o == o->type_->sink) return;
    cc_obj_remove(o);
    o->magic_ = 0;
    o->type_->destroy(o);
}

void cc_obj_release(CcObj *o)
{
    if (!o || o->magic_ == 0 || is_sink(o)) return;
    if (refs_add(&o->refs_, -1) <= 0) cc_obj_destroy(o);
}

void cc_obj_consume(CcObj *o)
{
    if (o && o->magic_ != 0 && !is_sink(o) && refs_get(&o->refs_) <= 0) cc_obj_destroy(o);
}

int cc_obj_is(const CcObj *o, const cc_type *t)
{
    return o && t && o->magic_ == t->magic && o->type_ == t;
}

CcObj *cc_obj_bind(CcObj *o)
{
    if (o && o->magic_ != 0) cc_obj_push(o);
    return o;
}

CcObj *cc_obj_keep_current(const cc_type *t)
{
    CcObj *o = cc_obj_self(t);
    if (o != t->sink) cc_obj_retain(o);
    return o;
}

static void verror(const char *prefix, const char *fmt, va_list ap)
{
    if (last_error[0]) return; /* keep the original cause */
    int n = 0;
    if (prefix) n = snprintf(last_error, sizeof last_error, "%s: ", prefix);
    if (n < 0 || n >= (int)sizeof last_error) n = 0;
    vsnprintf(last_error + n, sizeof last_error - (size_t)n, fmt, ap);
}

void cc_obj_fail(CcObj *o, const char *fmt, ...)
{
    if (o && !is_sink(o)) o->failed_ = 1; /* (a sink is failed already) */
    va_list ap;
    va_start(ap, fmt);
    verror(o && o->type_ ? o->type_->name : NULL, fmt, ap);
    va_end(ap);
}

void cc_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    verror(NULL, fmt, ap);
    va_end(ap);
}

const char *ccplot_last_error(void) { return last_error; }

void ccplot_clear_error(void) { last_error[0] = '\0'; }

int ccplot_failed(const void *obj)
{
    const CcObj *o = (const CcObj *)obj;
    return !o || o->magic_ == 0 || o->failed_;
}
