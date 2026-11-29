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
    /* Computes parameters that need every panel of the layer (ggplot2's
     * setup_params), e.g. n for preserve = "single". Optional. */
    void (*setup)(cc_ldata *const *panels, int npanels, cc_pos_params *pp);
    /* Adjusts one panel's layer data in place. 0, or -1 with `err` set. */
    int (*compute)(cc_ldata *d, const cc_pos_params *pp, char *err, size_t errsz);
} cc_position;

extern const cc_position CC_POS_IDENTITY;
extern const cc_position CC_POS_STACK;
extern const cc_position CC_POS_DODGE;
extern const cc_position CC_POS_DODGE2;
extern const cc_position CC_POS_FILL;
extern const cc_position CC_POS_NUDGE;
extern const cc_position CC_POS_JITTER;

/* "identity", "stack", "fill", "dodge", "dodge2", "nudge", "jitter";
 * NULL if unknown. */
const cc_position *cc_position_find(const char *name);

/* Parameters with every field unset (NaN / 0). */
cc_pos_params cc_pos_params_default(void);

/*
 * Parses a position spec: a name, optionally followed by parameters as
 * written by position_dodge() & co, e.g. "dodge2(width=0.75,padding=0.2)".
 * Returns the position and fills `pp`, or NULL with `err` set.
 */
const cc_position *cc_position_parse(const char *spec, cc_pos_params *pp, char *err, size_t errsz);

#endif /* CC_POSITION_POSITION_H */
