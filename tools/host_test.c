/* SPDX-License-Identifier: Apache-2.0 */
/* Four-client soak for the Topology A netcore (PLAT-038).
 *
 * No sockets on purpose: this is the session layer under a link that drops,
 * duplicates, reorders and corrupts, run long enough that a counter would
 * overflow if one were going to. `mosaic host --selftest` covers the socket path;
 * this covers the rules. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_net.h"

#define NC 4
#define PAD_RIGHT 0x0008u

static int fails;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

static uint32_t rs = 1;
static uint32_t rnd(void)
{
    if (!rs) rs = 1;
    rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5;
    return rs;
}

typedef struct {
    ms_net_client_t c;
    uint8_t  hold[96];
    size_t   holdn;
    ms_net_ent_t last[MS_NET_MAX_ENT];
    uint8_t  n;
    uint32_t applied, stale, crc;
} cli_t;

typedef struct {
    uint32_t states, keys, dropped, reordered, corrupt, keyreqs;
    uint32_t mismatch;
    uint32_t applied[NC];
} soak_t;

/* ms_net_ent_t has a padding byte, so memcmp on it compares memory nobody
 * wrote. Zero it on the way in, and compare FIELD BY FIELD anyway: a comparison
 * that depends on padding is a test that passes or fails with the stack. */
static void mke(ms_net_ent_t *e, int n, int f)
{
    memset(e, 0, sizeof(ms_net_ent_t) * (size_t)n);
    for (int i = 0; i < n; i++) {
        e[i].id = (uint8_t)i;
        e[i].x = (int16_t)(f * 3 + i);
        e[i].y = (int16_t)(-f + i * 7);
        e[i].flags = (uint8_t)(1u | (uint8_t)(i & 2));
        e[i].anim = (uint8_t)((i + f) & 0xFF);
        e[i].hp = (uint8_t)(i + 1);
        e[i].res = 0;
    }
}

static int same_ents(const ms_net_ent_t *a, const ms_net_ent_t *b, int n)
{
    for (int i = 0; i < n; i++)
        if (a[i].id != b[i].id || a[i].x != b[i].x || a[i].y != b[i].y ||
            a[i].flags != b[i].flags || a[i].anim != b[i].anim ||
            a[i].hp != b[i].hp || a[i].res != b[i].res)
            return 0;
    return 1;
}

static void deliver(cli_t *c, const uint8_t *b, size_t n, soak_t *st, int lossy)
{
    if (lossy && rnd() % 24 == 0) { st->dropped++; return; }
    const int rc = ms_net_client_recv(&c->c, b, n, c->last, &c->n);
    if (rc == MS_NET_OK) c->applied++;
    else if (rc == MS_NET_STALE) c->stale++;
    else c->crc++;
}

