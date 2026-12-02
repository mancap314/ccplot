/*
 * R's default random number generator (Mersenne-Twister, set.seed()
 * scrambling, unif_rand()), so that seeded jitter matches ggplot2's.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RUNTIME_RNG_H
#define CY_RUNTIME_RNG_H

#include <stdint.h>

/* cyplot is deterministic: positions without a seed use this one
 * (ggplot2 picks a random seed instead). */
#define CY_DEFAULT_SEED 1u

typedef struct {
    uint32_t mt[624];
    int mti;   /* next word to output */
    int fresh; /* the state needs a twist before the next output */
} cy_rng;

/* set.seed(seed) */
void cy_rng_seed(cy_rng *r, uint32_t seed);

/* runif(1): uniform in (0, 1) */
double cy_rng_unif(cy_rng *r);

#endif /* CY_RUNTIME_RNG_H */
