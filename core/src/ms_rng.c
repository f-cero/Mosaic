/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_rng.c: PCG32. See ms_rng.h for why this one. */
#include "mosaic/ms_rng.h"

/* PCG32 (XSH-RR), the constants as published. */
#define MS_RNG_MULT   6364136223846793005ull
#define MS_RNG_INC    11634580027462260723ull   /* (54 << 1) | 1, the demo stream */

void ms_rng_seed(ms_rng_t *r, uint32_t seed, uint32_t stream)
{
    if (!r) return;
    r->state = 0u;
    r->inc = ((uint64_t)stream << 1u) | 1u;     /* the stream must be odd */
    ms_rng_u32(r);                              /* discard: advances to the stream */
    r->state += (uint64_t)seed;                 /* the seed itself, not a hash of it */
    ms_rng_u32(r);
}

uint32_t ms_rng_u32(ms_rng_t *r)
{
    if (!r) return 0u;
    const uint64_t old = r->state;
    r->state = old * MS_RNG_MULT + r->inc;
    /* XSH-RR: xorshift the high bits down, then rotate by the top five. */
    const uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    const uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

uint32_t ms_rng_below(ms_rng_t *r, uint32_t bound)
{
    if (!bound) return 0u;
    /* Lemire's multiply-and-reject: the high half of a 32x32 product is
     * uniform over bound values *if* the low half is not in the short
     * interval at the bottom, which is rejected. No division, no bias. */
    uint64_t m = (uint64_t)ms_rng_u32(r) * bound;
    uint32_t lo = (uint32_t)m;
    if (lo < bound) {
        const uint32_t threshold = (uint32_t)(0u - bound) % bound;
        while (lo < threshold) {
            m = (uint64_t)ms_rng_u32(r) * bound;
            lo = (uint32_t)m;
        }
    }
    return (uint32_t)(m >> 32);
}

int32_t ms_rng_range(ms_rng_t *r, int32_t lo, int32_t hi)
{
    if (hi <= lo) return lo;
    const uint32_t span = (uint32_t)((int64_t)hi - (int64_t)lo) + 1u;
    return (int32_t)((int64_t)lo + (int64_t)ms_rng_below(r, span));
}

void ms_rng_split(ms_rng_t *r, ms_rng_t *other)
{
    if (!r || !other) return;
    /* A second stream on the same seed: stream ids differ by one, which is the
     * cheapest way to get an independent sequence with no extra state. */
    const uint32_t stream = (uint32_t)(r->inc >> 1u);
    const uint32_t seed = (uint32_t)(r->state ^ (r->state >> 32));
    ms_rng_seed(other, seed, stream + 1u);
}
