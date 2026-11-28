/* SPDX-License-Identifier: MIT */
#include "runtime/chain.h"

#include <stdarg.h>
#include <stdio.h>

/* Per-thread last error; the first error wins until cleared. */
static CC_THREAD_LOCAL char last_error[512];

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

void cc_obj_push(CcObj *o)
{
    CcObj **top = o->type_->top();
    if (*top == o) return;
    if (o->on_stack_) unlink_obj(top, o); /* never in the stack twice */
    o->prev_self_ = *top;
    *top = o;
    o->on_stack_ = 1;
}

void cc_obj_remove(CcObj *o)
{
    if (!o->on_stack_) return;
    unlink_obj(o->type_->top(), o);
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
    if (o) o->refs_++;
}

void cc_obj_destroy(CcObj *o)
{
    if (!o || o->magic_ == 0) return;
    cc_obj_remove(o);
    o->magic_ = 0;
    o->type_->destroy(o);
}

void cc_obj_release(CcObj *o)
{
    if (!o || o->magic_ == 0) return;
    if (--o->refs_ <= 0) cc_obj_destroy(o);
}

void cc_obj_consume(CcObj *o)
{
    if (o && o->magic_ != 0 && o->refs_ <= 0) cc_obj_destroy(o);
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
    CcObj *o = *t->top();
    cc_obj_retain(o);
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
    if (o) o->failed_ = 1;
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
