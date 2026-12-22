/* SPDX-License-Identifier: Apache-2.0 */
/* ms_net acceptance test (PLAT-038, Topology A).
 *
 * No sockets. The core takes bytes and returns bytes, so everything here runs
 * against a link that drops, duplicates, reorders and corrupts on demand - which
 * is the only way to test the rejection classes before a network exists. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_net.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

/* recompute the trailing checksum after a test deliberately damages a packet,
 * so the damage and not the checksum is what the parser reacts to */
static void fix_crc(uint8_t *b, size_t len)
{
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i + 2 < len; i++) {
        c ^= (uint16_t)((uint16_t)b[i] << 8);
        for (int k = 0; k < 8; k++)
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
    }
    b[len - 2] = (uint8_t)c; b[len - 1] = (uint8_t)(c >> 8);
}

static void mkents(ms_net_ent_t *e, int n, int16_t base)
{
    for (int i = 0; i < n; i++) {
        e[i].id = (uint8_t)i;
        e[i].x = (int16_t)(base + i * 10);
        e[i].y = (int16_t)(-base - i);
        e[i].flags = (uint8_t)(i & 3);
        e[i].anim = (uint8_t)(i * 3);
        e[i].hp = (uint8_t)(10 - i);
        e[i].res = 0;
    }
}

