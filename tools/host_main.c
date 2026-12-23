/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/host_main.c: `mosaic host`, the Topology A endpoint.
 *
 *   mosaic host game.mcart [--port 7800] [--frames N] [--clients N]
 *                          [--bind A] [--fast] [--quiet]
 *   mosaic host game.mcart --selftest [--frames N] [--clients N]
 *
 * The host loop is deliberately thin: sockets and pacing live here, the frame
 * contract lives in ms_host.c, and the session rules live in ms_net.c. `--selftest`
 * runs the host and N clients in one process over real loopback UDP, which is the
 * only way to know the socket path works before two handhelds exist.
 */
#include "mosaic/ms_host.h"
#include "mosaic/ms_render.h"
#include "net_udp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t g_fb[MS_SCREEN_W * MS_SCREEN_H];
static uint8_t  g_arena[8192];

static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    const long len = ftell(f);
    if (len <= 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *b = (uint8_t *)malloc((size_t)len);
    if (!b) { fclose(f); return NULL; }
    if (fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)len;
    return b;
}

/* Drain every waiting datagram, answer what is owed, then step one frame.
 * Returns 1 when the simulation advanced, 0 when no seat is taken. */
static int pump(ms_host_t *h, ms_udp_t *u, int *spoofed)
{
    uint8_t buf[MS_NET_MAX_PKT + 32], reply[MS_NET_MAX_PKT + 32];
    ms_udp_addr_t from;

    for (;;) {
        const int r = ms_udp_recv(u, buf, sizeof(buf), &from);
        if (r <= 0) break;

        /* Addressing check: an INPUT or KEYREQ must come from the address the
         * slot was granted to. This is the transport doing its one job. */
        if (r >= (int)MS_NET_HDR && (buf[2] == MS_NET_INPUT || buf[2] == MS_NET_KEYREQ)) {
            const int slot = buf[3];
            if (slot >= 0 && slot < MS_NET_MAX_CLIENTS && u->used[slot] &&
                ms_udp_slot_of(u, &from) != slot) {
                if (spoofed) (*spoofed)++;
                continue;
            }
        }

        size_t rlen = 0;
        const int rc = ms_host_packet(h, buf, (size_t)r, reply, sizeof(reply), &rlen);
        if (rc == 1 && rlen) {
            const int slot = reply[3];
            ms_udp_bind_slot(u, slot, &from);      /* a seat is an address here */
            ms_udp_send_slot(u, slot, reply, rlen);
        }
    }
    /* One packet per seat, each carrying only what that seat can see. There is
     * no broadcast path on purpose: a shared packet is a leak by construction. */
    ms_host_view_t views[MS_NET_MAX_CLIENTS];
    int nv = 0;
    const int adv = ms_host_frame(h, views, MS_NET_MAX_CLIENTS, &nv);
    for (int i = 0; i < nv; i++)
        ms_udp_send_slot(u, views[i].slot, views[i].bytes, views[i].len);
    return adv;
}

static void drain_client(ms_udp_t *u, ms_net_client_t *c, ms_net_ent_t *last,
                         uint8_t *lastn, uint32_t *applied, uint32_t *stale, uint32_t *bad)
{
    uint8_t buf[MS_NET_MAX_PKT + 32], kbuf[MS_NET_MAX_PKT];
    for (;;) {
        const int r = ms_udp_recv(u, buf, sizeof(buf), NULL);
        if (r <= 0) break;
        const int rc = ms_net_client_recv(c, buf, (size_t)r, last, lastn);
        if (rc == MS_NET_OK) (*applied)++;
        else if (rc == MS_NET_STALE) {
            (*stale)++;
            if (c->need_key) {
                const size_t n = ms_net_client_keyreq(c, kbuf, sizeof(kbuf));
                if (n) ms_udp_send(u, kbuf, n);
            }
        } else (*bad)++;
    }
}

/* Field by field, because ms_net_ent_t has a padding byte and memcmp on it
 * compares memory nobody wrote. */
static int ents_equal(const ms_net_ent_t *a, const ms_net_ent_t *b, int n)
{
    for (int i = 0; i < n; i++)
        if (a[i].id != b[i].id || a[i].x != b[i].x || a[i].y != b[i].y ||
            a[i].flags != b[i].flags || a[i].anim != b[i].anim ||
            a[i].hp != b[i].hp || a[i].res != b[i].res) return 0;
    return 1;
}

