/*
 * The Mersenne Twister MT19937 (Matsumoto and Nishimura, "Mersenne
 * Twister: a 623-dimensionally equidistributed uniform pseudo-random number
 * generator", ACM TOMACS 8(1), 1998), written from its definition:
 *
 *   x[k+n] = x[k+m] XOR ((upper bit of x[k] | lower 31 bits of x[k+1]) A)
 *
 * with n = 624, m = 397, A the companion matrix of a = 0x9908B0DF, and the
 * output tempered by the shifts and masks of the paper. Words are produced
 * one at a time on a circular buffer.
 *
 * Seeding reproduces R's set.seed(seed) for this generator, so that jitter
 * matches R: the seed goes through the linear congruential map
 * s -> 69069 s + 1 (mod 2^32) fifty times, then each following value of the
 * same map fills the state, the first value being R's position slot and
 * the next 624 the state words; generation starts with a full twist.
 * Uniforms are the tempered word times 2^-32, kept strictly inside (0, 1).
 * SPDX-License-Identifier: MIT
 */
#include "runtime/rng.h"

enum { MT_WORDS = 624, MT_SHIFT = 397 };

static uint32_t lcg(uint32_t s) { return 69069u * s + 1u; }

void cc_rng_seed(cc_rng *r, uint32_t seed)
{
    uint32_t s = seed;
    for (int k = 0; k < 50; k++) s = lcg(s);
    s = lcg(s); /* R's position slot */
    for (int k = 0; k < MT_WORDS; k++) {
        s = lcg(s);
        r->mt[k] = s;
    }
    r->mti = 0;
    r->fresh = 1; /* every word is replaced before it is used */
}

/* Replaces word k by the recurrence (the words it reads are already
 * replaced when they precede k in this pass, as the definition requires). */
static void twist_one(cc_rng *r, int k)
{
    uint32_t hi = r->mt[k] & 0x80000000u;
    uint32_t lo = r->mt[(k + 1) % MT_WORDS] & 0x7fffffffu;
    uint32_t v = hi | lo;
    uint32_t xa = (v >> 1) ^ ((v & 1u) ? 0x9908b0dfu : 0u);
    r->mt[k] = r->mt[(k + MT_SHIFT) % MT_WORDS] ^ xa;
}

static uint32_t next_word(cc_rng *r)
{
    if (r->fresh) { /* the seeded words are the previous generation */
        for (int k = 0; k < MT_WORDS; k++) twist_one(r, k);
        r->fresh = 0;
        r->mti = 0;
    }
    uint32_t y = r->mt[r->mti];
    if (++r->mti == MT_WORDS) {
        r->mti = 0;
        r->fresh = 1;
    }
    /* tempering */
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    y ^= y >> 18;
    return y;
}

double cc_rng_unif(cc_rng *r)
{
    const double eps = 0.5 / 4294967295.0; /* half of 1 / (2^32 - 1) */
    double x = (double)next_word(r) * (1.0 / 4294967296.0);
    if (x <= 0.0) return eps;
    if (x >= 1.0) return 1.0 - eps;
    return x;
}
