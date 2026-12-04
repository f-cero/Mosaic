/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_in3.h: the three input signals.
 *
 * A control reports DOWN (edge), LIFT (edge) and LEVEL (is-down). The engine
 * always has all three; a cart declares which it wires, and the compiler ships
 * only those. A game that reads is_down never receives edge events, and a game
 * that only needs edges never pays for level sampling. */
#ifndef MOSAIC_MS_IN3_H
#define MOSAIC_MS_IN3_H
#include <stdint.h>

#define MS_IN_CONTROLS 16
#define MS_SIG_DOWN    1u
#define MS_SIG_LIFT    2u
#define MS_SIG_LEVEL   4u
#define MS_SIG_ALL     7u

typedef struct {
    uint8_t signal;     /* MS_SIG_DOWN | MS_SIG_LIFT | MS_SIG_LEVEL */
    uint8_t control;
    uint8_t value;      /* level only */
    uint32_t tick;      /* the tick the pad was SAMPLED, never arrival */
} ms_in_event_t;

typedef struct {
    uint8_t wire[MS_IN_CONTROLS];
    uint16_t prev;
} ms_in3_t;

void ms_in3_init(ms_in3_t *in);
void ms_in3_wire(ms_in3_t *in, uint8_t control, uint8_t mask);
/* Decode a raw pad word into at most cap events. Never emits an unwired signal. */
int  ms_in3_decode(ms_in3_t *in, uint16_t pad, uint32_t tick, ms_in_event_t *out, int cap);
int  ms_in3_shipped(const ms_in3_t *in);   /* how many signals this build ships */

#endif
