/*
 * R's default random number generator (Mersenne-Twister, set.seed()
 * scrambling, unif_rand()), so that seeded jitter matches ggplot2's.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RUNTIME_RNG_H
#define CC_RUNTIME_RNG_H

#include <stdint.h>

/* ccplot is deterministic: positions without a seed use this one
 * (ggplot2 picks a random seed instead). */
#define CC_DEFAULT_SEED 1u

typedef struct {
    uint32_t mt[624];
    int mti;   /* next word to output */
    int fresh; /* the state needs a twist before the next output */
} cc_rng;

/* set.seed(seed) */
void cc_rng_seed(cc_rng *r, uint32_t seed);

/* runif(1): uniform in (0, 1) */
double cc_rng_unif(cc_rng *r);

#endif /* CC_RUNTIME_RNG_H */
