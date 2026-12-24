/* SPDX-License-Identifier: Apache-2.0 */
/* text_demo — PLAT-085/086 (docs/62, docs/63): the full-featured text plane
 * drawn through the real PPU. 300 frames of 320x240: the 32 px title, the
 * 16 px outlined subtitle, an 8 px HUD with ticking numbers, the eight colour
 * slots, a bold line, then (frames 100..199) a wave-rippled screen, and
 * (frames 200..299) a marquee — the whole plane scrolled by scroll_x. Two
 * 16x16 sprites show the compositing rule: priority 1 passes under the text,
 * priority 0 passes over it.
 *
 *   text_demo <outdir> [frames]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mosaic/ms_text.h"
#include "mosaic/ms_render.h"

#define W 320
#define H 240

static uint16_t fb[W * H];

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

/* 4bpp tile pixel: 2 pixels per byte, even x in the low nibble. */
static void px4(uint8_t *tile, int x, int y, int v)
{
    if (x & 1) tile[y * 4 + (x >> 1)] |= (uint8_t)(v << 4);
    else       tile[y * 4 + (x >> 1)] |= (uint8_t)v;
}

static void build_bg(uint8_t *tiles, uint16_t *map)
{
    memset(tiles, 0, 4 * 32);
    for (int t = 0; t < 4; t++)
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                int v = 0;
                if (t == 0)      v = ((x + y) & 1) ? 1 : 2;
                else if (t == 1) v = (x == 0 || y == 0) ? 2 : (x == 7 ? 1 : 0);
                else if (t == 2) v = ((x == 2 || x == 5) && (y == 2 || y == 5)) ? 3 : 1;
                else             v = ((x + y * 2) % 5 == 0) ? 1 : 0;
                if (v) px4(tiles + t * 32, x, y, v);
            }
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            map[y * 32 + x] = (uint16_t)((x * 7 + y * 5) % 4);
}