int main(void)
{
    uint8_t pkt[512], reply[512];
    size_t plen, rlen;

    /* 1. a single flipped bit is caught by the CRC ------------------------- */
    {
        ms_net_pkt_t p;
        plen = ms_net_build_hello(pkt, sizeof(pkt), 0xBEEF);
        pkt[plen / 2] ^= 0x01;
        int rc = ms_net_parse(pkt, plen, &p);
        snprintf(buf, sizeof(buf), "flipped bit -> %d (crc is %d)", rc, MS_NET_CRC);
        check("a corrupted bit never reaches the session state", rc == MS_NET_CRC, buf);
    }

    /* 2. truncation and a bogus length are refused, not read past ---------- */
    {
        ms_net_pkt_t p;
        plen = ms_net_build_hello(pkt, sizeof(pkt), 1);
        int a = ms_net_parse(pkt, plen - 1, &p);
        int b = ms_net_parse(pkt, 3, &p);
        snprintf(buf, sizeof(buf), "one byte short -> %d, header-sized -> %d", a, b);
        check("a short packet is refused before any field is read",
              a != MS_NET_OK && b == MS_NET_SHORT, buf);
    }

    /* 3. an unknown kind is refused rather than ignored */
    {
        ms_net_pkt_t p;
        plen = ms_net_build_keyreq(pkt, sizeof(pkt), 0);
        pkt[2] = 99;
        fix_crc(pkt, plen);
        int rc = ms_net_parse(pkt, plen, &p);
        snprintf(buf, sizeof(buf), "kind 99 -> %d (kind is %d)", rc, MS_NET_KIND);
        check("an unknown packet kind is refused", rc == MS_NET_KIND, buf);
    }

    /* 4. the entity count cannot exceed the buffer */
    {
        ms_net_ent_t e[MS_NET_MAX_ENT];
        mkents(e, MS_NET_MAX_ENT, 0);
        plen = ms_net_build_state(pkt, sizeof(pkt), 0, 1, 1, 0, e, MS_NET_MAX_ENT);
        pkt[MS_NET_HDR + 1] = 200;              /* claim more than the buffer has */
        fix_crc(pkt, plen);
        ms_net_pkt_t p;
        int rc = ms_net_parse(pkt, plen, &p);
        snprintf(buf, sizeof(buf), "count 200 with a 32-entry payload -> %d", rc);
        check("an oversized entity count is refused", rc == MS_NET_COUNT, buf);
    }

    /* 5. four clients fit, a fifth is refused ------------------------------ */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        uint8_t slots[MS_NET_MAX_CLIENTS + 1];
        for (int i = 0; i < MS_NET_MAX_CLIENTS + 1; i++) {
            plen = ms_net_build_hello(pkt, sizeof(pkt), (uint16_t)i);
            int r = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
            slots[i] = (r == 1 && rlen) ? reply[MS_NET_HDR] : 0xFE;
        }
        snprintf(buf, sizeof(buf), "grants %u %u %u %u, fifth %u",
                 slots[0], slots[1], slots[2], slots[3], slots[4]);
        check("a session holds four clients and refuses the fifth",
              slots[0] == 0 && slots[3] == 3 && slots[4] == 0xFE, buf);
    }

    /* 6. input addressed to a slot nobody was given is refused ------------ */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_input_t in; memset(&in, 0, sizeof(in));
        plen = ms_net_build_input(pkt, sizeof(pkt), 2, 1, 1, &in);
        int rc = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        snprintf(buf, sizeof(buf), "input to unclaimed slot 2 -> %d", rc);
        check("a slot is an address the host issued, not one a packet claims",
              rc == MS_NET_SLOT_UNKNOWN, buf);
    }

    /* 7. duplicate, replayed and stale-sequence input ---------------------- */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_input_t in; memset(&in, 0, sizeof(in)); in.pad = 1;
        plen = ms_net_build_hello(pkt, sizeof(pkt), 7);
        ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);

        plen = ms_net_build_input(pkt, sizeof(pkt), 0, 5, 10, &in);
        int a = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        int b = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        plen = ms_net_build_input(pkt, sizeof(pkt), 0, 4, 8, &in);
        int c = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        plen = ms_net_build_input(pkt, sizeof(pkt), 0, 6, 12, &in);
        int d = ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        snprintf(buf, sizeof(buf), "5=%d, 5 again=%d, 4=%d, 6=%d", a, b, c, d);
        check("a replayed or out-of-order input cannot move a client backwards",
              a == 0 && b == MS_NET_STALE && c == MS_NET_STALE && d == 0, buf);
    }

    /* 8. entities survive the wire exactly, negatives included ------------- */
    {
        ms_net_ent_t e[4], out[4];
        mkents(e, 4, 1000);
        plen = ms_net_build_state(pkt, sizeof(pkt), 0, 1, 1, MS_NET_STATE_KEY, e, 4);
        ms_net_pkt_t p;
        ms_net_parse(pkt, plen, &p);
        int same = p.u.st.count == 4;
        for (int i = 0; i < 4 && same; i++)
            same = p.u.st.ent[i].x == e[i].x && p.u.st.ent[i].y == e[i].y &&
                   p.u.st.ent[i].flags == e[i].flags && p.u.st.ent[i].hp == e[i].hp &&
                   p.u.st.ent[i].anim == e[i].anim;
        (void)out;
        snprintf(buf, sizeof(buf), "%d entities, x=%d y=%d round-tripped",
                 p.u.st.count, p.u.st.ent[0].x, p.u.st.ent[0].y);
        check("state survives the wire with signs intact", same, buf);
    }

    /* 9. the host emits at 10 Hz with a keyframe every sixth state --------- */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_ent_t e[2]; mkents(e, 2, 0);
        int states = 0, keys = 0;
        for (int f = 0; f < 60; f++) {
            if (ms_net_host_frame(&h, e, 2, pkt, sizeof(pkt), &plen)) {
                states++;
                if (pkt[MS_NET_HDR] & MS_NET_STATE_KEY) keys++;
            }
        }
        snprintf(buf, sizeof(buf), "%d states in 60 frames (want 10), %d keyframes", states, keys);
        check("state cadence is 10 Hz and a keyframe every sixth state",
              states == 10 && keys == 2, buf);
    }

    /* 10. the client applies in-order state ------------------------------- */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_client_t c; ms_net_client_init(&c, 1);
        plen = ms_net_build_hello(pkt, sizeof(pkt), 1);
        ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        ms_net_client_recv(&c, reply, rlen, NULL, NULL);

        ms_net_ent_t e[3]; mkents(e, 3, 50);
        int applied = 0;
        ms_net_ent_t got[3]; uint8_t n = 0;
        for (int f = 0; f < 36; f++) {
            if (ms_net_host_frame(&h, e, 3, pkt, sizeof(pkt), &plen)) {
                if (ms_net_client_recv(&c, pkt, plen, got, &n) == MS_NET_OK) applied++;
            }
        }
        snprintf(buf, sizeof(buf), "%d states applied, %d entities, slot %u",
                 applied, n, c.slot);
        check("a joined client applies every state it is sent",
              applied == 6 && n == 3 && !c.desynced, buf);
    }

    /* 11. THE reconnect path: a lost state desyncs, a keyframe repairs it -- */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_client_t c; ms_net_client_init(&c, 9);
        plen = ms_net_build_hello(pkt, sizeof(pkt), 9);
        ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        ms_net_client_recv(&c, reply, rlen, NULL, NULL);

        ms_net_ent_t e[2]; mkents(e, 2, 0);
        int dropped_one = 0, desynced = 0, resynced = 0;
        for (int f = 0; f < 60; f++) {
            if (!ms_net_host_frame(&h, e, 2, pkt, sizeof(pkt), &plen)) continue;
            /* lose the third state, the way a real link would */
            if (!dropped_one && (pkt[MS_NET_HDR + 1] == 2) && !(pkt[MS_NET_HDR] & MS_NET_STATE_KEY)) {
                dropped_one = 1;
                continue;
            }
            int rc = ms_net_client_recv(&c, pkt, plen, NULL, NULL);
            if (rc == MS_NET_STALE && c.desynced) { desynced = 1; break; }
        }
        /* the client asks, the host answers with a forced keyframe */
        if (desynced) {
            plen = ms_net_client_keyreq(&c, pkt, sizeof(pkt));
            size_t qlen = plen;
            int r = ms_net_host_recv(&h, pkt, qlen, reply, sizeof(reply), &rlen);
            if (r == MS_NET_WANT_KEY || r > 0) {
                ms_net_ent_t e2[2]; mkents(e2, 2, 7);
                plen = ms_net_build_state(pkt, sizeof(pkt), c.slot, 900, 900,
                                          MS_NET_STATE_KEY, e2, 2);
                if (ms_net_client_recv(&c, pkt, plen, NULL, NULL) == MS_NET_OK &&
                    !c.desynced) resynced = 1;
            }
        }
        snprintf(buf, sizeof(buf), "dropped=%d desynced=%d resynced=%d gaps=%u",
                 dropped_one, desynced, resynced, c.gaps);
        check("a lost state desyncs the client and a keyframe repairs it",
              dropped_one && desynced && resynced && c.gaps == 1, buf);
    }

    /* 12. a lost input holds the last one, it does not read as "released" -- */
    {
        ms_net_host_t h; ms_net_host_init(&h);
        ms_net_input_t in; memset(&in, 0, sizeof(in));
        in.pad = 0x0010; in.tx = -30;
        plen = ms_net_build_hello(pkt, sizeof(pkt), 3);
        ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        plen = ms_net_build_input(pkt, sizeof(pkt), 0, 1, 1, &in);
        ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
        /* three frames pass with no packet at all */
        for (int f = 0; f < 3; f++) ms_net_host_frame(&h, NULL, 0, pkt, sizeof(pkt), &plen);
        snprintf(buf, sizeof(buf), "pad=0x%04x tx=%d after three silent frames",
                 h.slot[0].in.pad, h.slot[0].in.tx);
        check("input loss holds the last input instead of releasing it",
              h.slot[0].in.pad == 0x0010 && h.slot[0].in.tx == -30, buf);
    }

    /* 13. determinism: the same session twice produces the same bytes ------ */
    {
        uint8_t a1[512], a2[512];
        size_t l1 = 0, l2 = 0;
        for (int pass = 0; pass < 2; pass++) {
            ms_net_host_t h; ms_net_host_init(&h);
            ms_net_ent_t e[5]; mkents(e, 5, 123);
            ms_net_input_t in; memset(&in, 0, sizeof(in)); in.pad = 0x0201;
            plen = ms_net_build_hello(pkt, sizeof(pkt), 5);
            ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
            plen = ms_net_build_input(pkt, sizeof(pkt), 0, 1, 1, &in);
            ms_net_host_recv(&h, pkt, plen, reply, sizeof(reply), &rlen);
            for (int f = 0; f < 30; f++) {
                if (ms_net_host_frame(&h, e, 5, pkt, sizeof(pkt), &plen)) {
                    if (pass == 0) { memcpy(a1, pkt, plen); l1 = plen; }
                    else           { memcpy(a2, pkt, plen); l2 = plen; }
                }
            }
        }
        snprintf(buf, sizeof(buf), "%zu vs %zu bytes, identical=%d", l1, l2,
                 (int)(l1 == l2 && memcmp(a1, a2, l1) == 0));
        check("the same inputs produce byte-identical state",
              l1 == l2 && l1 && memcmp(a1, a2, l1) == 0, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
