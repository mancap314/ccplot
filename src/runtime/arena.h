/*
 * A scratch arena: memory handed out in order from chunks, released all at
 * once (cy_arena_free) or back to a mark (cy_arena_restore). Nothing is
 * ever moved: growing data takes new chunks instead of a realloc that
 * copies, and a pointer stays valid until its chunk is released.
 *
 * Under AddressSanitizer or ThreadSanitizer every allocation is a malloc of
 * its own, so that the sanitizer still sees each block's bounds.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RUNTIME_ARENA_H
#define CY_RUNTIME_ARENA_H

#include <stddef.h>

typedef struct cy_arena_chunk cy_arena_chunk;

typedef struct {
    cy_arena_chunk *top; /* the chunk in use, linked to the earlier ones */
    size_t chunk_size;   /* the size of a new chunk (larger requests get their own) */
    size_t total;        /* bytes held in chunks */
    int oom;             /* an allocation failed */
} cy_arena;

typedef struct {
    cy_arena_chunk *top;
    size_t used;
} cy_arena_mark;

/* An empty arena taking chunks of chunk_size bytes (0: 64 KiB). */
void cy_arena_init(cy_arena *a, size_t chunk_size);

/* n bytes aligned to 16, or NULL (and a->oom set) when out of memory. */
void *cy_arena_alloc(cy_arena *a, size_t n);

/* The same, zeroed. */
void *cy_arena_calloc(cy_arena *a, size_t n);

/* Everything allocated after `cy_arena_save` is released by `restore`. */
cy_arena_mark cy_arena_save(const cy_arena *a);
void cy_arena_restore(cy_arena *a, cy_arena_mark m);

/* Empties the arena but keeps its first chunk for reuse. */
void cy_arena_reset(cy_arena *a);

/* Releases every chunk; the arena is empty and usable again. */
void cy_arena_free(cy_arena *a);

#endif /* CY_RUNTIME_ARENA_H */
