/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_net.h: Topology A netcore (PLAT-038, docs/23).
 *
 * This is the part of Topology A that does not need a socket: the wire format,
 * the session state, and every rule for rejecting a packet. Transport is a
 * separate concern and a shell's job — the core takes bytes and gives bytes, so
 * it can be tested against a lossy simulated link with no network at all.
 *
 * The design follows docs/23 and nothing else:
 *   - exactly one authority; clients do not simulate, they send input and apply
 *     state, so there is no rollback and no prediction to reconcile;
 *   - ordered and reliable is defensible, so a gap is not papered over — it sets
 *     a desync flag and the client asks for a keyframe;
 *   - slot is an ADDRESS, not an identity. Anything that needs to know WHO sent a
 *     packet belongs to the transport (TLS or a pre-shared key), because a slot
 *     number in a header is trivially forged.
 */
#ifndef MOSAIC_MS_NET_H
#define MOSAIC_MS_NET_H
#include <stdint.h>
#include <stddef.h>

#define MS_NET_MAX_CLIENTS 4
#define MS_NET_MAX_ENT     32

/* Wire geometry. Public because a transport shell has to size buffers and
 * tooling has to dissect a packet, and neither should be guessing. */
/* magic, version, kind, slot, seq(2), frame(2) - then payload, then a trailing
 * 2-byte CRC over everything before it. The CRC is LAST on purpose: a checksum
 * that sits inside its own coverage range can never validate, which is exactly
 * the bug this layout replaced. */
#define MS_NET_HDR     8u
#define MS_NET_CRC_LEN 2u
#define MS_NET_ENT_LEN 8u
#define MS_NET_MAX_PKT (MS_NET_HDR + 2u + MS_NET_MAX_ENT * MS_NET_ENT_LEN)

#define MS_NET_STATE_DIV   6u    /* 60 Hz frames / 10 Hz state                */
#define MS_NET_KEY_DIV     6u    /* a keyframe every 6 states = 0.6 s          */

enum {
    MS_NET_HELLO   = 1,
    MS_NET_WELCOME = 2,
    MS_NET_INPUT   = 3,
    MS_NET_STATE   = 4,
    MS_NET_KEYREQ  = 5
};

enum { MS_NET_STATE_KEY = 1u << 0 };

/* Entity flag: the position in this record is the last place the recipient was
 * allowed to see it, not where it is now (ms_host_filter_view). A client must
 * treat it as a memory, not a fix: do not interpolate from one to the next, and
 * do not believe it for hit registration. A record that has never been seen
 * carries no position at all. */
#define MS_NET_EF_UNSEEN 0x10u

typedef struct {
    uint16_t pad;
    int16_t  tx, ty;
    uint8_t  flags;
} ms_net_input_t;

typedef struct {
    uint8_t id;
    int16_t x, y;
    uint8_t flags, anim, hp, res;
} ms_net_ent_t;

typedef struct {
    uint8_t  kind, slot;
    uint16_t seq, frame;
    union {
        struct { uint16_t nonce; } hello;
        ms_net_input_t in;
        struct { uint8_t flags, count; ms_net_ent_t ent[MS_NET_MAX_ENT]; } st;
    } u;
} ms_net_pkt_t;

/* Rejection reasons. Every one of these is a packet that reached the core and
 * was refused; a core that cannot say WHY is a core that cannot be debugged. */
enum {
    MS_NET_OK       = 0,
    MS_NET_SHORT    = -1,   /* shorter than a header                          */
    MS_NET_MAGIC    = -2,
    MS_NET_VERSION  = -3,
    MS_NET_CRC      = -4,
    MS_NET_KIND     = -5,
    MS_NET_LENGTH   = -6,   /* right header, wrong payload length for the kind */
    MS_NET_COUNT    = -7,   /* entity count out of range                      */
    MS_NET_SLOT_UNKNOWN = -8, /* addressed to a slot nobody was given          */
    MS_NET_STALE    = -9,   /* duplicate, replayed or behind the window       */
    MS_NET_WANT_KEY = 2     /* positive: a keyframe is owed for this client   */
};