/* centre a string whose glyphs are all `scale` cells wide */
static void center(ms_text_t *t, int row, int slot, int scale, const char *s)
{
    const int w = (int)strlen(s) * scale;
    ms_text_set_slot(t, slot);
    ms_text_cursor(t, (int)(MS_TEXT_COLS - (unsigned)w) / 2, row);
    ms_text_puts(t, s);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/textframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 300;

    ms_ppu_t ppu;
    ms_ppu_reset(&ppu, MS_MODE_TEXT, W, H);
    ppu.fx.backdrop = col(4, 3, 10);

    static const uint16_t ink[8] = {
        0xFFFF, 0xFFC0, 0x07FF, 0xF8C0, 0x87E0, 0xFB1E, 0xCE7F, 0xFC80
    };
    static const uint16_t shd[8] = {
        0x2102, 0x6200, 0x10C2, 0x4100, 0x2082, 0x5102, 0x2104, 0x6200
    };
    static const uint16_t outl[8] = {
        0x0000, 0x1000, 0xFFFF, 0x2000, 0xFFFF, 0x4000, 0x7820, 0x3000
    };
    for (int s = 0; s < 8; s++) {
        ppu.pal_bg[s * 4 + 1] = ink[s];
        ppu.pal_bg[s * 4 + 2] = shd[s];
        ppu.pal_bg[s * 4 + 3] = outl[s];
    }

    static uint8_t bgtiles[4 * 32];
    static uint16_t bgmap[32 * 32];
    build_bg(bgtiles, bgmap);
    ms_bg_t *bg = &ppu.bg[0];
    bg->tiles = bgtiles; bg->map = bgmap; bg->bpp = 4;
    bg->map_w = 32; bg->map_h = 32; bg->enabled = 1; bg->priority = 2;
    bg->pal_slot = 16;
    ppu.pal_bg[64 + 1] = col(4, 5, 14);
    ppu.pal_bg[64 + 2] = col(7, 7, 20);
    ppu.pal_bg[64 + 3] = col(11, 11, 27);

    static uint8_t sprtile[4 * 32];
    memset(sprtile, 0x11, sizeof sprtile);
    ppu.pal_spr[1] = col(30, 22, 4);
    ppu.pal_spr[17] = col(31, 9, 22);

    ms_text_t t;
    ms_text_init(&t);
    ms_text_bind(&ppu, &t);

    printf("text_demo: %d frames, %dx%d grid, faces 8/16/24/32 px, shadow+outline+bold+wave+scroll\n",
           nframes, MS_TEXT_COLS, MS_TEXT_ROWS, 0);

    for (int f = 0; f < nframes; f++) {
        ms_text_clear(&t);
        ms_text_set_shadow(&t, 1);
        ms_text_set_outline(&t, 0);
        ms_text_set_bold(&t, 0);
        ms_text_set_scroll(&t, 0, 0);
        ms_text_set_wave(&t, 0, 32, 0);
        ms_text_tick(&t);

        /* title: 32 px shadowed (cells 0..3) */
        ms_text_set_px(&t, 32);
        center(&t, 0, 1, 4, "MOSAIC");
        /* subtitle: 16 px, outline ring only (shadow off so the ring is clean) */
        ms_text_set_px(&t, 16);
        ms_text_set_shadow(&t, 0);
        ms_text_set_outline(&t, 1);
        center(&t, 5, 2, 2, "TEXT PLANE 2");
        ms_text_set_outline(&t, 0);
        ms_text_set_shadow(&t, 1);

        /* HUD: 8 px */
        ms_text_set_px(&t, 8);
        ms_text_set_slot(&t, 0);
        ms_text_cursor(&t, 1, 8);
        ms_text_puts(&t, "SCORE ");
        ms_text_num(&t, (f * 17) % 100000, 6);
        ms_text_cursor(&t, 21, 8);
        ms_text_puts(&t, "FRAME ");
        ms_text_num(&t, f, 4);
        ms_text_set_slot(&t, 6);
        ms_text_cursor(&t, 1, 9);
        ms_text_puts(&t, "SIZES 8 16 24 32");
        ms_text_cursor(&t, 21, 9);
        ms_text_puts(&t, "SLOTS 01234567");
        ms_text_set_slot(&t, 7);
        ms_text_cursor(&t, 1, 10);
        ms_text_puts(&t, "SLOT 7 TEXT");

        /* eight slots on one row */
        for (int s = 0; s < 8; s++) {
            ms_text_set_slot(&t, s);
            ms_text_cursor(&t, 2 + s * 4, 12);
            ms_text_putc(&t, 'A' + s);
        }

        /* bold line */
        ms_text_set_slot(&t, 1);
        ms_text_set_bold(&t, 1);
        ms_text_cursor(&t, 1, 14);
        ms_text_puts(&t, "BOLD: THIS LINE IS DOUBLE-STRUCK");
        ms_text_set_bold(&t, 0);

        /* 24 px line (cells 16..18) */
        ms_text_set_px(&t, 24);
        ms_text_set_slot(&t, 4);
        ms_text_cursor(&t, 1, 16);
        ms_text_puts(&t, "24 PX");

        /* 8 px body, two lines that the sprites pass under/over */
        ms_text_set_px(&t, 8);
        ms_text_set_slot(&t, 6);
        ms_text_cursor(&t, 1, 21);
        ms_text_puts(&t, "P1 SPRITE PASSES UNDER THIS LINE:");
        ms_text_set_slot(&t, 2);
        ms_text_cursor(&t, 1, 22);
        ms_text_puts(&t, "UNDER THE TEXT  UNDER THE TEXT  UNDER");
        ms_text_set_slot(&t, 6);
        ms_text_cursor(&t, 1, 24);
        ms_text_puts(&t, "P0 SPRITE PASSES OVER THIS LINE:");
        ms_text_set_slot(&t, 2);
        ms_text_cursor(&t, 1, 25);
        ms_text_puts(&t, "OVER THE TEXT  OVER THE TEXT  OVER THE");

        /* phases: wave, then marquee */
        if (f >= 100 && f < 200) {
            ms_text_set_wave(&t, 3, 32, 6);
        } else if (f >= 200) {
            ms_text_set_wave(&t, 0, 32, 0);
            ms_text_set_scroll(&t, -((f - 200) * 2), 0);
        }
        if (f < 100 && (f / 20) % 2 == 0) {
            ms_text_set_px(&t, 16);
            center(&t, 28, 1, 2, "PRESS START");
        }

        ms_text_sync(&ppu, &t);

        bg->scroll_x = (int16_t)(f * 2);
        bg->scroll_y = (int16_t)(f / 2);

        ppu.oam_count = 0;
        const int sx = (f * 3) % (W + 32) - 16;
        ms_oam_t *o = &ppu.oam[ppu.oam_count++];
        memset(o, 0, sizeof *o);
        o->x = (int16_t)sx; o->y = (int16_t)(21 * 8); o->w = 16; o->h = 16; o->bpp = 4;
        o->pal_slot = 0; o->priority = 1; o->affine = -1; o->tiles = sprtile;
        o = &ppu.oam[ppu.oam_count++];
        memset(o, 0, sizeof *o);
        o->x = (int16_t)(W - 16 - sx); o->y = (int16_t)(24 * 8); o->w = 16; o->h = 16; o->bpp = 4;
        o->pal_slot = 1; o->priority = 0; o->affine = -1; o->tiles = sprtile;

        ms_ppu_render(&ppu, fb);

        char path[260];
        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
    }
    return 0;
}
