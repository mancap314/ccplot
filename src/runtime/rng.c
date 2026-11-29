/* SPDX-License-Identifier: MIT */
#include "runtime/rng.h"

#define MT_N 624
#define MT_M 397

void cc_rng_seed(cc_rng *r, uint32_t seed)
{
    for (int j = 0; j < 50; j++) seed = 69069u * seed + 1u; /* initial scrambling */
    seed = 69069u * seed + 1u; /* i_seed[0], the position, is reset below */
    for (int j = 0; j < MT_N; j++) {
        seed = 69069u * seed + 1u;
        r->mt[j] = seed;
    }
    r->mti = MT_N; /* FixupSeeds(): dummy[0] = 624 */
}

/* R's MT_genrand(): [0, 1) */
static double mt_genrand(cc_rng *r)
{
    static const uint32_t mag01[2] = { 0x0u, 0x9908b0dfu };
    uint32_t y;
    if (r->mti >= MT_N) {
        int kk;
        for (kk = 0; kk < MT_N - MT_M; kk++) {
            y = (r->mt[kk] & 0x80000000u) | (r->mt[kk + 1] & 0x7fffffffu);
            r->mt[kk] = r->mt[kk + MT_M] ^ (y >> 1) ^ mag01[y & 1u];
        }
        for (; kk < MT_N - 1; kk++) {
            y = (r->mt[kk] & 0x80000000u) | (r->mt[kk + 1] & 0x7fffffffu);
            r->mt[kk] = r->mt[kk + (MT_M - MT_N)] ^ (y >> 1) ^ mag01[y & 1u];
        }
        y = (r->mt[MT_N - 1] & 0x80000000u) | (r->mt[0] & 0x7fffffffu);
        r->mt[MT_N - 1] = r->mt[MT_M - 1] ^ (y >> 1) ^ mag01[y & 1u];
        r->mti = 0;
    }
    y = r->mt[r->mti++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    y ^= y >> 18;
    return (double)y * 2.3283064365386963e-10;
}

double cc_rng_unif(cc_rng *r)
{
    const double i2_32m1 = 2.328306437080797e-10; /* 1 / (2^32 - 1) */
    double x = mt_genrand(r);
    if (x <= 0.0) return 0.5 * i2_32m1; /* fixup(): strictly inside (0, 1) */
    if (1.0 - x <= 0.0) return 1.0 - 0.5 * i2_32m1;
    return x;
}
