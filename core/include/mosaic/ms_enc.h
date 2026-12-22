/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_enc.h: the encoder event API (PLAT-020, docs/24 §7).
 *
 * The hardware's only obligation is a free-running quadrature counter per
 * encoder. Everything else — absolute position, per-frame direction, push
 * edges — is engine-side, because the counter is 16-bit and a player can turn
 * faster than one read per frame would see.
 *
 * The two properties that matter, and why they are not free:
 *
 *   NO COALESCING. Read once per frame and a quick left-right flick reads as
 *   "did not move": the two halves cancel and the reversal disappears. So the
 *   API takes SAMPLES, not frames — call ms_enc_sample() as often as the counter
 *   can be read, and ms_enc_frame() once per rendered frame. A frame that swung
 *   out and came back reports delta 0 with swing 8 and one reversal, so a
 *   consumer that cares about the turn (a view, a menu scroll) can honour it.
 *
 *   ABSOLUTE SURVIVES SLEEP. The counter may be cleared across a power event and
 *   is certainly truncated to 16 bits; position is kept in 32 bits here and
 *   folded across the wrap, so the total is continuous for as long as the
 *   session lives.
 */
#ifndef MOSAIC_MS_ENC_H
#define MOSAIC_MS_ENC_H
#include <stdint.h>

typedef struct {
    int32_t  pos;        /* absolute detents since init, wrap-corrected         */
    int32_t  prev;       /* pos at the start of this frame                      */
    int16_t  delta;      /* net movement this frame                             */
    int16_t  swing;      /* furthest excursion either way, never netted          */
    uint8_t  reversals;  /* direction changes within the frame                   */
    uint8_t  push;       /* push held this frame                                */
    uint8_t  push_edge;  /* push went down this frame                           */
    uint8_t  res;

    /* accumulators for the frame in progress */
    uint16_t raw;        /* last raw counter read                               */
    int16_t  acc;        /* running sum since the frame began                   */
    int16_t  hi, lo;     /* excursion bounds since the frame began              */
    int8_t   last_dir;   /* sign of the last non-zero step                      */
    uint8_t  rev;
    uint8_t  edge;
} ms_enc_t;

void ms_enc_init(ms_enc_t *e, uint16_t raw);

/* One counter read. Call as often as you like; the results are order-sensitive
 * on purpose, because a reversal IS an ordering fact. */
void ms_enc_sample(ms_enc_t *e, uint16_t raw, uint8_t push_raw);

/* Close the frame: publish delta/swing/reversals and fold into position. */
void ms_enc_frame(ms_enc_t *e);

/* After a suspend the counter may have moved or been cleared. This folds the
 * difference into position without reporting it as play input, so the absolute
 * stays continuous and no phantom turn reaches the game. */
void ms_enc_resume(ms_enc_t *e, uint16_t raw);

#endif
