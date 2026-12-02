/*
 * Position adjustments (ggplot2's Position objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_POSITION_POSITION_H
#define CY_POSITION_POSITION_H

#include "grammar/ldata.h"
#include "grammar/plot.h"

typedef struct cy_position {
    const char *name;
    /* Computes parameters that need every panel of the layer (ggplot2's
     * setup_params), e.g. n for preserve = "single". Optional. */
    void (*setup)(cy_ldata *const *panels, int npanels, cy_pos_params *pp);
    /* Adjusts one panel's layer data in place. 0, or -1 with `err` set. */
    int (*compute)(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz);
} cy_position;

extern const cy_position CY_POS_IDENTITY;
extern const cy_position CY_POS_STACK;
extern const cy_position CY_POS_DODGE;
extern const cy_position CY_POS_DODGE2;
extern const cy_position CY_POS_FILL;
extern const cy_position CY_POS_NUDGE;
extern const cy_position CY_POS_JITTER;

/* "identity", "stack", "fill", "dodge", "dodge2", "nudge", "jitter";
 * NULL if unknown. */
const cy_position *cy_position_find(const char *name);

/* Parameters with every field unset (NaN / 0). */
cy_pos_params cy_pos_params_default(void);

/*
 * Parses a position spec: a name, optionally followed by parameters as
 * written by position_dodge() & co, e.g. "dodge2(width=0.75,padding=0.2)".
 * Returns the position and fills `pp`, or NULL with `err` set.
 */
const cy_position *cy_position_parse(const char *spec, cy_pos_params *pp, char *err, size_t errsz);

#endif /* CY_POSITION_POSITION_H */