static void soak(uint32_t seed, int frames, soak_t *st, ms_net_ent_t *fin, int *finn)
{
    rs = seed;
    memset(st, 0, sizeof(*st));
    ms_net_host_t h;
    ms_net_host_init(&h);
    cli_t cl[NC];
    memset(cl, 0, sizeof(cl));
    for (int i = 0; i < NC; i++) ms_net_client_init(&cl[i].c, (uint16_t)(i + 1));

    uint8_t b[320], rep[320];
    size_t rl = 0;
    for (int i = 0; i < NC; i++) {
        const size_t n = ms_net_build_hello(b, sizeof(b), (uint16_t)(i + 1));
        ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl);
        ms_net_client_recv(&cl[i].c, rep, rl, NULL, NULL);
    }

    ms_net_ent_t e[MS_NET_MAX_ENT];
    /* The last state actually SENT, not the last frame simulated: a client can
     * only be as current as the last packet, and comparing against a later
     * frame would call a correct client wrong. */
    ms_net_ent_t lastent[MS_NET_MAX_ENT];
    int lastn = 0;
    for (int f = 0; f < frames; f++) {
        for (int i = 0; i < NC; i++) {
            if (f & 1) continue;
            ms_net_input_t in;
            memset(&in, 0, sizeof(in));
            in.pad = (uint16_t)((i == 0 && (f % 240) < 120) ? PAD_RIGHT : 0);
            const size_t n = ms_net_client_input(&cl[i].c, &in, (uint16_t)f, b, sizeof(b));
            if (!n) continue;
            if (rnd() % 20 == 0) { st->dropped++; continue; }
            if (rnd() % 100 == 0) { b[n - 1] ^= 0x40; st->corrupt++; }
            ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl);
        }

        mke(e, 3, f);
        size_t ol = 0;
        if (ms_net_host_frame(&h, e, 3, b, sizeof(b), &ol)) {
            st->states++;
            if (b[MS_NET_HDR] & MS_NET_STATE_KEY) st->keys++;
            memcpy(lastent, e, sizeof(ms_net_ent_t) * 3);
            lastn = 3;
            for (int i = 0; i < NC; i++) {
                if (cl[i].holdn) {
                    /* newest first, then the held older one: a real reorder */
                    deliver(&cl[i], b, ol, st, 1);
                    deliver(&cl[i], cl[i].hold, cl[i].holdn, st, 1);
                    cl[i].holdn = 0;
                    st->reordered++;
                } else if (rnd() % 16 == 0) {
                    memcpy(cl[i].hold, b, ol);
                    cl[i].holdn = ol;
                } else {
                    deliver(&cl[i], b, ol, st, 1);
                }
            }
        }
        for (int i = 0; i < NC; i++) {
            if (cl[i].c.desynced && cl[i].c.need_key) {
                const size_t n = ms_net_client_keyreq(&cl[i].c, b, sizeof(b));
                if (n) { ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl); st->keyreqs++; }
            }
        }
    }

    /* A clean tail: no loss, and long enough to cover more than one keyframe
     * period (six states = 36 frames), with repairs still flowing - a tail that
     * forgot to forward keyreqs would leave a client desynced and call the
     * netcode wrong for the test's own omission. */
    for (int k = 0; k < 60; k++) {
        mke(e, 3, frames + k);
        size_t ol = 0;
        if (ms_net_host_frame(&h, e, 3, b, sizeof(b), &ol)) {
            st->states++;
            memcpy(lastent, e, sizeof(ms_net_ent_t) * 3);
            lastn = 3;
            for (int i = 0; i < NC; i++) deliver(&cl[i], b, ol, st, 0);
        }
        for (int i = 0; i < NC; i++) {
            if (cl[i].c.desynced && cl[i].c.need_key) {
                const size_t n = ms_net_client_keyreq(&cl[i].c, b, sizeof(b));
                if (n) { ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl); st->keyreqs++; }
            }
        }
    }

    for (int i = 0; i < NC; i++) {
        st->applied[i] = cl[i].applied;
        if (cl[i].n != (uint8_t)lastn ||
            !same_ents(cl[i].last, lastent, lastn) ||
            cl[i].c.desynced)
            st->mismatch++;
    }
    if (fin && finn) {
        memcpy(fin, lastent, sizeof(ms_net_ent_t) * (size_t)lastn);
        *finn = lastn;
    }
}