static int selftest(ms_host_t *h, int frames, int ncli, int quiet)
{
    if (ncli < 1 || ncli > MS_NET_MAX_CLIENTS) {
        fprintf(stderr, "host: --selftest needs 1..%d clients\n", MS_NET_MAX_CLIENTS);
        return 2;
    }
    ms_udp_t hs;
    if (ms_udp_open(&hs, "127.0.0.1", 0) != 0) { fprintf(stderr, "host: cannot bind loopback\n"); return 2; }

    ms_udp_t cs[MS_NET_MAX_CLIENTS];
    ms_net_client_t cl[MS_NET_MAX_CLIENTS];
    ms_net_ent_t last[MS_NET_MAX_CLIENTS][MS_NET_MAX_ENT];
    uint8_t lastn[MS_NET_MAX_CLIENTS];
    uint32_t applied[MS_NET_MAX_CLIENTS], stale[MS_NET_MAX_CLIENTS], bad[MS_NET_MAX_CLIENTS];
    memset(last, 0, sizeof(last)); memset(lastn, 0, sizeof(lastn));
    memset(applied, 0, sizeof(applied)); memset(stale, 0, sizeof(stale));
    memset(bad, 0, sizeof(bad));

    for (int i = 0; i < ncli; i++) {
        if (ms_udp_open(&cs[i], "127.0.0.1", 0) != 0 ||
            ms_udp_connect(&cs[i], "127.0.0.1", hs.port) != 0) {
            fprintf(stderr, "host: cannot open client socket %d\n", i);
            return 2;
        }
        ms_net_client_init(&cl[i], (uint16_t)(i + 1));
    }

    uint8_t b[MS_NET_MAX_PKT + 32];
    int spoofed = 0, joined = 0;

    for (int spin = 0; spin < 600 && joined < ncli; spin++) {
        for (int i = 0; i < ncli; i++) {
            if (cl[i].joined) continue;
            const size_t n = ms_net_build_hello(b, sizeof(b), (uint16_t)(i + 1));
            if (n) ms_udp_send(&cs[i], b, n);
        }
        pump(h, &hs, &spoofed);
        for (int i = 0; i < ncli; i++)
            if (!cl[i].joined) drain_client(&cs[i], &cl[i], last[i], &lastn[i],
                                            &applied[i], &stale[i], &bad[i]);
        joined = 0;
        for (int i = 0; i < ncli; i++) if (cl[i].joined) joined++;
        ms_udp_sleep_us(1000);
    }
    if (joined < ncli) {
        fprintf(stderr, "host: selftest joined %d of %d clients\n", joined, ncli);
        return 3;
    }

    ms_net_ent_t start[MS_NET_MAX_ENT];
    const int sn0 = ms_host_snapshot(h, start, (int)MS_NET_MAX_ENT);

    for (int f = 0; f < frames; f++) {
        for (int i = 0; i < ncli; i++) {
            if (f & 1) continue;                  /* input at 30 Hz */
            ms_net_input_t in;
            memset(&in, 0, sizeof(in));
            /* Seat 0 walks right for the first half, so the test can prove the
             * client's word reached the simulation and came back in state. */
            if (i == 0 && f < frames / 2) in.pad = (uint16_t)MS_BTN_RIGHT;
            const size_t n = ms_net_client_input(&cl[i], &in, (uint16_t)f, b, sizeof(b));
            if (n) ms_udp_send(&cs[i], b, n);
        }
        pump(h, &hs, &spoofed);
        for (int i = 0; i < ncli; i++)
            drain_client(&cs[i], &cl[i], last[i], &lastn[i],
                         &applied[i], &stale[i], &bad[i]);
    }

    /* Let the tail arrive: the last state may still be in flight. */
    for (int spin = 0; spin < 500; spin++) {
        pump(h, &hs, &spoofed);
        int done = 1;
        for (int i = 0; i < ncli; i++) {
            drain_client(&cs[i], &cl[i], last[i], &lastn[i],
                         &applied[i], &stale[i], &bad[i]);
            if (cl[i].seq_in != (uint16_t)(h->net.out_seq - 1) || cl[i].desynced) done = 0;
        }
        if (done) break;
        ms_udp_sleep_us(1000);
    }

    ms_net_ent_t snap[MS_NET_MAX_ENT];
    const int sn = ms_host_snapshot(h, snap, (int)MS_NET_MAX_ENT);
    int ok = sn > 0;

    if (!quiet) printf("\n  seat  slot  applied  stale  bad  final      match\n");
    for (int i = 0; i < ncli; i++) {
        /* The last packet a client applied must be the last packet the host
         * filtered for it. Comparing against the live simulation instead would
         * compare two different frames, which is a flaky test dressed as a
         * strict one. */
        int same = lastn[i] > 0 && lastn[i] == h->last_count[i] &&
                   ents_equal(last[i], h->last_sent[i], (int)lastn[i]);
        if (!same || cl[i].desynced) ok = 0;
        if (!quiet)
            printf("  %4d  %4u  %7u  %5u  %3u  x=%-4d y=%-4d  %s\n",
                   i, (unsigned)cl[i].slot, applied[i], stale[i], bad[i],
                   lastn[i] ? last[i][0].x : 0, lastn[i] ? last[i][0].y : 0,
                   same ? "exact" : "DIFFERS");
    }

    if (sn > 0 && sn0 > 0 && snap[0].x <= start[0].x) {
        fprintf(stderr, "  input did not reach the sim: x %d -> %d\n", start[0].x, snap[0].x);
        ok = 0;
    }
    if (!quiet)
        printf("\n  host: %u frames, %u states, %d seats, %d spoofed, %u hidden, player x %d -> %d\n"
               "  %s\n", (unsigned)h->frame, (unsigned)h->states_sent, joined, spoofed,
               (unsigned)h->hidden,
               sn0 > 0 ? start[0].x : 0, sn > 0 ? snap[0].x : 0,
               ok ? "selftest passed" : "SELFTEST FAILED");
    for (int i = 0; i < ncli; i++) ms_udp_close(&cs[i]);
    ms_udp_close(&hs);
    return ok ? 0 : 4;
}

