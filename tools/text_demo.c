/* SPDX-License-Identifier: Apache-2.0 */
/* text_demo — PLAT-085 (docs/62): the text plane drawn through the real PPU.
 * A 320x240 screen per frame: title, a ticking score and frame counter, the
 * eight colour slots, the same pangram with the shadow on and off, a few
 * lines of prose over a scrolling 4bpp background, and two 16x16 sprites —
 * one at priority 1 (runs UNDER the text) and one at priority 0 (runs OVER
 * it) — so the compositing rule is visible, not just documented.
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
                if (t == 0)      v = ((x + y) & 1) ? 1 : 2;                          /* checker */
                else if (t == 1) v = (x == 0 || y == 0) ? 2 : (x == 7 ? 1 : 0);      /* frame   */
                else if (t == 2) v = ((x == 2 || x == 5) && (y == 2 || y == 5)) ? 3 : 1;
                else             v = ((x + y * 2) % 5 == 0) ? 1 : 0;                 /* stripes */
                if (v) px4(tiles + t * 32, x, y, v);
            }
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            map[y * 32 + x] = (uint16_t)((x * 7 + y * 5) % 4);
}

static void center(ms_text_t *t, int row, int slot, const char *s)
{
    ms_text_set_slot(t, slot);
    ms_text_cursor(t, ((int)MS_TEXT_COLS - (int)strlen(s)) / 2, row);
    ms_text_puts(t, s);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/textframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 300;

    ms_ppu_t ppu;
    ms_ppu_reset(&ppu, MS_MODE_TEXT, W, H);
    ppu.fx.backdrop = col(4, 3, 10);

    /* text palette: slot s = pal_bg[s*4 + 1] ink, [s*4 + 2] shadow */
    static const uint16_t ink[8] = {
        0xFFFF, 0xFFC0, 0x07FF, 0xF8C0, 0x87E0, 0xFB1E, 0xCE7F, 0xFC80
    };
    static const uint16_t shd[8] = {
        0x2102, 0x6200, 0x10C2, 0x4100, 0x2082, 0x5102, 0x2104, 0x6200
    };
    (void)col;
    for (int s = 0; s < 8; s++) {
        ppu.pal_bg[s * 4 + 1] = ink[s];
        ppu.pal_bg[s * 4 + 2] = shd[s];
    }

    static uint8_t bgtiles[4 * 32];
    static uint16_t bgmap[32 * 32];
    build_bg(bgtiles, bgmap);
    ms_bg_t *bg = &ppu.bg[0];
    bg->tiles = bgtiles; bg->map = bgmap; bg->bpp = 4;
    bg->map_w = 32; bg->map_h = 32; bg->enabled = 1; bg->priority = 2;
    bg->pal_slot = 16;                 /* map slot 0 -> bg palette slot 16 -> pal_bg[64..67] */
    ppu.pal_bg[64 + 1] = col(4, 5, 14);
    ppu.pal_bg[64 + 2] = col(7, 7, 20);
    ppu.pal_bg[64 + 3] = col(11, 11, 27);

    static uint8_t sprtile[4 * 32];
    memset(sprtile, 0x11, sizeof sprtile);        /* 16x16 4bpp, index 1 everywhere */
    ppu.pal_spr[1] = col(30, 22, 4);              /* priority-1 sprite: gold    */
    ppu.pal_spr[17] = col(31, 9, 22);             /* priority-0 sprite: magenta */

    ms_text_t t;
    ms_text_init(&t);
    ms_text_bind(&ppu, &t);

    printf("text_demo: %d frames, %dx%d grid, %d glyphs, shadow 1 px\n",
           nframes, MS_TEXT_COLS, MS_TEXT_ROWS, MS_TEXT_GLYPHS);

    for (int f = 0; f < nframes; f++) {
        ms_text_clear(&t);

        center(&t, 1, 1, "MOSAIC");
        center(&t, 2, 2, "TEXT PLANE - PLAT-085");
        ms_text_set_slot(&t, 6);
        ms_text_cursor(&t, 0, 3);
        ms_text_puts(&t, "----------------------------------------");

        ms_text_set_slot(&t, 0);
        ms_text_cursor(&t, 2, 5);
        ms_text_puts(&t, "SCORE ");
        ms_text_num(&t, f * 17, 6);
        ms_text_cursor(&t, 22, 5);
        ms_text_puts(&t, "FRAME ");
        ms_text_num(&t, f, 5);
        ms_text_cursor(&t, 2, 6);
        ms_text_puts(&t, "HI    009900");
        ms_text_cursor(&t, 22, 6);
        ms_text_puts(&t, "LIVES 03");

        for (int s = 0; s < 8; s++) {
            ms_text_set_slot(&t, s);
            ms_text_cursor(&t, 3 + (s % 4) * 9, 9 + s / 4);
            ms_text_puts(&t, "SLOT ");
            ms_text_putc(&t, '0' + s);
        }

        ms_text_set_slot(&t, 6); ms_text_cursor(&t, 0, 11); ms_text_puts(&t, "SHADOW ON:");
        ms_text_set_slot(&t, 0); ms_text_set_shadow(&t, 1); ms_text_cursor(&t, 0, 12);
        ms_text_puts(&t, "PACK MY BOX WITH FIVE DOZEN LIQUOR JUGS");
        ms_text_set_slot(&t, 6); ms_text_cursor(&t, 0, 13); ms_text_puts(&t, "SHADOW OFF:");
        ms_text_set_slot(&t, 0); ms_text_set_shadow(&t, 0); ms_text_cursor(&t, 0, 14);
        ms_text_puts(&t, "PACK MY BOX WITH FIVE DOZEN LIQUOR JUGS");
        ms_text_set_shadow(&t, 1);

        ms_text_set_slot(&t, 2); ms_text_cursor(&t, 0, 16);
        ms_text_puts(&t, "ENCODER TURNS THE RING. KNOB COMMITS.");
        ms_text_set_slot(&t, 0); ms_text_cursor(&t, 0, 17);
        ms_text_puts(&t, "40 X 30 CELLS - 8 COLOURS - NO SPRITES");

        ms_text_set_slot(&t, 6); ms_text_cursor(&t, 0, 20);
        ms_text_puts(&t, "P1 SPRITE PASSES UNDER THIS LINE:");
        ms_text_set_slot(&t, 2); ms_text_cursor(&t, 0, 21);
        ms_text_puts(&t, "UNDER THE TEXT  UNDER THE TEXT  UNDER");
        ms_text_set_slot(&t, 6); ms_text_cursor(&t, 0, 23);
        ms_text_puts(&t, "P0 SPRITE PASSES OVER THIS LINE:");
        ms_text_set_slot(&t, 2); ms_text_cursor(&t, 0, 24);
        ms_text_puts(&t, "OVER THE TEXT  OVER THE TEXT  OVER THE");

        if ((f / 20) % 2 == 0) center(&t, 27, 1, "PRESS START");

        ms_text_sync(&ppu, &t);

        bg->scroll_x = (int16_t)(f * 2);
        bg->scroll_y = (int16_t)(f / 2);

        ppu.oam_count = 0;
        const int sx = (f * 3) % (W + 32) - 16;
        ms_oam_t *o = &ppu.oam[ppu.oam_count++];
        memset(o, 0, sizeof *o);
        o->x = (int16_t)sx; o->y = (int16_t)(20 * 8); o->w = 16; o->h = 16; o->bpp = 4;
        o->pal_slot = 0; o->priority = 1; o->affine = -1; o->tiles = sprtile;
        o = &ppu.oam[ppu.oam_count++];
        memset(o, 0, sizeof *o);
        o->x = (int16_t)(W - 16 - sx); o->y = (int16_t)(23 * 8); o->w = 16; o->h = 16; o->bpp = 4;
        o->pal_slot = 1; o->priority = 0; o->affine = -1; o->tiles = sprtile;

        ms_ppu_render(&ppu, fb);

        char path[260];
        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
    }
    return 0;
}
