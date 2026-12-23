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
#include "mosaic/ms_occ.h"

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

/* A body on the wire is a box, and eyes sit above the feet. Published because
 * the visibility filter and anything drawing a "last seen" ghost have to agree
 * on the same box, and two constants would drift. */
#define MS_HOST_EYE_Y   8
#define MS_HOST_BODY_W 10
#define MS_HOST_BODY_H 14

typedef struct {
    uint8_t slot;                 /* destination seat                        */
    size_t  len;
    uint8_t bytes[MS_NET_MAX_PKT];
} ms_host_view_t;

typedef struct {
    ms_cart_t     cart;       /* borrows the caller's cart bytes             */
    ms_core_t     core;
    ms_game_t     game;
    ms_net_host_t net;
    ms_input_t    pad[MS_NET_MAX_CLIENTS];
    uint32_t      frame;      /* frames the simulation has actually stepped  */
    uint32_t      states_sent;
    uint32_t      hidden;     /* entity records withheld from at least one seat */

    /* What each seat has been allowed to see, and where it last saw it. A seat
     * that loses line of sight to a body is told where that body was, not where
     * it is: ms_host_filter_view. */
    ms_net_ent_t  seen[MS_NET_MAX_CLIENTS][MS_NET_MAX_ENT];
    uint32_t      seen_mask[MS_NET_MAX_CLIENTS];

    /* What was actually sent to each seat, byte for byte. A test that compares a
     * client against the CURRENT simulation is comparing two different frames;
     * comparing it against this says the wire carried what the host filtered. */
    ms_net_ent_t  last_sent[MS_NET_MAX_CLIENTS][MS_NET_MAX_ENT];
    uint8_t       last_count[MS_NET_MAX_CLIENTS];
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
 * Returns 1 when the simulation advanced, 0 when nobody is seated or the frame
 * was not stepped. A host with no clients does not run the world forward —
 * players should not join a match that has already been playing without them.
 *
 * When a state is due it is written once per connected seat into `views`, each
 * carrying only what THAT seat can see, and *n_views says how many. One packet
 * for everybody is exactly the thing that leaks an unseen player's position, so
 * the host does not offer that shape. */
int ms_host_frame(ms_host_t *h, ms_host_view_t *views, int cap, int *n_views);

/* The occluder world a cart presents to the sight query. A platformer is its
 * room's solid cells; a cart with no geometry of its own occludes nothing. */
void ms_host_world(const ms_host_t *h, ms_occ_world_t *w);

/* The rule, as a pure function, so it can be tested without a cartridge: given
 * an eye, the truth, and what this seat has seen before, produce the view this
 * seat may be sent. `seen`/`seen_mask` are the seat's memory and are updated. */
int ms_host_filter_view(const ms_occ_world_t *w, int32_t eye_x, int32_t eye_y,
                        const ms_net_ent_t *in, int n, int self_id,
                        ms_net_ent_t *seen, uint32_t *seen_mask,
                        ms_net_ent_t *out, int cap);

/* The current truth as net entities: id 0 is the player, 1.. are actors.
 * Returns the count, or a negative on a null host. */
int ms_host_snapshot(const ms_host_t *h, ms_net_ent_t *ent, int cap);

int ms_host_clients(const ms_host_t *h);
const ms_input_t *ms_host_pad(const ms_host_t *h, int slot);

#endif
