/* SPDX-License-Identifier: Apache-2.0 — MVID codec + cart tests. */
#include "mvid.h"
#include "mosaic/ms_cart.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s (line %d)\n", msg, __LINE__); fails++; } } while (0)

static void render(mvid_t *v, uint16_t *fb, int w, int h)
{
    const unsigned lw = v->info.map_w, lh = v->info.map_h;
    const unsigned tb = v->info.bpp == 8 ? 64u : 32u;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int sx = x + v->scroll_x, sy = y + v->scroll_y;
            int tx = (sx >> 3) % (int)lw; if (tx < 0) tx += (int)lw;
            int ty = (sy >> 3) % (int)lh; if (ty < 0) ty += (int)lh;
            const uint16_t e = v->map[ty * v->mw + tx];
            unsigned px = (unsigned)(sx & 7), py = (unsigned)(sy & 7);
            if (e & 0x4000) px = 7 - px;
            if (e & 0x8000) py = 7 - py;
            const uint8_t *t = v->sheet + (size_t)(e & 0x3FF) * tb;
            unsigned idx;
            if (v->info.bpp == 8) idx = t[py * 8 + px];
            else { uint8_t b = t[py * 4 + (px >> 1)]; idx = (px & 1) ? (b >> 4) : (b & 15); }
            uint16_t c = 0;
            if (idx) {
                const unsigned slot = (e >> 10) & 7;
                c = v->info.bpp == 8 ? v->pal[idx & 0xFF]
                                     : v->pal[(slot * 16 + idx) & 0xFF];
            }
            fb[(size_t)y * w + x] = mvid_scale565(c, v->brightness);
        }
    }
}

