/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_net.c: see ms_net.h. All multi-byte fields are little-endian on
 * the wire, written byte by byte so this compiles and behaves the same on the
 * device, the host and a big-endian machine nobody owns. */
#include <string.h>
#include "mosaic/ms_net.h"

#define MS_NET_MAGIC   0x4Du
#define MS_NET_VERSION 1u

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void puti16(uint8_t *p, int16_t v) { put16(p, (uint16_t)v); }
static int16_t geti16(const uint8_t *p) { return (int16_t)get16(p); }

static uint16_t crc16(const uint8_t *d, size_t n)
{
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c ^= (uint16_t)((uint16_t)d[i] << 8);
        for (int b = 0; b < 8; b++)
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
    }
    return c;
}

static size_t begin(uint8_t *out, size_t cap, uint8_t kind, uint8_t slot,
                    uint16_t seq, uint16_t frame)
{
    if (!out || cap < MS_NET_HDR + MS_NET_CRC_LEN) return 0;
    out[0] = MS_NET_MAGIC;
    out[1] = MS_NET_VERSION;
    out[2] = kind;
    out[3] = slot;
    put16(out + 4, seq);
    put16(out + 6, frame);
    return MS_NET_HDR;
}

/* `body` is the payload length; the CRC lands on the two bytes after it. */
static size_t finish(uint8_t *out, size_t body)
{
    put16(out + body, crc16(out, body));
    return body + MS_NET_CRC_LEN;
}

/* ---- parse: the single choke point -------------------------------------- */

int ms_net_parse(const uint8_t *buf, size_t len, ms_net_pkt_t *out)
{
    if (!out) return MS_NET_SHORT;
    memset(out, 0, sizeof(*out));
    if (!buf || len < MS_NET_HDR + MS_NET_CRC_LEN) return MS_NET_SHORT;
    if (buf[0] != MS_NET_MAGIC)   return MS_NET_MAGIC;
    if (buf[1] != MS_NET_VERSION) return MS_NET_VERSION;
    /* The tail is the checksum and it covers everything before itself, so the
     * comparison happens before any field is trusted. */
    if (get16(buf + len - MS_NET_CRC_LEN) != crc16(buf, len - MS_NET_CRC_LEN))
        return MS_NET_CRC;

    out->kind  = buf[2];
    out->slot  = buf[3];
    out->seq   = get16(buf + 4);
    out->frame = get16(buf + 6);

    switch (out->kind) {
    case MS_NET_HELLO:
        if (len != MS_NET_HDR + 2u + MS_NET_CRC_LEN) return MS_NET_LENGTH;
        out->u.hello.nonce = get16(buf + MS_NET_HDR);
        return MS_NET_OK;
    case MS_NET_WELCOME:
        if (len != MS_NET_HDR + 1u + MS_NET_CRC_LEN) return MS_NET_LENGTH;
        out->slot = buf[MS_NET_HDR];    /* the grant is the payload, not the address */
        return MS_NET_OK;
    case MS_NET_INPUT:
        if (len != MS_NET_HDR + 7u + MS_NET_CRC_LEN) return MS_NET_LENGTH;
        out->u.in.pad   = get16(buf + MS_NET_HDR);
        out->u.in.tx    = geti16(buf + MS_NET_HDR + 2);
        out->u.in.ty    = geti16(buf + MS_NET_HDR + 4);
        out->u.in.flags = buf[MS_NET_HDR + 6];
        return MS_NET_OK;
    case MS_NET_KEYREQ:
        if (len != MS_NET_HDR + MS_NET_CRC_LEN) return MS_NET_LENGTH;
        return MS_NET_OK;
    case MS_NET_STATE: {
        if (len < MS_NET_HDR + 2u + MS_NET_CRC_LEN) return MS_NET_LENGTH;
        out->u.st.flags = buf[MS_NET_HDR];
        out->u.st.count = buf[MS_NET_HDR + 1];
        if (out->u.st.count > MS_NET_MAX_ENT) return MS_NET_COUNT;
        if (len != MS_NET_HDR + 2u + (size_t)out->u.st.count * MS_NET_ENT_LEN
                + MS_NET_CRC_LEN)
            return MS_NET_LENGTH;
        for (unsigned i = 0; i < out->u.st.count; i++) {
            const uint8_t *r = buf + MS_NET_HDR + 2u + (size_t)i * MS_NET_ENT_LEN;
            ms_net_ent_t *e = &out->u.st.ent[i];
            e->id    = r[0];
            e->x     = geti16(r + 1);
            e->y     = geti16(r + 3);
            e->flags = r[5];
            e->anim  = r[6];
            e->hp    = r[7];
            e->res   = 0;
        }
        return MS_NET_OK;
    }
    default:
        return MS_NET_KIND;
    }
}

/* ---- builders ----------------------------------------------------------- */

