/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_rng.h: the one random number generator in the platform.
 *
 * PCG32 (O'Neill, 2014), the XSH-RR variant. 64-bit state, 32-bit output,
 * period 2^64 per stream. It is here rather than in the VM because the VM is
 * not the only thing that will need it (the shell, the Director's own tools,
 * net_test's packet damage).
 *
 * Why PCG32 and not a hand-rolled xorshift: the platform promises that the same
 * seed produces the same level on every unit, and that promise is only worth
 * something if the generator is *written down* — algorithm, constants and all —
 * so a second implementation (a port, a reimplementation in the Studio) can be
 * checked against it. `tools/rng_test.c` checks it against the published
 * reference vectors, which is the only way to know a generator is the generator
 * you say it is.
 *
 * It is not a cryptographic generator. Nothing in this platform needs one.
 */
#ifndef MOSAIC_MS_RNG_H
#define MOSAIC_MS_RNG_H
#include "mosaic/ms_types.h"

typedef struct {
    uint64_t state;
    uint64_t inc;      /* stream selector, always odd */
} ms_rng_t;

/* Seed `r` with `seed` on stream `stream`. Any 32-bit seed is valid, including
 * 0 — unlike a bare xorshift, whose zero state is a fixed point. */
void     ms_rng_seed(ms_rng_t *r, uint32_t seed, uint32_t stream);

/* The raw 32-bit draw. */
uint32_t ms_rng_u32(ms_rng_t *r);

/* Uniform in [0, bound). Unbiased: `%` is not used, because `%` makes low
 * values more likely and a Director picking from 3 options must not favour the
 * first one. bound == 0 returns 0. */
uint32_t ms_rng_below(ms_rng_t *r, uint32_t bound);

/* Uniform in [lo, hi], inclusive on both ends, for the common case. */
int32_t  ms_rng_range(ms_rng_t *r, int32_t lo, int32_t hi);

/* Two independent streams from one seed, for "the level rolls and the enemy
 * placement rolls" without one draw sequence starving the other. */
void     ms_rng_split(ms_rng_t *r, ms_rng_t *other);

#endif