int ms_net_parse(const uint8_t *buf, size_t len, ms_net_pkt_t *out);

size_t ms_net_build_hello(uint8_t *out, size_t cap, uint16_t nonce);
size_t ms_net_build_welcome(uint8_t *out, size_t cap, uint8_t slot);
size_t ms_net_build_input(uint8_t *out, size_t cap, uint8_t slot,
                          uint16_t seq, uint16_t frame, const ms_net_input_t *in);
size_t ms_net_build_state(uint8_t *out, size_t cap, uint8_t slot, uint16_t seq,
                          uint16_t frame, uint8_t flags,
                          const ms_net_ent_t *ent, uint8_t count);
size_t ms_net_build_keyreq(uint8_t *out, size_t cap, uint8_t slot);

/* ---- host ---------------------------------------------------------------- */

typedef struct {
    uint8_t  connected;
    uint16_t seq;            /* highest input seq accepted                    */
    uint16_t frame;          /* frame that input was stamped for              */
    ms_net_input_t in;       /* last known input — held, never zeroed on loss */
    uint16_t silent;         /* frames since the last accepted input          */
    uint32_t accepted, rejected;
} ms_net_slot_t;

typedef struct {
    ms_net_slot_t slot[MS_NET_MAX_CLIENTS];
    uint16_t frame;
    uint16_t out_seq;
    uint8_t  state_acc, key_acc, want_key;
    uint32_t rejected;
} ms_net_host_t;

void ms_net_host_init(ms_net_host_t *h);

/* Returns the slot that a HELLO was granted, or -1. */
int ms_net_host_join(ms_net_host_t *h);

/* Consume one packet. Returns 1 when a reply was written into `reply`,
 * 0 when nothing is owed, and a negative MS_NET_* when refused. */
int ms_net_host_recv(ms_net_host_t *h, const uint8_t *buf, size_t len,
                     uint8_t *reply, size_t cap, size_t *reply_len);

/* Advance one game frame; emit a state packet when the 10 Hz clock says so.
 * A client that asked for a keyframe is answered on the very next frame, without
 * waiting for the 10 Hz slot — a repair that arrives a tenth of a second late is
 * a repair the player already noticed. */
/* The cadence on its own: silent counters, the keyframe schedule, and a forced
 * key when a client asked for one. 1 = a state is due this frame, with *flags.
 * Split out so a host that fans one packet out per seat advances the schedule
 * once, instead of once per seat. */
int ms_net_host_tick(ms_net_host_t *h, uint8_t *flags);

/* The broadcast form: one packet everybody can read, for a game where every seat
 * may see every entity. The per-seat form lives in ms_host.c. */
int ms_net_host_frame(ms_net_host_t *h, const ms_net_ent_t *ent, uint8_t count,
                      uint8_t *out, size_t cap, size_t *out_len);

/* Free slots whose client has said nothing for more than `limit` frames, so a
 * player who power-cycles can rejoin without the host accumulating ghosts. A
 * slot is a seat at the table, not a person. */
int ms_net_host_expire(ms_net_host_t *h, uint16_t limit);

/* ---- client ------------------------------------------------------------- */

typedef struct {
    uint8_t  joined, slot;
    uint16_t nonce;
    uint16_t seq_out, seq_in;   /* seq_in = last state applied               */
    uint16_t frame;
    uint8_t  desynced, need_key;
    uint32_t gaps;
} ms_net_client_t;

void ms_net_client_init(ms_net_client_t *c, uint16_t nonce);

int ms_net_client_recv(ms_net_client_t *c, const uint8_t *buf, size_t len,
                       ms_net_ent_t *ent, uint8_t *count);

size_t ms_net_client_input(ms_net_client_t *c, const ms_net_input_t *in,
                           uint16_t frame, uint8_t *out, size_t cap);
size_t ms_net_client_keyreq(ms_net_client_t *c, uint8_t *out, size_t cap);

#endif
