/*
 * A scratch arena: memory handed out in order from chunks, released all at
 * once (cc_arena_free) or back to a mark (cc_arena_restore). Nothing is
 * ever moved: growing data takes new chunks instead of a realloc that
 * copies, and a pointer stays valid until its chunk is released.
 *
 * Under AddressSanitizer or ThreadSanitizer every allocation is a malloc of
 * its own, so that the sanitizer still sees each block's bounds.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RUNTIME_ARENA_H
#define CC_RUNTIME_ARENA_H

#include <stddef.h>

typedef struct cc_arena_chunk cc_arena_chunk;

typedef struct {
    cc_arena_chunk *top; /* the chunk in use, linked to the earlier ones */
    size_t chunk_size;   /* the size of a new chunk (larger requests get their own) */
    size_t total;        /* bytes held in chunks */
    int oom;             /* an allocation failed */
} cc_arena;

typedef struct {
    cc_arena_chunk *top;
    size_t used;
} cc_arena_mark;

/* An empty arena taking chunks of chunk_size bytes (0: 64 KiB). */
void cc_arena_init(cc_arena *a, size_t chunk_size);

/* n bytes aligned to 16, or NULL (and a->oom set) when out of memory. */
void *cc_arena_alloc(cc_arena *a, size_t n);

/* The same, zeroed. */
void *cc_arena_calloc(cc_arena *a, size_t n);

/* Everything allocated after `cc_arena_save` is released by `restore`. */
cc_arena_mark cc_arena_save(const cc_arena *a);
void cc_arena_restore(cc_arena *a, cc_arena_mark m);

/* Empties the arena but keeps its first chunk for reuse. */
void cc_arena_reset(cc_arena *a);

/* Releases every chunk; the arena is empty and usable again. */
void cc_arena_free(cc_arena *a);

#endif /* CC_RUNTIME_ARENA_H */
