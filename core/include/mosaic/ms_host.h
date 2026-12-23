/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_host.h: the Topology A host (PLAT-038, docs/23).
 *
 * The endpoint artifact docs/23 demands is "a server program that loads a cart —
 * not a cart". This is that program's body: it owns one cartridge, one
 * simulation, and one set of seats. It has no socket in it. A shell feeds it
 * packets and carries away replies, which is what lets the same host run over
 * UDP, over a cable, or in a test with the network removed.
 *
 * What lives where:
 *   cart   — content and rules. The host does not know what a shot is.
 *   netcore— wire format and session rules (ms_net.h).
 *   here   — the frame loop: remote pads become local pads, the sim steps once,
 *            and the sim's truth is published as entities.
 *
 * Slot 0 drives the player. What slots 1..3 mean is the CART's business: today's
 * platformer has one body, so they are seats a future cart can put a character
 * in. The host never invents a second player, because that would be a gameplay
 * rule living in the host — exactly the deployment mistake docs/23 exists to stop.
 */
#ifndef MOSAIC_MS_HOST_H
#define MOSAIC_MS_HOST_H
#include "mosaic/ms_cart.h"
#include "mosaic/ms_core.h"
#include "mosaic/ms_game.h"
#include "mosaic/ms_input.h"
#include "mosaic/ms_net.h"

/* A seat is freed after three seconds of silence: long enough to survive a Wi-Fi
 * hiccup, short enough that a power-cycled handheld gets its own seat back. */
#define MS_HOST_SILENT_FRAMES 180u

/* Entity flags, published so a client can draw intent (facing, airborne) and so
 * the "only the lunge hurts" rule survives the wire. */
enum {
    MS_NET_EF_ALIVE  = 1u << 0,
    MS_NET_EF_FACE_R = 1u << 1,
    MS_NET_EF_GROUND = 1u << 2,
    MS_NET_EF_HURTS  = 1u << 3
};

typedef struct {
    ms_cart_t     cart;       /* borrows the caller's cart bytes             */
    ms_core_t     core;
    ms_game_t     game;
    ms_net_host_t net;
    ms_input_t    pad[MS_NET_MAX_CLIENTS];
    uint32_t      frame;      /* frames the simulation has actually stepped  */
    uint32_t      states_sent;
} ms_host_t;

/* `fb` is 320x240 RGB565 and `arena` is the VM arena (8 KiB is plenty); both are
 * borrowed for the life of the host. `cart_bytes` is likewise borrowed. */
int  ms_host_open(ms_host_t *h, const uint8_t *cart_bytes, size_t len,
                  uint16_t *fb, void *arena, size_t arena_bytes);
void ms_host_close(ms_host_t *h);

/* One packet in. Returns what ms_net_host_recv returns: 1 with a reply written,
 * 0 for nothing owed, MS_NET_WANT_KEY for a keyframe now owed, or a refusal. */
int ms_host_packet(ms_host_t *h, const uint8_t *buf, size_t len,
                   uint8_t *reply, size_t cap, size_t *reply_len);

/* Step one 60 Hz frame, then publish state if the netcore says it is due.
 * Returns 1 when the simulation advanced, 0 when nobody is seated. A host with
 * no clients does not run the world forward — players should not join a match
 * that has already been playing without them. */
int ms_host_frame(ms_host_t *h, uint8_t *out, size_t cap, size_t *out_len);

/* The current truth as net entities: id 0 is the player, 1.. are actors.
 * Returns the count, or a negative on a null host. */
int ms_host_snapshot(const ms_host_t *h, ms_net_ent_t *ent, int cap);

int ms_host_clients(const ms_host_t *h);
const ms_input_t *ms_host_pad(const ms_host_t *h, int slot);

#endif