int main(void)
{
    uint8_t b[320], rep[320];
    size_t rl = 0;

    /* 1. four seats, and a fifth asks are refused */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        int granted = 0;
        for (int i = 0; i < NC; i++) {
            const size_t n = ms_net_build_hello(b, sizeof(b), (uint16_t)i);
            if (ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl) == 1) granted++;
        }
        const size_t n = ms_net_build_hello(b, sizeof(b), 99);
        const int fifth = ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl);
        snprintf(buf, sizeof(buf), "%d granted, fifth -> %d", granted, fifth);
        check("four clients hold four seats and a fifth is refused",
              granted == NC && fifth < 0, buf);
    }

    /* 2. input for a seat nobody holds is refused */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_input_t in; memset(&in, 0, sizeof(in));
        const size_t n = ms_net_build_input(b, sizeof(b), 2, 1, 1, &in);
        const int rc = ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl);
        snprintf(buf, sizeof(buf), "slot 2 unissued -> %d", rc);
        check("a seat must be granted before it can speak", rc == MS_NET_SLOT_UNKNOWN, buf);
    }

    /* 3. a silent seat is freed, and its old address cannot still speak */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        const size_t n = ms_net_build_hello(b, sizeof(b), 1);
        ms_net_host_recv(&h, b, n, rep, sizeof(rep), &rl);
        ms_net_ent_t e[1]; mke(e, 1, 0);
        size_t ol = 0;
        for (int f = 0; f < 20; f++) {
            ms_net_host_frame(&h, e, 1, b, sizeof(b), &ol);
            ms_net_host_expire(&h, 10);
        }
        const int freed = !h.slot[0].connected;
        ms_net_input_t in; memset(&in, 0, sizeof(in));
        const size_t n2 = ms_net_build_input(b, sizeof(b), 0, 40, 40, &in);
        const int late = ms_net_host_recv(&h, b, n2, rep, sizeof(rep), &rl);
        snprintf(buf, sizeof(buf), "freed=%d, late input -> %d", freed, late);
        check("three seconds of silence frees a seat for a rejoin",
              freed && late == MS_NET_SLOT_UNKNOWN, buf);
    }

    /* 4. THE soak: 3600 frames, four clients, loss, dups, reorder, corruption */
    soak_t a;
    ms_net_ent_t fin[MS_NET_MAX_ENT];
    int finn = 0;
    soak(0x1234u, 3600, &a, fin, &finn);
    {
        /* Forced repairs sit ON TOP of the 10 Hz cadence - a keyframe owed by a
         * desynced client is sent immediately, which is the point. So the bound
         * is "at least the scheduled ones, at most them plus every repair". */
        snprintf(buf, sizeof(buf), "%u states, %u keys, %u keyreqs in 3600 frames",
                 a.states, a.keys, a.keyreqs);
        check("state cadence holds, with repairs on top of it",
              a.states >= 600 && a.states <= 605 + (int)a.keyreqs && a.keys >= 100, buf);
    }
    {
        int ok = a.mismatch == 0;
        for (int i = 0; i < NC; i++) if (a.applied[i] < 400) ok = 0;
        snprintf(buf, sizeof(buf), "applied %u %u %u %u, %u mismatched", a.applied[0],
                 a.applied[1], a.applied[2], a.applied[3], a.mismatch);
        check("every seat converges and ends agreeing with the host", ok, buf);
    }
    {
        snprintf(buf, sizeof(buf), "%u corrupt, %u dropped, %u reordered, %u keyreqs",
                 a.corrupt, a.dropped, a.reordered, a.keyreqs);
        check("the link actually was hostile", a.corrupt > 0 && a.dropped > 0 &&
              a.reordered > 0 && a.keyreqs > 0, buf);
    }

    /* 5. the same schedule twice must produce the same bytes */
    {
        soak_t c;
        ms_net_ent_t fin2[MS_NET_MAX_ENT];
        int finn2 = 0;
        soak(0x1234u, 600, &c, fin2, &finn2);
        soak_t d;
        ms_net_ent_t fin3[MS_NET_MAX_ENT];
        int finn3 = 0;
        soak(0x1234u, 600, &d, fin3, &finn3);
        const int same = c.states == d.states && c.keys == d.keys &&
                         c.mismatch == d.mismatch &&
                         memcmp(c.applied, d.applied, sizeof(c.applied)) == 0 &&
                         finn2 == finn3 && same_ents(fin2, fin3, finn2);
        snprintf(buf, sizeof(buf), "%u/%u states, identical bytes=%d", c.states, d.states, same);
        check("the same hostile schedule produces the same result twice", same, buf);
    }

    /* 6. a two-minute soak does not overflow a counter */
    {
        soak_t e;
        ms_net_ent_t f2[MS_NET_MAX_ENT];
        int fn = 0;
        soak(0x99u, 7200, &e, f2, &fn);
        int ok = e.mismatch == 0;
        for (int i = 0; i < NC; i++) if (e.applied[i] < 800) ok = 0;
        snprintf(buf, sizeof(buf), "%u states over 7200 frames, applied %u %u %u %u, %u mismatched",
                 e.states, e.applied[0], e.applied[1], e.applied[2], e.applied[3], e.mismatch);
        check("two minutes of play leaves every seat in agreement",
              ok && e.states >= 1200, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