int main(void)
{
    enum { W = 320, H = 240, N = 24 };
    const uint16_t pal[16] = { 0x0000, 0xF800, 0x07E0, 0x001F,
                               0xFFFF, 0xFFE0, 0x07FF, 0xF81F };
    uint16_t *frames = (uint16_t *)calloc((size_t)W * H * N, 2);
    if (!frames) return 1;
    for (int f = 0; f < N; f++) {
        uint16_t *img = frames + (size_t)f * W * H;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint16_t c = 0x0000;
                if (y < 8) c = pal[3];                      /* sky band */
                if (y > 180) c = pal[2];                    /* ground    */
                if (x > 20 && x < 60 && y > 40 && y < 80) c = pal[6];
                const int bx = 32 + f * 4, by = 120;
                if (x >= bx && x < bx + 16 && y >= by && y < by + 16) c = pal[1];
                img[(size_t)y * W + x] = c;
            }
    }
    mvid_enc_opts_t o;
    memset(&o, 0, sizeof(o));
    o.width = W; o.height = H; o.fps = 12; o.bpp = 4; o.loop = 0;
    o.pal = pal; o.pal_count = 8;
    mvid_enc_t *e = mvid_enc_new(&o);
    CHECK(e != NULL, "enc_new");
    if (!e) return 1;
    for (int f = 0; f < N; f++)
        CHECK(mvid_enc_frame(e, frames + (size_t)f * W * H, 0, 0, 16) == 0, "enc_frame");
    const int bytes = (int)mvid_enc_frames(e);
    CHECK(bytes == N, "frame count");
    CHECK(mvid_enc_write(e, "mvid_test.mvid") == 0, "write");
    mvid_enc_free(e);

    size_t sz = 0;
    uint8_t *blob = mvid_read_file("mvid_test.mvid", &sz);
    CHECK(blob != NULL, "read");
    CHECK(blob && sz < (size_t)W * H * 2 * N / 4, "compressed to a quarter of raw");
    CHECK(mvid_check(blob, sz) == 0, "check");

    static uint8_t sheet[MVID_MAX_TILES * 64];
    static uint16_t map[64 * 64];
    mvid_t v;
    CHECK(mvid_open(&v, blob, sz, sheet, map) == 0, "open");
    CHECK(v.info.frames == N, "frame count in header");
    static uint16_t fb[W * H];
    int exact = 1;
    for (int f = 0; f < N; f++) {
        if (f) CHECK(mvid_next(&v) == 1, "next");
        render(&v, fb, W, H);
        const uint16_t *src = frames + (size_t)f * W * H;
        for (int i = 0; i < W * H; i++) if (fb[i] != src[i]) { exact = 0; break; }
    }
    CHECK(exact, "lossless: every decoded frame equals the source");
    CHECK(mvid_next(&v) == 0, "next returns 0 at the end");
    CHECK(mvid_seek(&v, 17) == 0 && v.cur == 17, "seek to a PATCH frame");
    mvid_close(&v);

    /* ---- pan mode: one map, scroll only ---- */
    static uint8_t ptiles[MVID_MAX_TILES * 32];
    static uint16_t pmap[64 * 32];
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 32; k++) ptiles[i * 32 + k] = (uint8_t)((i + k) & 3);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 48; x++) pmap[y * 48 + x] = (uint16_t)((x + y) & 15);
    mvid_enc_opts_t po = o;
    po.map_w = 48; po.map_h = 30;
    mvid_enc_t *pe = mvid_enc_new(&po);
    CHECK(pe != NULL, "pan enc_new");
    if (pe) {
        CHECK(mvid_enc_source_map(pe, ptiles, 16, pmap, 48, 30, 4) == 0, "source_map");
        for (int f = 0; f < 12; f++)
            CHECK(mvid_enc_pan(pe, (int16_t)(f * 8), 0, 16) == 0, "pan frame");
        CHECK(mvid_enc_write(pe, "mvid_pan.mvid") == 0, "pan write");
        mvid_enc_free(pe);
        size_t psz = 0;
        uint8_t *pb = mvid_read_file("mvid_pan.mvid", &psz);
        CHECK(pb && psz < 40000, "pan clip is small");
        mvid_t pv;
        CHECK(mvid_open(&pv, pb, psz, sheet, map) == 0, "pan open");
        CHECK(mvid_seek(&pv, 11) == 0, "pan seek");
        CHECK(pv.scroll_x == 88 && pv.scroll_y == 0, "pan scroll applied");
        CHECK(pv.map[0] == 0 && pv.map[1] == 1, "pan map intact");
        mvid_close(&pv);
        free(pb);
    }

    /* ---- pan on a NON-pow2 logical width (regression: stride mismatch) ----
     * A 40-wide logical map (320 px image) once got scrambled because the
     * repack read a padded map with the logical stride. The map must decode
     * so that a red cell lands where it was authored. */
    {
        static uint16_t nmap[64 * 32];
        static uint8_t ntiles2[3 * 32];
        /* three tiles: 0 = all black, 1 = all green, 2 = all red (4bpp) */
        for (int t = 0; t < 3; t++)
            for (int k = 0; k < 32; k++)
                ntiles2[t * 32 + k] = (uint8_t)((t == 2) ? 0x22 : (t == 1) ? 0x11 : 0x00);
        const uint16_t pal3[16] = { 0x0000, 0x07E0, 0xF800 };
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
                nmap[y * 40 + x] = (uint16_t)((y >= 10 && y < 20 && x >= 12 && x < 28) ? 2 : 1);
        mvid_enc_opts_t no2 = o;
        no2.map_w = 40; no2.map_h = 30;
        no2.pal = pal3; no2.pal_count = 3;
        mvid_enc_t *ne = mvid_enc_new(&no2);
        CHECK(ne != NULL, "nonpow2 enc_new");
        if (ne) {
            CHECK(mvid_enc_source_map(ne, ntiles2, 3, nmap, 40, 30, 4) == 0, "nonpow2 source_map");
            for (int f = 0; f < 6; f++)
                CHECK(mvid_enc_pan(ne, 0, 0, 16) == 0, "nonpow2 pan frame");
            CHECK(mvid_enc_write(ne, "mvid_np.mvid") == 0, "nonpow2 write");
            mvid_enc_free(ne);
            size_t nsz = 0;
            uint8_t *nb = mvid_read_file("mvid_np.mvid", &nsz);
            CHECK(nb != NULL, "nonpow2 read");
            if (nb) {
                mvid_t nv;
                CHECK(mvid_open(&nv, nb, nsz, sheet, map) == 0, "nonpow2 open");
                render(&nv, fb, W, H);
                /* red rect: x 96..224, y 80..160 — probe inside and outside */
                CHECK(fb[120 * 320 + 160] == 0xF800, "nonpow2: red inside the rect");
                CHECK(fb[40 * 320 + 160] == 0x07E0, "nonpow2: green above the rect");
                CHECK(fb[220 * 320 + 20] == 0x07E0, "nonpow2: green below-left");
                mvid_close(&nv);
                free(nb);
            }
        }
    }

    /* ---- palette across shots: frame 0 must not inherit the last palette --
     * A compose clips every shot into ONE container, and the container has one
     * palette block written from the palette in force at write time - the last
     * shot's. If frame 0 leans on that header instead of shipping its own
     * palette, shot 0 decodes in shot 1's colours. (BUG-compose-pan.md) */
    {
        static uint16_t qmap[64 * 32];
        static uint8_t qt[3 * 32];
        for (int t = 0; t < 3; t++)
            for (int k = 0; k < 32; k++)
                qt[t * 32 + k] = (uint8_t)((t == 2) ? 0x22 : (t == 1) ? 0x11 : 0x00);
        const uint16_t palR[16] = { 0x0000, 0x07E0, 0xF800 };
        const uint16_t palB[16] = { 0x0000, 0x07E0, 0x001F };
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
                qmap[y * 40 + x] = (uint16_t)((y >= 10 && y < 20 && x >= 12 && x < 28) ? 2 : 1);
        mvid_enc_opts_t qo = o;
        qo.map_w = 40; qo.map_h = 30; qo.pal = palR; qo.pal_count = 3;
        mvid_enc_t *qe = mvid_enc_new(&qo);
        CHECK(qe != NULL, "twopal enc_new");
        if (qe) {
            CHECK(mvid_enc_source_map(qe, qt, 3, qmap, 40, 30, 4) == 0, "twopal source_map");
            for (int f = 0; f < 5; f++) CHECK(mvid_enc_pan(qe, 0, 0, 16) == 0, "twopal pan A");
            CHECK(mvid_enc_palette(qe, palB, 3) == 0, "twopal palette swap");
            for (int f = 0; f < 5; f++) CHECK(mvid_enc_pan(qe, 0, 0, 16) == 0, "twopal pan B");
            CHECK(mvid_enc_write(qe, "mvid_twopal.mvid") == 0, "twopal write");
            mvid_enc_free(qe);
            size_t qsz = 0;
            uint8_t *qb = mvid_read_file("mvid_twopal.mvid", &qsz);
            CHECK(qb != NULL, "twopal read");
            if (qb) {
                mvid_t qv;
                CHECK(mvid_open(&qv, qb, qsz, sheet, map) == 0, "twopal open");
                render(&qv, fb, W, H);
                CHECK(fb[120 * 320 + 160] == 0xF800, "twopal: shot 0 keeps its own palette");
                mvid_close(&qv);
                CHECK(mvid_open(&qv, qb, qsz, sheet, map) == 0, "twopal reopen");
                CHECK(mvid_seek(&qv, 9) == 0, "twopal seek last");
                render(&qv, fb, W, H);
                CHECK(fb[120 * 320 + 160] == 0x001F, "twopal: shot 1 uses the new palette");
                mvid_close(&qv);
                free(qb);
            }
        }
    }

    /* ---- compose chain: a pow2-padded map repacked to a logical stride ----
     * ms_convert_level hands back a 320x240 image as a 40x30 logical map padded
     * to 64x32; the composer repacks it into the clip's own stride. This is the
     * chain the pan bug was blamed on, and the case the 48-wide test could not
     * see because 48 is already a power of two. Colours, not map identity. */
    {
        static uint16_t pad[64 * 32], cmap[40 * 30];
        static uint8_t ct[3 * 32];
        for (int t = 0; t < 3; t++)
            for (int k = 0; k < 32; k++)
                ct[t * 32 + k] = (uint8_t)((t == 2) ? 0x22 : (t == 1) ? 0x11 : 0x00);
        const uint16_t pal3[16] = { 0x0000, 0x07E0, 0xF800 };
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 64; x++) {
                int in = (x < 40 && y < 30);
                pad[y * 64 + x] = (uint16_t)(in && y >= 10 && y < 20 && x >= 12 && x < 28 ? 2
                                             : in ? 1 : 0);
            }
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
                cmap[y * 40 + x] = pad[y * 64 + x];
        mvid_enc_opts_t co = o;
        co.map_w = 40; co.map_h = 30; co.pal = pal3; co.pal_count = 3;
        mvid_enc_t *ce = mvid_enc_new(&co);
        CHECK(ce != NULL, "repack enc_new");
        if (ce) {
            CHECK(mvid_enc_source_map(ce, ct, 3, cmap, 40, 30, 4) == 0, "repack source_map");
            for (int f = 0; f < 3; f++) CHECK(mvid_enc_pan(ce, 0, 0, 16) == 0, "repack pan");
            CHECK(mvid_enc_write(ce, "mvid_repack.mvid") == 0, "repack write");
            mvid_enc_free(ce);
            size_t rsz = 0;
            uint8_t *rb = mvid_read_file("mvid_repack.mvid", &rsz);
            CHECK(rb != NULL, "repack read");
            if (rb) {
                mvid_t rv;
                CHECK(mvid_open(&rv, rb, rsz, sheet, map) == 0, "repack open");
                render(&rv, fb, W, H);
                CHECK(fb[120 * 320 + 160] == 0xF800, "repack: red inside the rect");
                CHECK(fb[40 * 320 + 160] == 0x07E0, "repack: green above the rect");
                CHECK(fb[120 * 320 + 20] == 0x07E0, "repack: green left of the rect");
                mvid_close(&rv);
                free(rb);
            }
        }
    }

    /* ---- atlas saturation: silent tile-0 fallback must never corrupt ----
     * 40 frames of static background plus a 64-cell block whose content is
     * unique noise every frame: ~2560 new tiles over the run, far past the
     * 1024 atlas, while changed cells stay under the 60% INTRA threshold.
     * The encoder must recover (forced INTRA); every decoded frame must
     * still equal its source byte for byte. */
    enum { N2 = 40 };
    uint16_t *frames2 = (uint16_t *)calloc((size_t)W * H * N2, 2);
    CHECK(frames2 != NULL, "sat alloc");
    if (frames2) {
        uint32_t seed = 0x12345678;
        for (int f = 0; f < N2; f++) {
            uint16_t *img = frames2 + (size_t)f * W * H;
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) img[(size_t)y * W + x] = pal[(x + y) & 1];
            /* 64-cell block of per-frame unique 2-colour noise tiles */
            for (int cy = 0; cy < 8; cy++)
                for (int cx = 0; cx < 8; cx++) {
                    uint8_t t[64];
                    for (int p = 0; p < 64; p++) {
                        seed = seed * 1664525u + 1013904223u;
                        t[p] = (uint8_t)(seed >> 24) & 1;
                    }
                    for (int yy = 0; yy < 8; yy++)
                        for (int xx = 0; xx < 8; xx++)
                            img[(size_t)(cy * 8 + yy) * W + cx * 8 + xx] =
                                pal[t[yy * 8 + xx] ? 1 : 2];
                }
        }
        mvid_enc_opts_t so = o;
        mvid_enc_t *se = mvid_enc_new(&so);
        CHECK(se != NULL, "sat enc_new");
        int enc_ok = 1;
        if (se) {
            for (int f = 0; f < N2; f++)
                if (mvid_enc_frame(se, frames2 + (size_t)f * W * H, 0, 0, 16) != 0)
                    enc_ok = 0;
            CHECK(enc_ok, "sat enc_frame");
            if (enc_ok) {
                CHECK(mvid_enc_write(se, "mvid_sat.mvid") == 0, "sat write");
                mvid_enc_free(se);
                size_t ssz = 0;
                uint8_t *sb = mvid_read_file("mvid_sat.mvid", &ssz);
                CHECK(sb != NULL, "sat read");
                if (sb) {
                    static uint8_t ssheet[MVID_MAX_TILES * 64];
                    static uint16_t smap[64 * 64];
                    mvid_t sv;
                    CHECK(mvid_open(&sv, sb, ssz, ssheet, smap) == 0, "sat open");
                    int sat_exact = 1;
                    for (int f = 0; f < N2; f++) {
                        if (f) mvid_next(&sv);
                        render(&sv, fb, W, H);
                        const uint16_t *src = frames2 + (size_t)f * W * H;
                        for (int i = 0; i < W * H; i++)
                            if (fb[i] != src[i]) { sat_exact = 0; break; }
                        if (!sat_exact) break;
                    }
                    CHECK(sat_exact, "saturation: decoded frames are byte-exact (no tile-0 fallback)");
                    mvid_close(&sv);
                    free(sb);
                }
            } else {
                mvid_enc_free(se);
            }
        }
        free(frames2);
    }

    /* ---- cart packaging (kind 11) ---- */
    static uint8_t cart[1 << 20];
    ms_cart_writer_t w;
    ms_cart_writer_begin(&w, cart, sizeof(cart));
    w.flags = MS_CART_F_EXT;
    const int arc = ms_cart_add(&w, "splash", MS_A_MVID, blob, sz);
        CHECK(arc == MS_CART_OK, "cart add mvid");
    const int n = ms_cart_finish(&w);
    CHECK(n > 0, "cart finish");
    ms_cart_t c;
    CHECK(ms_cart_mount(&c, cart, (size_t)n) == MS_CART_OK, "cart mounts with an MVID asset");
    ms_asset_t a;
    CHECK(ms_cart_find(&c, "splash", &a) == 0 && a.kind == MS_A_MVID, "mvid asset found");
    cart[n - 8] ^= 0xFF;                     /* break the payload CRC */
    CHECK(ms_cart_mount(&c, cart, (size_t)n) != MS_CART_OK, "corrupt mvid is rejected");

    free(blob);
    free(frames);
    printf(fails ? "mosaic_video_test: %d FAILURE(S)\n" : "mosaic_video_test: ok (lossless, pan, cart)\n", fails);
    return fails ? 1 : 0;
}
