/* SPDX-License-Identifier: Apache-2.0 */
/* radial_demo — PLAT-063 (docs/61): the encoder radial drawn through the real
 * PPU. A scripted knob turns, commits on the push, auto-commits on a still
 * knob, and reopens at the last committed entry. 320x240 PPM frames, 60 fps.
 *
 *   radial_demo <outdir> [frames]
 *
 * The sprite sheet is built in memory: eight 16x16 4bpp icons, each a 2x2
 * tile block; palette slot 1 is the highlight the lit entry is drawn in
 * (ms_radial_cfg `hipal=1`). Each entry has a label (`labels=`, `lslot=2`),
 * drawn on the PPU's overlay text plane under its icon: normal labels in
 * pal_bg slot 2, the lit entry's in slot 3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mosaic/ms_radial.h"
#include "mosaic/ms_game.h"

#define W 320
#define H 240

static uint16_t fb[W * H];
static uint8_t tiles[8 * 4 * 32];
static uint8_t sframes[8 * 8];
static ms_sheet_t sheet;

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const uint16_t c = fb[i];
        const uint8_t px[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

/* Eight 8x8 icons (each pattern pixel is a 2x2 block of the 16x16 sprite), all
 * symmetric across the diagonal so the tile order does not matter. Values: 1
 * edge, 2 fill, 3 light. */
static const char *icons[8][8] = {
    { "00222200", "02111120", "21100112", "21000012", "21000012", "21100112", "02111120", "00222200" }, /* ring */
    { "31000013", "13100131", "01311310", "00133100", "00133100", "01311310", "13100131", "31000013" }, /* X    */
    { "00022000", "00022000", "00233200", "22333322", "22333322", "00233200", "00022000", "00022000" }, /* plus */
    { "33333333", "32222223", "32222223", "32222223", "32222223", "32222223", "32222223", "33333333" }, /* box  */
    { "00033000", "00322300", "03222230", "32222223", "32222223", "03222230", "00322300", "00033000" }, /* gem  */
    { "00222200", "02333320", "23300332", "23000032", "23000032", "23300332", "02333320", "00222200" }, /* disc */
    { "33333333", "00000000", "22222222", "00000000", "22222222", "00000000", "33333333", "00000000" }, /* bars */
    { "33000033", "33000033", "00000000", "00022000", "00022000", "00000000", "33000033", "33000033" }, /* dots */
};

/* One 16x16 icon -> 4 tiles of 8x8 4bpp (tile 0 TL, 1 TR, 2 BL, 3 BR), each
 * nibble pair duplicated so the horizontal nibble order cannot matter. */