size_t ms_net_build_hello(uint8_t *out, size_t cap, uint16_t nonce)
{
    if (cap < MS_NET_HDR + 2u + MS_NET_CRC_LEN) return 0;
    begin(out, cap, MS_NET_HELLO, 0xFFu, 0, 0);
    put16(out + MS_NET_HDR, nonce);
    return finish(out, MS_NET_HDR + 2u);
}

size_t ms_net_build_welcome(uint8_t *out, size_t cap, uint8_t slot)
{
    if (cap < MS_NET_HDR + 1u + MS_NET_CRC_LEN) return 0;
    begin(out, cap, MS_NET_WELCOME, slot, 0, 0);
    out[MS_NET_HDR] = slot;
    return finish(out, MS_NET_HDR + 1u);
}

size_t ms_net_build_input(uint8_t *out, size_t cap, uint8_t slot,
                          uint16_t seq, uint16_t frame, const ms_net_input_t *in)
{
    if (cap < MS_NET_HDR + 7u + MS_NET_CRC_LEN || !in) return 0;
    begin(out, cap, MS_NET_INPUT, slot, seq, frame);
    put16(out + MS_NET_HDR, in->pad);
    puti16(out + MS_NET_HDR + 2, in->tx);
    puti16(out + MS_NET_HDR + 4, in->ty);
    out[MS_NET_HDR + 6] = in->flags;
    return finish(out, MS_NET_HDR + 7u);
}

size_t ms_net_build_state(uint8_t *out, size_t cap, uint8_t slot, uint16_t seq,
                          uint16_t frame, uint8_t flags,
                          const ms_net_ent_t *ent, uint8_t count)
{
    if (count > MS_NET_MAX_ENT) return 0;
    const size_t body = MS_NET_HDR + 2u + (size_t)count * MS_NET_ENT_LEN;
    if (cap < body + MS_NET_CRC_LEN) return 0;
    begin(out, cap, MS_NET_STATE, slot, seq, frame);
    out[MS_NET_HDR] = flags;
    out[MS_NET_HDR + 1] = count;
    for (unsigned i = 0; i < count; i++) {
        uint8_t *r = out + MS_NET_HDR + 2u + (size_t)i * MS_NET_ENT_LEN;
        r[0] = ent[i].id;
        puti16(r + 1, ent[i].x);
        puti16(r + 3, ent[i].y);
        r[5] = ent[i].flags;
        r[6] = ent[i].anim;
        r[7] = ent[i].hp;
    }
    return finish(out, body);
}

size_t ms_net_build_keyreq(uint8_t *out, size_t cap, uint8_t slot)
{
    if (cap < MS_NET_HDR + MS_NET_CRC_LEN) return 0;
    begin(out, cap, MS_NET_KEYREQ, slot, 0, 0);
    return finish(out, MS_NET_HDR);
}

/* ---- host --------------------------------------------------------------- */

void ms_net_host_init(ms_net_host_t *h)
{
    if (!h) return;
    memset(h, 0, sizeof(*h));
    h->out_seq = 1;
}

int ms_net_host_join(ms_net_host_t *h)
{
    if (!h) return -1;
    for (int i = 0; i < MS_NET_MAX_CLIENTS; i++)
        if (!h->slot[i].connected) {
            memset(&h->slot[i], 0, sizeof(h->slot[i]));
            h->slot[i].connected = 1;
            return i;
        }
    return -1;
}

int ms_net_host_recv(ms_net_host_t *h, const uint8_t *buf, size_t len,
                     uint8_t *reply, size_t cap, size_t *reply_len)
{
    if (!h) return MS_NET_SHORT;
    if (reply_len) *reply_len = 0;

    ms_net_pkt_t p;
    const int rc = ms_net_parse(buf, len, &p);
    if (rc < 0) { h->rejected++; return rc; }

    switch (p.kind) {
    case MS_NET_HELLO: {
        const int s = ms_net_host_join(h);
        if (s < 0) { h->rejected++; return MS_NET_COUNT; }
        if (reply && reply_len) *reply_len = ms_net_build_welcome(reply, cap, (uint8_t)s);
        return 1;
    }
    case MS_NET_INPUT: {
        if (p.slot >= MS_NET_MAX_CLIENTS || !h->slot[p.slot].connected) {
            h->rejected++; return MS_NET_SLOT_UNKNOWN;
        }
        ms_net_slot_t *s = &h->slot[p.slot];
        const int16_t d = (int16_t)(p.seq - s->seq);
        if (d <= 0) { s->rejected++; h->rejected++; return MS_NET_STALE; }
        s->seq = p.seq;
        s->frame = p.frame;
        s->in = p.u.in;
        s->silent = 0;               /* a seat speaking is a seat still occupied */
        s->accepted++;
        return 0;
    }
    case MS_NET_KEYREQ: {
        if (p.slot >= MS_NET_MAX_CLIENTS || !h->slot[p.slot].connected) {
            h->rejected++; return MS_NET_SLOT_UNKNOWN;
        }
        h->want_key = 1;             /* answered by the next frame, not in-line */
        return MS_NET_WANT_KEY;
    }
    default:
        h->rejected++;
        return MS_NET_KIND;
    }
}

