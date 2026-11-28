/*
 * Position adjustments (ggplot2's Position objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_POSITION_POSITION_H
#define CC_POSITION_POSITION_H

#include "grammar/ldata.h"
#include "grammar/plot.h"

typedef struct cc_position {
    const char *name;
    /* Adjusts layer data in place. 0, or -1 with `err` set. */
    int (*compute)(cc_ldata *d, const cc_layer *l, char *err, size_t errsz);
} cc_position;

extern const cc_position CC_POS_IDENTITY;
extern const cc_position CC_POS_STACK;

/* "identity", "stack"; NULL if unknown. */
const cc_position *cc_position_find(const char *name);

#endif /* CC_POSITION_POSITION_H */