static void build_sheet(void)
{
    memset(tiles, 0, sizeof tiles);
    for (int ic = 0; ic < 8; ic++) {
        for (int t = 0; t < 4; t++) {
            uint8_t *tile = tiles + (ic * 4 + t) * 32;
            const int ox = (t & 1) * 8, oy = (t >> 1) * 8;
            for (int y = 0; y < 8; y++) {
                for (int xb = 0; xb < 4; xb++) {
                    const int X = ox + xb * 2;
                    const int Y = oy + y;
                    const int v = icons[ic][Y / 2][X / 2] - '0';
                    tile[y * 4 + xb] = (uint8_t)((v << 4) | v);
                }
            }
        }
    }
    for (int i = 0; i < 8; i++) {
        uint8_t *f = sframes + i * 8;                    /* SPR2 frame: tile_base u16, wt, ht, px, py, flags, res */
        f[0] = (uint8_t)(i * 4); f[1] = 0; f[2] = 2; f[3] = 2; f[4] = 0; f[5] = 0; f[6] = 0; f[7] = 0;
    }
    memset(&sheet, 0, sizeof sheet);
    sheet.tiles = tiles; sheet.n_tiles = 32; sheet.n_frames = 8;
    sheet.bpp = 4; sheet.spr1 = 0;
    sheet.frames_raw = sframes;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/radframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 330;
    build_sheet();

    ms_ppu_t ppu;
    ms_ppu_reset(&ppu, MS_MODE_TEXT, W, H);
    ppu.fx.backdrop = col(6, 7, 12);
    ppu.fx.brightness = 16;
    /* normal slot: dark blue-grey edge, slate fill, pale light */
    ppu.pal_spr[1] = col(8, 10, 20); ppu.pal_spr[2] = col(18, 22, 40); ppu.pal_spr[3] = col(26, 30, 52);
    /* highlight slot 1 (index 16+): amber edge, orange fill, near-white light */
    ppu.pal_spr[17] = col(18, 8, 2); ppu.pal_spr[18] = col(30, 16, 4); ppu.pal_spr[19] = col(31, 29, 20);

    /* PLAT-063 labels: pal_bg slots 2 (normal labels) and 3 (the lit entry) */
    ppu.pal_bg[2 * 4 + 1] = col(30, 30, 34); ppu.pal_bg[2 * 4 + 2] = col(3, 3, 6);   ppu.pal_bg[2 * 4 + 3] = col(10, 10, 14);
    ppu.pal_bg[3 * 4 + 1] = col(31, 29, 20); ppu.pal_bg[3 * 4 + 2] = col(14, 6, 2);  ppu.pal_bg[3 * 4 + 3] = col(18, 8, 2);
    ms_text_t lt;
    ms_text_init(&lt);
    ms_text_bind_overlay(&ppu, &lt);

    ms_radial_cfg_t cfg;
    if (ms_radial_cfg_parse(&cfg, "frames=0,1,2,3,4,5,6,7 radius=64 lslot=2 "
                                  "labels=ATTACK,DEFEND,FOLLOW,HOLD,COVER,REGROUP,RETREAT,WAIT") != 0) {
        fprintf(stderr, "radial_demo: bad cfg\n");
        return 1;
    }
    ms_radial_t r;
    ms_radial_init(&r);

    int ncommit = 0;
    printf("radial_demo: %d frames, 8 entries, radius %d, idle %u\n", nframes, cfg.radius, (unsigned)cfg.idle_frames);
    for (int f = 0; f < nframes; f++) {
        int16_t enc = 0;
        uint8_t push = 0;
        int want_open = 0, start = 0;      /* start < 0: resume at the last committed entry */
        /* --- the scripted hand --- */
        if (f == 10)  { push = 1; want_open = 1; start = 0; }       /* press opens, lit 0 */
        else if (f == 11) push = 0;                     /* release arms the commit */
        else if (f == 20 || f == 34 || f == 48) enc = 1;    /* three clicks -> lit 3 */
        else if (f == 62) enc = -1;                     /* back one -> lit 2 */
        else if (f == 78) push = 1;                     /* commit lit 2 */
        else if (f == 130) { push = 1; want_open = 1; start = -1; }  /* reopen at the last committed */
        else if (f == 131) push = 0;
        else if (f == 150 || f == 158) enc = 1;         /* -> lit 4, then let go: idle commit at 203 */
        else if (f == 240) { push = 1; want_open = 1; start = 0; }   /* reopen at the top */
        else if (f == 241) push = 0;
        else if (f == 250) enc = 2;                     /* -> lit 2 */
        else if (f == 262) enc = -3;                    /* -> wraps left to lit 7 */
        else if (f == 290) push = 1;                    /* commit lit 7 */
        else if (f == 291) push = 0;

        if (want_open) {
            const int lit = ms_radial_open(&r, &cfg, start);
            printf("  f%03d open(start %d) -> lit %d\n", f, start, lit);
        }
        int res = MS_RADIAL_CLOSED;
        if (r.open) res = ms_radial_step(&r, &cfg, enc, push);
        if (res >= 0) {
            ncommit++;
            printf("  f%03d committed %d (%s)\n", f, res, push ? "push" : "still knob");
        }

        ppu.oam_count = 0;
        if (r.open) {
            ms_radial_draw(&ppu, &r, &cfg, &sheet);
            ms_radial_labels(&lt, &r, &cfg, &sheet, W, H);      /* PLAT-063 labels */
        } else if (lt.enabled) {
            ms_text_clear(&lt);
        }
        ms_text_sync_overlay(&ppu, &lt);
        ms_ppu_render(&ppu, fb);

        char path[260];
        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
    }
    printf("  %d commits, %d frames\n", ncommit, nframes);
    return 0;
}
