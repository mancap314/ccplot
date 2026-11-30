/* SPDX-License-Identifier: MIT */
#include "runtime/arena.h"

#include <stdlib.h>
#include <string.h>

/* Sanitizers: one malloc per allocation, so that each block has its own
 * bounds (gcc and MSVC define __SANITIZE_*__, clang has __has_feature). */
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define PLAIN_MALLOC 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define PLAIN_MALLOC 1
#endif
#endif

#define ALIGN 16

struct cc_arena_chunk {
    cc_arena_chunk *prev;
    size_t size, used;
    /* data from offset HEADER */
};

/* the header rounded up to the alignment */
#define HEADER ((sizeof(cc_arena_chunk) + ALIGN - 1) / ALIGN * ALIGN)

void cc_arena_init(cc_arena *a, size_t chunk_size)
{
    memset(a, 0, sizeof *a);
    a->chunk_size = chunk_size ? chunk_size : (size_t)64 << 10;
}

void *cc_arena_alloc(cc_arena *a, size_t n)
{
    if (n == 0) n = 1;
    n = (n + ALIGN - 1) / ALIGN * ALIGN;
    cc_arena_chunk *c = a->top;
#if !defined(PLAIN_MALLOC)
    if (c && c->size - c->used >= n) {
        void *p = (char *)c + HEADER + c->used;
        c->used += n;
        return p;
    }
    size_t size = n > a->chunk_size ? n : a->chunk_size;
#else
    size_t size = n;
#endif
    if (size > (size_t)-1 - HEADER) {
        a->oom = 1;
        return NULL;
    }
    c = malloc(HEADER + size);
    if (!c) {
        a->oom = 1;
        return NULL;
    }
    c->prev = a->top;
    c->size = size;
    c->used = n;
    a->top = c;
    a->total += size;
    return (char *)c + HEADER;
}

void *cc_arena_calloc(cc_arena *a, size_t n)
{
    void *p = cc_arena_alloc(a, n);
    if (p) memset(p, 0, n);
    return p;
}

cc_arena_mark cc_arena_save(const cc_arena *a)
{
    cc_arena_mark m = { a->top, a->top ? a->top->used : 0 };
    return m;
}

void cc_arena_restore(cc_arena *a, cc_arena_mark m)
{
    while (a->top && a->top != m.top) {
        cc_arena_chunk *c = a->top;
        a->top = c->prev;
        a->total -= c->size;
        free(c);
    }
    if (a->top) a->top->used = m.used;
}

void cc_arena_reset(cc_arena *a)
{
    cc_arena_chunk *first = a->top;
    while (first && first->prev) first = first->prev;
#if defined(PLAIN_MALLOC)
    first = NULL; /* every allocation is its own chunk: keep none */
#endif
    cc_arena_mark m = { first, 0 };
    cc_arena_restore(a, m);
    a->oom = 0;
}

void cc_arena_free(cc_arena *a)
{
    cc_arena_mark none = { NULL, 0 };
    cc_arena_restore(a, none);
    a->oom = 0;
}
