/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_enc.c: see ms_enc.h. */
#include <string.h>
#include "mosaic/ms_enc.h"

/* A 16-bit counter wraps; unsigned subtraction reinterpreted as signed is exact
 * for any move smaller than half the range, which is every move a human can make
 * between two reads. */
static int16_t wrap_delta(uint16_t now, uint16_t prev)
{
    return (int16_t)(uint16_t)(now - prev);
}

void ms_enc_init(ms_enc_t *e, uint16_t raw)
{
    if (!e) return;
    memset(e, 0, sizeof(*e));
    e->raw = raw;
}

void ms_enc_sample(ms_enc_t *e, uint16_t raw, uint8_t push_raw)
{
    if (!e) return;
    const int16_t d = wrap_delta(raw, e->raw);
    e->raw = raw;

    if (d != 0) {
        e->acc = (int16_t)(e->acc + d);
        if (e->acc > e->hi) e->hi = e->acc;
        if (e->acc < e->lo) e->lo = e->acc;
        const int8_t dir = d > 0 ? 1 : -1;
        if (e->last_dir && dir != e->last_dir) e->rev++;
        e->last_dir = dir;
    }

    if (push_raw && !e->push) e->edge = 1;
    e->push = push_raw ? 1u : 0u;
}

void ms_enc_frame(ms_enc_t *e)
{
    if (!e) return;
    e->prev  = e->pos;
    e->pos  += e->acc;
    e->delta = e->acc;
    e->swing = (int16_t)(e->hi > (int16_t)-e->lo ? e->hi : (int16_t)-e->lo);
    e->reversals  = e->rev;
    e->push_edge  = e->edge;

    e->acc = 0; e->hi = 0; e->lo = 0;
    e->rev = 0; e->edge = 0;
    /* last_dir is deliberately NOT cleared: the first step of the next frame is
     * compared against the last step of this one, so a flick that straddles a
     * frame boundary is still seen as one reversal rather than two starts. */
}

void ms_enc_resume(ms_enc_t *e, uint16_t raw)
{
    if (!e) return;
    e->pos += wrap_delta(raw, e->raw);
    e->prev = e->pos;
    e->raw = raw;
    e->acc = 0; e->hi = 0; e->lo = 0;
    e->rev = 0; e->edge = 0; e->last_dir = 0;
    e->delta = 0; e->swing = 0; e->reversals = 0; e->push = 0; e->push_edge = 0;
}