int ms_net_host_tick(ms_net_host_t *h, uint8_t *flags)
{
    if (!h) return 0;
    h->frame++;
    for (int i = 0; i < MS_NET_MAX_CLIENTS; i++)
        if (h->slot[i].connected && h->slot[i].silent < 0xFFFFu) h->slot[i].silent++;

    uint8_t f;
    if (h->want_key) {
        /* A repair outranks the cadence: send it now. key_acc restarts at 1 so
         * the next scheduled key is five states later rather than immediate. */
        f = MS_NET_STATE_KEY;
        h->want_key = 0;
        h->state_acc = 0;
        h->key_acc = 1;
    } else {
        if (++h->state_acc < MS_NET_STATE_DIV) return 0;
        h->state_acc = 0;
        /* The first state a session ever sends is a keyframe, then one every
         * MS_NET_KEY_DIV states: a client that joined mid-match converges in
         * 0.6 s instead of waiting for the next natural key. */
        f = (h->key_acc % MS_NET_KEY_DIV) == 0 ? MS_NET_STATE_KEY : 0;
        h->key_acc++;
    }
    if (flags) *flags = f;
    return 1;
}

int ms_net_host_frame(ms_net_host_t *h, const ms_net_ent_t *ent, uint8_t count,
                      uint8_t *out, size_t cap, size_t *out_len)
{
    if (!h) return 0;
    if (out_len) *out_len = 0;
    uint8_t flags;
    if (!ms_net_host_tick(h, &flags)) return 0;

    const size_t n = ms_net_build_state(out, cap, 0xFFu, h->out_seq++, h->frame,
                                        flags, ent, count);
    if (!n) return 0;
    if (out_len) *out_len = n;
    return 1;
}

int ms_net_host_expire(ms_net_host_t *h, uint16_t limit)
{
    if (!h) return 0;
    int dropped = 0;
    for (int i = 0; i < MS_NET_MAX_CLIENTS; i++) {
        if (h->slot[i].connected && h->slot[i].silent > limit) {
            memset(&h->slot[i], 0, sizeof(h->slot[i]));
            dropped++;
        }
    }
    return dropped;
}

/* ---- client ------------------------------------------------------------- */

void ms_net_client_init(ms_net_client_t *c, uint16_t nonce)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->nonce = nonce;
    c->slot = 0xFFu;
}

int ms_net_client_recv(ms_net_client_t *c, const uint8_t *buf, size_t len,
                       ms_net_ent_t *ent, uint8_t *count)
{
    if (!c) return MS_NET_SHORT;
    if (count) *count = 0;

    ms_net_pkt_t p;
    const int rc = ms_net_parse(buf, len, &p);
    if (rc < 0) return rc;

    if (p.kind == MS_NET_WELCOME) {
        if (p.slot >= MS_NET_MAX_CLIENTS) return MS_NET_SLOT_UNKNOWN;
        c->joined = 1; c->slot = p.slot;
        return MS_NET_OK;
    }
    if (p.kind != MS_NET_STATE) return MS_NET_KIND;

    const uint8_t key = (p.u.st.flags & MS_NET_STATE_KEY) != 0;

    if (!key) {
        /* A gap is a gap: ordered-and-reliable is the stated transport, so a
         * missing seq means something upstream lost a packet. Do not paper over
         * it - mark the client desynced and let it ask for a keyframe. */
        if (c->desynced) return MS_NET_STALE;
        if (c->seq_in && p.seq != (uint16_t)(c->seq_in + 1u)) {
            c->desynced = 1; c->need_key = 1; c->gaps++;
            return MS_NET_STALE;
        }
    }

    c->seq_in = p.seq;
    c->frame = p.frame;
    if (key) { c->desynced = 0; c->need_key = 0; }
    if (count) *count = p.u.st.count;
    if (ent && p.u.st.count) memcpy(ent, p.u.st.ent,
                                    (size_t)p.u.st.count * sizeof(ms_net_ent_t));
    return MS_NET_OK;
}

size_t ms_net_client_input(ms_net_client_t *c, const ms_net_input_t *in,
                           uint16_t frame, uint8_t *out, size_t cap)
{
    if (!c || !c->joined) return 0;
    c->seq_out = (uint16_t)(c->seq_out + 1u);
    return ms_net_build_input(out, cap, c->slot, c->seq_out, frame, in);
}

size_t ms_net_client_keyreq(ms_net_client_t *c, uint8_t *out, size_t cap)
{
    if (!c) return 0;
    c->need_key = 0;
    return ms_net_build_keyreq(out, cap, c->slot);
}