int mosaic_host_main(int argc, char **argv)
{
    const char *cart_path = NULL, *bind_addr = "0.0.0.0";
    int port = 7800, frames = 0, wait_clients = 0, selftest_flag = 0, fast = 0, quiet = 0;

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--clients") && i + 1 < argc) wait_clients = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bind") && i + 1 < argc) bind_addr = argv[++i];
        else if (!strcmp(argv[i], "--selftest")) selftest_flag = 1;
        else if (!strcmp(argv[i], "--fast")) fast = 1;
        else if (!strcmp(argv[i], "--quiet")) quiet = 1;
        else if (argv[i][0] != '-') cart_path = argv[i];
    }
    if (!cart_path) { fprintf(stderr, "host: no cart\n"); return 2; }
    if (frames < 0) { fprintf(stderr, "host: bad --frames\n"); return 2; }

    size_t clen = 0;
    uint8_t *cbytes = slurp(cart_path, &clen);
    if (!cbytes) { fprintf(stderr, "host: cannot read %s\n", cart_path); return 2; }

    ms_host_t h;
    const int rc = ms_host_open(&h, cbytes, clen, g_fb, g_arena, sizeof(g_arena));
    if (rc != 0) {
        fprintf(stderr, "host: cart refused (%s)\n", ms_cart_err_str(rc));
        free(cbytes);
        return 3;
    }

    if (selftest_flag) {
        const int r = selftest(&h, frames > 0 ? frames : 600,
                               wait_clients > 0 ? wait_clients : 4, quiet);
        ms_host_close(&h);
        free(cbytes);
        return r;
    }

    ms_udp_t udp;
    if (ms_udp_open(&udp, bind_addr, port) != 0) {
        fprintf(stderr, "host: cannot bind udp/%s:%d\n", bind_addr, port);
        ms_host_close(&h); free(cbytes);
        return 3;
    }
    if (!quiet) {
        printf("mosaic host: %s on udp/%s:%u%s\n", h.game.man.title[0] ? h.game.man.title : cart_path,
               bind_addr, (unsigned)udp.port,
               wait_clients ? " (waiting for players)" : "");
        fflush(stdout);
    }

    uint64_t next = ms_udp_now_us();
    long stepped = 0;
    int spoofed = 0;
    while (frames == 0 || stepped < frames) {
        if (wait_clients && ms_host_clients(&h) < wait_clients) {
            pump(&h, &udp, &spoofed);
            ms_udp_sleep_us(2000);
            continue;
        }
        const int adv = pump(&h, &udp, &spoofed);
        if (!adv) { ms_udp_sleep_us(2000); continue; }
        stepped++;
        if (!fast) {
            next += 16667u;
            const uint64_t now = ms_udp_now_us();
            if (next > now) ms_udp_sleep_us(next - now);
            else next = now;
        }
    }

    if (!quiet)
        printf("mosaic host: stopped after %ld frames, %u states, %d rejected, %d spoofed\n",
               stepped, (unsigned)h.states_sent, (int)h.net.rejected, spoofed);
    ms_udp_close(&udp);
    ms_host_close(&h);
    free(cbytes);
    return 0;
}
