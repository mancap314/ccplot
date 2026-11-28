/*
 * Fluent-interface runtime ("look ma, no this"), internal API.
 * SPDX-License-Identifier: MIT
 *
 * Each fluent type has a per-thread stack of current objects. Constructing
 * an object pushes it, and $(obj) re-binds an existing one. Methods take no
 * `self`: they fetch the type's current object with cc_obj_self().
 */
#ifndef CC_RUNTIME_CHAIN_H
#define CC_RUNTIME_CHAIN_H

#include <stddef.h>

#include "ccplot.h"

#if defined(_MSC_VER) && !defined(__clang__)
#define CC_THREAD_LOCAL __declspec(thread)
#else
#define CC_THREAD_LOCAL _Thread_local
#endif

/*
 * Static description of a fluent type.
 *
 * Wrong-object detection: method pointers live in one contiguous block of
 * the object (methods_offset, methods_size). Only the current object holds
 * the live table. Every other object holds the trap table, whose functions
 * record an error and return the type's sink, a permanently failed object
 * whose methods are all traps. So `p->method()` on a stored but unbound p
 * is reported ("re-bind it with $(p)") instead of silently acting on another
 * object. Types without methods leave the table fields 0.
 */
typedef struct cc_type {
    const char *name;            /* "Plot", "DataFrame", ... */
    unsigned int magic;          /* non-zero type tag */
    CcObj **(*top)(void);        /* this thread's current-object slot */
    void (*destroy)(CcObj *o);   /* frees the payload and the object */
    size_t methods_offset;       /* offset of the first method pointer */
    size_t methods_size;         /* size of the method block */
    const void *live_methods;    /* table copied into the current object */
    const void *trap_methods;    /* table copied into the other objects */
    CcObj *sink;                 /* returned by traps; never destroyed */
} cc_type;

/*
 * X-macro helpers. A type lists its trapped methods as
 *     #define MYTYPE_METHODS(M) M(ret, name, (params), trap_return) ...
 * and expands:
 *     MYTYPE_METHODS(CC_METHOD_MEMBER)  in its struct (the method block)
 *     typedef struct { MYTYPE_METHODS(CC_METHOD_MEMBER) } MyTypeMethods;
 *     #define M(r, n, p, t) CC_TRAP_FN(MYTYPE, r, n, p, t)   then expand M
 *     static const MyTypeMethods live = { MYTYPE_METHODS(CC_LIVE_ENTRY) };
 *     static const MyTypeMethods trap = { MYTYPE_METHODS(CC_TRAP_ENTRY) };
 * Live implementations are named impl_<name>, traps cc_trap_<name>.
 */
/* CC_METHOD_MEMBER is defined in ccplot.h (public structs need it). */
#define CC_LIVE_ENTRY(ret, name, params, trapret) impl_##name,
#define CC_TRAP_ENTRY(ret, name, params, trapret) cc_trap_##name,
#define CC_SINK_ENTRY(ret, name, params, trapret) .name = cc_trap_##name,
#define CC_TRAP_FN(typevar, ret, name, params, trapret)                       \
    static ret cc_trap_##name params                                           \
    {                                                                          \
        cc_obj_trap(&typevar, #name);                                          \
        return trapret;                                                        \
    }

/* Defines `static CcObj **<fn>(void)` returning a thread-local slot. */
#define CC_DEFINE_TOP_SLOT(fn)                                                 \
    static CC_THREAD_LOCAL CcObj *fn##_slot_;                                  \
    static CcObj **fn(void) { return &fn##_slot_; }

/* Initialises the header of a new object (ephemeral, not yet current). */
void cc_obj_init(CcObj *o, const cc_type *t);

/* Makes `o` the current object of its type, moving it to the stack top. */
void cc_obj_push(CcObj *o);

/* Removes `o` from its type's stack. If it was current, the object below
 * becomes current. */
void cc_obj_remove(CcObj *o);

/* The current object of type `t`, or NULL. */
CcObj *cc_obj_current(const cc_type *t);

/* For method implementations: the current object of type `t`, or the sink
 * (with an error recorded) when there is none. Never NULL if t has a sink. */
CcObj *cc_obj_self(const cc_type *t);

/* Records the wrong-object error for `method` of type `t` (used by traps). */
void cc_obj_trap(const cc_type *t, const char *method);

/*
 * Ownership. A new object has refs = 0 and is *ephemeral*: it belongs to the
 * chain that created it. A method that consumes an ephemeral object (stores
 * it, or finishes the chain) frees it. Anyone who keeps an object retains it.
 *
 *   cc_obj_retain      refs++
 *   cc_obj_release     refs--, destroys the object at <= 0 (NULL is ok)
 *   cc_obj_consume     destroys the object if it is ephemeral (refs <= 0)
 *   cc_obj_destroy     unlinks from the self stack and frees, whatever refs is
 */
void cc_obj_retain(CcObj *o);
void cc_obj_release(CcObj *o);
void cc_obj_consume(CcObj *o);
void cc_obj_destroy(CcObj *o);

/* Implementation of `bind` members: pushes `o` (if live) and returns it. */
CcObj *cc_obj_bind(CcObj *o);

/* Implementation of `keep` methods: retains the current object of type `t`
 * and returns it (NULL if none). */
CcObj *cc_obj_keep_current(const cc_type *t);

#if defined(__GNUC__) || defined(__clang__)
#define CC_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define CC_PRINTF(fmt, args)
#endif

/* Marks `o` as failed and records "Type: message" as the last error (unless
 * an earlier error is still pending). */
void cc_obj_fail(CcObj *o, const char *fmt, ...) CC_PRINTF(2, 3);

/* Records an error not tied to an object (same first-error rule). */
void cc_error(const char *fmt, ...) CC_PRINTF(1, 2);

static inline int cc_obj_failed(const CcObj *o) { return !o || o->failed_; }

/* True if `o` is a live object of type `t`. */
int cc_obj_is(const CcObj *o, const cc_type *t);

/* Number of objects in the current thread's stack for `t` (for tests). */
int cc_obj_stack_depth(const cc_type *t);

#endif /* CC_RUNTIME_CHAIN_H */
