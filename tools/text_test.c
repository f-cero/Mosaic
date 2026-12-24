/* SPDX-License-Identifier: Apache-2.0 */
/* ms_text acceptance test (PLAT-085 / PLAT-086, docs/62, docs/63): the FNT1
 * font, the text plane, its faces/sizes, the effects, the PPU seam, the VM
 * seam, and the measured cost of a full screen of text. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mosaic/ms_text.h"
#include "mosaic/ms_font.h"
#include "mosaic/ms_render.h"
#include "mosaic/ms_vm.h"
#include "mosaic/ms_game.h"
#include "mosaic/ms_types.h"

static int fails = 0;
static char buf[256];
static void check(const char *name, int ok, const char *detail)
{
    printf("  %-64s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

static uint16_t fb[MS_SCREEN_W * MS_SCREEN_H];
static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

/* One pixel of a built-in font tile (global tile index). */
static int tile_px(int tile, int x, int y)
{
    const uint8_t *t = ms_font_tile_base(&ms_font_builtin) + (size_t)tile * 16u;
    const uint8_t b = t[y * 2 + (x >> 2)];
    return (b >> ((x & 3) * 2)) & 3;
}

/* Read the string that sits at (col,row) for the 8 px face (single-tile
 * glyphs, shadow tiles shifted back by 96) until the first blank cell. */
static int read_cells(const ms_text_t *t, int col_, int row, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < cap - 1 && col_ + i < (int)MS_TEXT_COLS; i++) {
        const uint16_t e = t->map[(unsigned)row * MS_TEXT_MAP_W + (unsigned)(col_ + i)];
        int tile = e & MS_TEXT_TILE_MASK;
        if (!tile) break;
        if (tile >= 96) tile -= 96;
        out[n++] = (char)(tile + 32);
    }
    out[n] = 0;
    return n;
}

static double bench(ms_ppu_t *ppu, int frames)
{
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int f = 0; f < frames; f++) { ppu->stat_bg_px = 0; ms_ppu_render(ppu, fb); }
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((double)(b.tv_sec - a.tv_sec) * 1e6 + (double)(b.tv_nsec - a.tv_nsec) / 1e3) / frames;
}

int main(void)
{
    printf("ms_text (PLAT-085/086)\n");
    const uint8_t *blob = ms_font_builtin.blob;

    /* 1. the font -------------------------------------------------------------- */
    {
        int ok = ms_check_font(blob, ms_font_builtin.size) == 1 &&
                 ms_font_nfaces(&ms_font_builtin) == 4 &&
                 ms_font_first(&ms_font_builtin) == 32 && ms_font_last(&ms_font_builtin) == 127 &&
                 ms_font_px_height(&ms_font_builtin, 0) == 8 && ms_font_px_height(&ms_font_builtin, 1) == 16 &&
                 ms_font_px_height(&ms_font_builtin, 2) == 24 && ms_font_px_height(&ms_font_builtin, 3) == 32 &&
                 ms_font_ht_cells(&ms_font_builtin, 0) == 1 && ms_font_ht_cells(&ms_font_builtin, 3) == 4 &&
                 ms_font_has_shadow(&ms_font_builtin, 0) && ms_font_has_shadow(&ms_font_builtin, 3);
        snprintf(buf, sizeof buf, "%u bytes, %d faces, %d..%d", (unsigned)ms_font_builtin.size,
                 ms_font_nfaces(&ms_font_builtin), ms_font_first(&ms_font_builtin), ms_font_last(&ms_font_builtin));
        check("builtin font: FNT1, 4 faces at 8/16/24/32 px, ASCII 32..127, shadow", ok, buf);
    }
    {
        int w = 0, t = 0, ws = 0, ts = 0, w16 = 0, t16 = 0, w32 = 0, t32 = 0;
        ms_font_glyph(&ms_font_builtin, 0, 0, 'A', &w, &t);
        ms_font_glyph(&ms_font_builtin, 0, 1, 'A', &ws, &ts);
        ms_font_glyph(&ms_font_builtin, 1, 0, 'A', &w16, &t16);
        ms_font_glyph(&ms_font_builtin, 3, 1, 'A', &w32, &t32);
        snprintf(buf, sizeof buf, "8px 'A' %d/%d (want 33/129), 16px %d w %d (want 324, 2), 32px shadow %d w %d", t, ts, t16, w16, t32, w32);
        check("glyph lookup: tiles and widths per face (8 px 33, 16 px 324, 32 px w 4)",
              t == 33 && ts == 129 && t16 == 324 && w16 == 2 && w == 1 && ws == 1 && w32 == 4 && t32 > 2688, buf);
    }
    {
        int w = 0, t = 0, ws = 0, ts = 0, bad = 0, sh = 0;
        ms_font_glyph(&ms_font_builtin, 0, 0, 'B', &w, &t);
        ms_font_glyph(&ms_font_builtin, 0, 1, 'B', &ws, &ts);
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int a = tile_px(t, x, y), b = tile_px(ts, x, y);
            if ((a == 1) != (b == 1)) bad++;
            if (b == 2) { sh++; if (!(x > 0 && y > 0 && tile_px(t, x - 1, y - 1) == 1 && a == 0)) bad++; }
        }
        snprintf(buf, sizeof buf, "'B': %d shadow pixels, %d mismatches", sh, bad);
        check("shadow variant: same ink, index 2 where the pixel up-left is ink", bad == 0 && sh > 4, buf);
    }
    {
        uint8_t *m = (uint8_t *)malloc(ms_font_builtin.size);
        memcpy(m, blob, ms_font_builtin.size);
        const int r_ok = ms_check_font(m, ms_font_builtin.size);
        m[0] = 2;  const int r_ver = ms_check_font(m, ms_font_builtin.size); memcpy(m, blob, ms_font_builtin.size);
        const int r_trunc = ms_check_font(m, ms_font_builtin.size - 1);
        m[40] = 0;  const int r_w0 = ms_check_font(m, ms_font_builtin.size);
        free(m);
        snprintf(buf, sizeof buf, "valid %d, bad version %d, truncated %d, zero width %d", r_ok, r_ver, r_trunc, r_w0);
        check("FNT1 validation rejects a bad version, a short blob and a zero width",
              r_ok == 1 && r_ver == 0 && r_trunc == 0 && r_w0 == 0, buf);
    }

    /* 2. the grid -------------------------------------------------------------- */
    {
        ms_text_t t; ms_text_init(&t);
        snprintf(buf, sizeof buf, "x %d y %d slot %d prio %d face %d shadow %d bold %d outline %d enabled %d", t.x, t.y, t.slot, t.priority, t.face, t.shadow, t.bold, t.outline, t.enabled);
        check("init: cursor home, face 0, shadow on, no effects, plane off, engine font",
              t.x == 0 && t.y == 0 && t.slot == 0 && t.priority == 0 && t.face == 0 && t.shadow == 1 && t.bold == 0 &&
              t.outline == 0 && t.enabled == 0 && t.font == &ms_font_builtin, buf);

        ms_text_puts(&t, "A");
        const uint16_t e0 = t.map[0];
        ms_text_set_shadow(&t, 0);
        ms_text_puts(&t, "B");
        const uint16_t e1 = t.map[1];
        snprintf(buf, sizeof buf, "[0]=%u (want %d), [1]=%u (want 34), x=%d", e0, 33 + 96, e1, t.x);
        check("putc writes the glyph tile; the shadow variant adds 96; cursor advances",
              e0 == 33 + 96 && e1 == 34 && t.x == 2 && t.enabled == 1, buf);

        ms_text_clear(&t);
        snprintf(buf, sizeof buf, "x %d y %d enabled %d [0] %u", t.x, t.y, t.enabled, t.map[0]);
        check("clear blanks the grid, homes the cursor and turns the plane off",
              t.x == 0 && t.y == 0 && t.enabled == 0 && t.map[0] == 0, buf);

        ms_text_init(&t);
        const int n = ms_text_puts(&t, "HI\nOK");
        char a[8], b[8];
        read_cells(&t, 0, 0, a, sizeof a);
        read_cells(&t, 0, 1, b, sizeof b);
        snprintf(buf, sizeof buf, "n %d, row0 '%s', row1 '%s', cursor (%d,%d)", n, a, b, t.x, t.y);
        check("newline returns to column 0 of the next row", n == 5 && !strcmp(a, "HI") && !strcmp(b, "OK") && t.x == 2 && t.y == 1, buf);

        ms_text_init(&t);
        ms_text_cursor(&t, 38, 0);
        const int w = ms_text_puts(&t, "ABCD");
        read_cells(&t, 38, 0, a, sizeof a);
        read_cells(&t, 0, 1, b, sizeof b);
        snprintf(buf, sizeof buf, "wrote %d, row0[38] '%s', row1[0] '%s', cursor (%d,%d)", w, a, b, t.x, t.y);
        check("the cursor wraps from column 39 to column 0 of the next row",
              w == 4 && !strcmp(a, "AB") && !strcmp(b, "CD") && t.x == 2 && t.y == 1, buf);

        ms_text_init(&t);
        ms_text_cursor(&t, 0, 29);
        char row[64];
        memset(row, 'X', 40); row[40] = 0;
        const int fullrow = ms_text_puts(&t, row);
        const int extra = ms_text_puts(&t, "Z");
        const uint16_t last = t.map[29u * MS_TEXT_MAP_W + 39u];
        snprintf(buf, sizeof buf, "40 on the last row -> %d, one more -> %d, cursor x %d, row0[0] %u", fullrow, extra, t.x, t.map[0]);
        check("writing past the last cell is dropped, not wrapped over row 0",
              fullrow == 40 && extra == 0 && t.x == MS_TEXT_COLS && last != 0 && t.map[0] == 0, buf);

        ms_text_init(&t);
        ms_text_putc(&t, 1);
        snprintf(buf, sizeof buf, "tile %u (want '?' = 63-32+96 = 127)", (unsigned)(t.map[0] & MS_TEXT_TILE_MASK));
        check("a character with no glyph is drawn as '?'", (t.map[0] & MS_TEXT_TILE_MASK) == 127, buf);

        ms_text_init(&t);
        ms_text_set_slot(&t, 5);
        ms_text_puts(&t, "A");
        ms_text_set_priority(&t, 9);
        const int pc = t.priority;
        ms_text_set_priority(&t, -3);
        const int p0 = t.priority;
        snprintf(buf, sizeof buf, "entry %#06x (slot bits = %u), priority clamp %d then %d", t.map[0], (t.map[0] >> MS_TEXT_SLOT_SHIFT) & 7u, pc, p0);
        check("slot 5 tags bits 12..14 of the cell; priority clamps to 0..3",
              ((t.map[0] >> MS_TEXT_SLOT_SHIFT) & 7u) == 5 && (t.map[0] & MS_TEXT_TILE_MASK) == 129 && pc == 3 && p0 == 0, buf);
    }

    /* 3. sizes (faces) ---------------------------------------------------------- */
    {
        ms_text_t t; ms_text_init(&t);
        ms_text_set_px(&t, 16);
        const int f16 = t.face;
        ms_text_set_shadow(&t, 0);
        ms_text_putc(&t, 'A');
        const uint16_t a00 = t.map[0], a10 = t.map[1];
        const uint16_t a01 = t.map[MS_TEXT_MAP_W], a11 = t.map[MS_TEXT_MAP_W + 1];
        snprintf(buf, sizeof buf, "face %d, cells %u %u / %u %u (want 324 325 / 326 327), cursor (%d,%d)", f16, a00, a10, a01, a11, t.x, t.y);
        check("16 px: 'A' fills a 2x2 block of cells and advances two columns",
              f16 == 1 && a00 == 324 && a10 == 325 && a01 == 326 && a11 == 327 && t.x == 2 && t.y == 0, buf);
        ms_text_putc(&t, '\n');
        const int y_nl = t.y;
        ms_text_set_px(&t, 24); const int f24 = t.face;
        ms_text_set_px(&t, 32); const int f32 = t.face;
        ms_text_set_px(&t, 12); const int f12 = t.face;
        ms_text_set_px(&t, 100); const int f100 = t.face;
        ms_text_set_px(&t, 8);
        snprintf(buf, sizeof buf, "newline y %d, 24->%d 32->%d 12->%d 100->%d", y_nl, f24, f32, f12, f100);
        check("newline advances by the face height; set_px picks the nearest face",
              y_nl == 2 && f24 == 2 && f32 == 3 && f12 == 0 && f100 == 3, buf);

        ms_text_init(&t);
        ms_text_set_shadow(&t, 0);
        ms_text_set_px(&t, 16);
        ms_text_cursor(&t, 39, 0);
        ms_text_putc(&t, 'A');
        snprintf(buf, sizeof buf, "map[2][0] %u, map[3][0] %u, cursor (%d,%d)", t.map[2u * MS_TEXT_MAP_W], t.map[3u * MS_TEXT_MAP_W], t.x, t.y);
        check("a 16 px glyph that does not fit at column 39 wraps before it is written",
              t.map[2u * MS_TEXT_MAP_W] == 324 && t.map[3u * MS_TEXT_MAP_W] == 326 && t.x == 2 && t.y == 2, buf);
    }

    /* 4. a cart-supplied, proportional font --------------------------------------- */
    {
        uint8_t f[8 + 8 + 3 + 4 * 16];
        memset(f, 0, sizeof f);
        f[0] = 1; f[1] = 1; f[2] = 32; f[3] = 34;          /* FNT1: one face, 32..34      */
        f[8] = 1; f[9] = 2; f[10] = 1; f[11] = 8;          /* ht 1, maxw 2, plain, 8 px   */
        f[16] = 1; f[17] = 2; f[18] = 1;                   /* widths: ' ' 1, 'A' 2, 'B' 1 */
        for (int y = 0; y < 8; y++) {                      /* tiles: ' ' blank, 'A' 1,2, 'B' 3 */
            f[19 + 16 + y * 2] = 0x44;                     /* px 1,3 ink      */
            f[19 + 32 + y * 2] = 0xFF;                     /* every px ink    */
            f[19 + 48 + y * 2] = 0x01;                     /* px 0 ink        */
        }
        ms_font_t pf;
        const int ok = ms_font_load(&pf, f, sizeof f) == 0;
        ms_text_t t; ms_text_init(&t);
        ms_text_set_font(&t, &pf);
        ms_text_set_shadow(&t, 0);
        const int n = ms_text_puts(&t, "!\"");            /* codes 33 (2 cells) and 34 (1) */
        const uint16_t c0 = t.map[0], c1 = t.map[1], c2 = t.map[2];
        const int nq = ms_text_putc(&t, 'C');              /* not in 32..34, no '?' */
        snprintf(buf, sizeof buf, "valid %d, '!\"' -> %u %u %u, cursor (%d,%d), 'C' -> %d", ok, c0, c1, c2, t.x, t.y, nq);
        check("proportional: code 33 is two cells (tiles 1,2), code 34 one (tile 3); unknown drops",
              ok && c0 == 1 && c1 == 2 && c2 == 3 && t.x == 3 && n == 2 && nq == 0, buf);
        ms_text_set_font(&t, NULL);
        check("set_font(NULL) restores the engine font", t.font == &ms_font_builtin, "");
    }

    /* 5. the plane on the PPU: pixels, colour, priority ----------------------------- */
    {
        ms_ppu_t ppu; ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        ppu.fx.backdrop = col(2, 2, 6);
        ppu.pal_bg[1] = col(31, 31, 31);   /* slot 0 ink     */
        ppu.pal_bg[2] = col(31, 0, 0);     /* slot 0 shadow  */
        ppu.pal_bg[3] = col(31, 31, 0);    /* slot 0 outline */
        ppu.pal_bg[5] = col(0, 31, 0);     /* slot 1 ink     */
        ppu.pal_bg[6] = col(0, 0, 31);     /* slot 1 shadow  */
        ppu.pal_bg[7] = col(31, 0, 31);    /* slot 1 outline */

        ms_text_t t; ms_text_init(&t);
        ms_text_set_shadow(&t, 0);
        ms_text_bind(&ppu, &t);
        const int off_before = ppu.text.enabled;
        ms_text_puts(&t, "A");
        ms_text_sync(&ppu, &t);
        snprintf(buf, sizeof buf, "bound disabled %d, after one glyph %d", off_before, ppu.text.enabled);
        check("the plane is bound off and turns on with the first glyph", off_before == 0 && ppu.text.enabled == 1, buf);

        ms_ppu_render(&ppu, fb);
        int match = 0, ink = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int want = tile_px(33, x, y) == 1 ? 1 : 0;
            const uint16_t got = fb[y * MS_SCREEN_W + x];
            const uint16_t exp = want ? col(31, 31, 31) : col(2, 2, 6);
            if (got == exp) match++;
            if (want) ink++;
        }
        snprintf(buf, sizeof buf, "%d/64 pixels as the glyph says, %d ink pixels drawn", match, ink);
        check("the rendered cell is the font's tile, ink and transparent, pixel for pixel",
              match == 64 && ink > 8 && ink < 40, buf);

        /* shadow on: slot 1, glyph 'B' at (2,0) -> cell x 16..23 */
        ms_text_clear(&t);
        ms_text_set_shadow(&t, 1);
        ms_text_set_slot(&t, 1);
        ms_text_cursor(&t, 2, 0);
        ms_text_putc(&t, 'B');
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        int m2 = 0, sh = 0, ink2 = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int v = tile_px('B' - 32 + 96, x, y);
            const uint16_t got = fb[y * MS_SCREEN_W + 16 + x];
            const uint16_t exp = v == 1 ? col(0, 31, 0) : v == 2 ? col(0, 0, 31) : col(2, 2, 6);
            if (got == exp) m2++;
            if (v == 2) sh++;
            if (v == 1) ink2++;
        }
        const int cleared = fb[0] == col(2, 2, 6) && fb[7] == col(2, 2, 6);
        snprintf(buf, sizeof buf, "%d/64 pixels (ink %d slot 1, shadow %d slot 1), old cell blank %d", m2, ink2, sh, cleared);
        check("slot 1 recolours ink and shadow; the shadow glyph draws index 2 pixels",
              m2 == 64 && ink2 > 8 && sh > 4 && cleared, buf);

        /* priority against a tile layer: text is always over every tile layer */
        static uint8_t bgtiles[16 * 32];
        static const uint16_t bgmap[1] = { (uint16_t)(2 << 10) };
        memset(bgtiles, 0, sizeof bgtiles);
        memset(bgtiles, 0x11, 32);                       /* 4bpp: index 1 everywhere */
        ppu.pal_bg[2 * 16 + 1] = col(6, 20, 6);
        ppu.bg[0].tiles = bgtiles; ppu.bg[0].map = bgmap; ppu.bg[0].bpp = 4;
        ppu.bg[0].map_w = 1; ppu.bg[0].map_h = 1;
        ppu.bg[0].enabled = 1; ppu.bg[0].priority = 0;
        ms_text_set_priority(&t, 3);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        int over = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            if (tile_px('B' - 32 + 96, x, y) == 1 && fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) over++;
        const uint16_t bgpix = fb[100 * MS_SCREEN_W + 100];
        snprintf(buf, sizeof buf, "%d ink pixels over the tile layer, bg pixel %#06x (want %#06x)", over, bgpix, col(6, 20, 6));
        check("text at priority 3 is still over a tile layer at priority 0", over == ink2 && bgpix == col(6, 20, 6), buf);
        ppu.bg[0].enabled = 0;

        /* priority against sprites: same scale, the sprite wins a tie */
        static uint8_t sprtile[32];
        memset(sprtile, 0x11, sizeof sprtile);
        ppu.pal_spr[1] = col(31, 31, 0);
        ppu.oam_count = 1;
        memset(&ppu.oam[0], 0, sizeof ppu.oam[0]);
        ppu.oam[0].x = 16; ppu.oam[0].y = 0; ppu.oam[0].w = 8; ppu.oam[0].h = 8;
        ppu.oam[0].bpp = 4; ppu.oam[0].tiles = sprtile; ppu.oam[0].affine = -1;
        ms_text_set_priority(&t, 0);
        ppu.oam[0].priority = 0;
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        int ink_cell = 0, spr_cell = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            if (tile_px('B' - 32 + 96, x, y) == 1) {
                if (fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) ink_cell++;
                if (fb[y * MS_SCREEN_W + 16 + x] == col(31, 31, 0)) spr_cell++;
            }
        snprintf(buf, sizeof buf, "text p0 / sprite p0: %d ink vs %d sprite pixels", ink_cell, spr_cell);
        check("a sprite of the same priority draws over the text", spr_cell == ink2 && ink_cell == 0, buf);
        ppu.oam[0].priority = 1;
        ms_ppu_render(&ppu, fb);
        ink_cell = spr_cell = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            if (tile_px('B' - 32 + 96, x, y) == 1) {
                if (fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) ink_cell++;
                if (fb[y * MS_SCREEN_W + 16 + x] == col(31, 31, 0)) spr_cell++;
            }
        snprintf(buf, sizeof buf, "text p0 / sprite p1: %d ink vs %d sprite pixels", ink_cell, spr_cell);
        check("text at priority 0 draws over a sprite at priority 1", ink_cell == ink2 && spr_cell == 0, buf);
        ppu.oam_count = 0;

        ms_text_clear(&t);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        snprintf(buf, sizeof buf, "cleared cell pixel %#06x (want backdrop %#06x)", fb[0], col(2, 2, 6));
        check("a cleared plane leaves the backdrop", fb[0] == col(2, 2, 6) && fb[5 * MS_SCREEN_W + 5] == col(2, 2, 6), buf);

        /* ---- effects -------------------------------------------------------- */
        /* bold: 1-px double strike, spilling into the next cell */
        int gi = -1, gt = 0;
        for (int c = 33; c < 127 && gi < 0; c++) {
            int w, tl;
            ms_font_glyph(&ms_font_builtin, 0, 0, c, &w, &tl);
            for (int y = 0; y < 8; y++) if (tile_px(tl, 7, y) == 1) { gi = c; gt = tl; break; }
        }
        ms_text_init(&t); ms_text_set_shadow(&t, 0); ms_text_bind(&ppu, &t);
        ms_text_putc(&t, gi);
        ms_text_set_bold(&t, 1);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        {
            int bad = 0, spill = 0;
            for (int y = 0; y < 8; y++) for (int x = 0; x < 9; x++) {
                const int ink0 = x < 8 ? (tile_px(gt, x, y) == 1) : 0;
                const int prev = (x > 0) ? (x - 1 < 8 ? (tile_px(gt, x - 1, y) == 1) : 0) : 0;
                const int want = ink0 || prev;
                const int got = fb[y * MS_SCREEN_W + x] == col(31, 31, 31);
                if (got != want) bad++;
                if (x == 8 && want) spill++;
            }
            snprintf(buf, sizeof buf, "glyph U+%04X, %d mismatches, %d spill pixels at x=8", gi, bad, spill);
            check("bold: every ink pixel smears one pixel right, across the cell edge", bad == 0 && spill > 0, buf);
        }
        ms_text_set_bold(&t, 0);

        /* outline: 1-px ring around ink, drawn in slot index 3 */
        ms_text_init(&t); ms_text_set_shadow(&t, 0); ms_text_bind(&ppu, &t);
        ms_text_set_outline(&t, 1);
        ms_text_putc(&t, gi);                      /* a glyph with ink in column 7 */
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        {
            int bad = 0, ring = 0, spill = 0;
            for (int y = 0; y < 8; y++) for (int x = 0; x < 9; x++) {
                int ink0 = x < 8 ? (tile_px(gt, x, y) == 1) : 0;
                int nink = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                    if (!dx && !dy) continue;
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || nx > 7 || ny < 0 || ny > 7) continue;
                    if (tile_px(gt, nx, ny) == 1) nink = 1;
                }
                const int want = ink0 ? 1 : (nink ? 3 : 0);
                const uint16_t exp = want == 1 ? col(31, 31, 31) : want == 3 ? col(31, 31, 0) : col(2, 2, 6);
                if (fb[y * MS_SCREEN_W + x] != exp) bad++;
                if (x < 8 && want == 3) ring++;
                if (x == 8 && want == 3) spill++;
            }
            snprintf(buf, sizeof buf, "%d mismatches, %d ring pixels in the cell, %d at x=8", bad, ring, spill);
            check("outline: ring pixels (slot colour 3) around ink, 8-neighbour, spilling right",
                  bad == 0 && ring > 4 && spill > 0, buf);
        }
        ms_text_set_outline(&t, 0);

        /* wave: per-scanline x shift = amp * sin(y/period + phase) */
        ms_text_init(&t); ms_text_set_shadow(&t, 0); ms_text_bind(&ppu, &t);
        ms_text_cursor(&t, 4, 4);
        ms_text_putc(&t, 'A');
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        static uint16_t fb_a[MS_SCREEN_W * MS_SCREEN_H];
        memcpy(fb_a, fb, sizeof fb_a);
        ms_text_set_wave(&t, 6, 32, 0);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        {
            int bad = 0, moved = 0;
            for (int y = 32; y < 40; y++) {
                const uint32_t turns = ((uint32_t)(uint8_t)((y << 8) >> 5)) << 8;   /* 16.16 turns */
                const int off = (int)((6 * ms_sin((ms_fix)turns)) >> 15);
                for (int x = 0; x < (int)MS_SCREEN_W; x++) {
                    /* the plane is sampled at screen x + off: positive off moves content left */
                    const uint16_t want = (x + off >= 0 && x + off < (int)MS_SCREEN_W) ? fb_a[y * MS_SCREEN_W + (x + off)] : col(2, 2, 6);
                    if (fb[y * MS_SCREEN_W + x] != want) bad++;
                }
                if (off) moved++;
            }
            snprintf(buf, sizeof buf, "%d mismatches over 8 rows, %d rows shifted", bad, moved);
            check("wave: each scanline is the unwaved row shifted by amp*sin(y/period)", bad == 0 && moved > 0, buf);
        }
        ms_text_set_wave(&t, 6, 32, 8);
        const uint16_t ph0 = t.wave_phase;
        for (int i = 0; i < 32; i++) ms_text_tick(&t);
        snprintf(buf, sizeof buf, "phase %u -> %u after 32 ticks at speed 8 (one full turn = 256)", ph0, t.wave_phase);
        check("tick advances the wave phase: 32 frames at speed 8 = one full turn",
              ph0 == 0 && t.wave_phase == 256, buf);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        check("after a full turn the wave renders the same as the unwaved scanlines", fb[32 * MS_SCREEN_W + 32] == fb_a[32 * MS_SCREEN_W + 32], "");

        /* scroll: the whole plane moves by pixels */
        ms_text_set_wave(&t, 0, 32, 0);
        ms_text_set_scroll(&t, -8, 0);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        {
            int bad = 0;
            for (int y = 32; y < 40; y++) for (int x = 8; x < (int)MS_SCREEN_W; x++)
                if (fb[y * MS_SCREEN_W + x] != fb_a[y * MS_SCREEN_W + x - 8]) bad++;
            snprintf(buf, sizeof buf, "%d mismatches", bad);
            check("scroll_x -8 moves the glyph left by one cell", bad == 0, buf);
        }
        ms_text_set_scroll(&t, 0, 8);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        {
            int bad = 0;
            for (int y = 24; y < 32; y++) for (int x = 0; x < (int)MS_SCREEN_W; x++)
                if (fb[y * MS_SCREEN_W + x] != fb_a[(y + 8) * MS_SCREEN_W + x]) bad++;
            snprintf(buf, sizeof buf, "%d mismatches", bad);
            check("scroll_y 8 moves the glyph up by one cell (screen samples plane y+scroll)", bad == 0, buf);
        }
    }

    /* 6. the VM seam: a cart writes and styles text with the TXT* opcodes ----------- */
    {
        static ms_game_t gm;
        memset(&gm, 0, sizeof gm);
        ms_text_init(&gm.text);

        uint8_t img[32 + 160 + 32];
        memset(img, 0, sizeof img);
        size_t n = 0;
        uint8_t *c = img + 32;
        #define OP(op, a, b, cc) do { c[n] = (uint8_t)(op); c[n+1] = (uint8_t)(a); c[n+2] = (uint8_t)(b); c[n+3] = (uint8_t)(cc); n += 4; } while (0)
        #define LDI(reg, v) do { c[n] = MSOP_LDI32; c[n+1] = (uint8_t)(reg); uint32_t _v = (uint32_t)(v); \
            c[n+2] = (uint8_t)_v; c[n+3] = (uint8_t)(_v >> 8); c[n+4] = (uint8_t)(_v >> 16); c[n+5] = (uint8_t)(_v >> 24); n += 6; } while (0)
        LDI(1, 2 * 65536); LDI(2, 1 * 65536);
        OP(MSOP_TXTCUR, 1, 2, 0);                      /* cursor (2,1)                 */
        OP(MSOP_TXTCOL, 0, 2, 0);                      /* slot 2                       */
        OP(MSOP_TXTSHD, 0, 0, 0);                      /* plain glyphs                 */
        OP(MSOP_TXTSCL, 0, 16, 0);                     /* 16 px                        */
        OP(MSOP_TXTSTM, 0, 3, 0);                      /* outline + bold               */
        OP(MSOP_TXTWAV, 0, 0x34, 0x05);                /* amp 4, speed 3, shift 5      */
        LDI(9, -8 * 65536); LDI(10, 4 * 65536);
        OP(MSOP_TXTSCR, 9, 10, 0);                     /* scroll (-8, 4)               */
        c[n++] = MSOP_TXTPUT; c[n++] = 2; c[n++] = 'A'; c[n++] = 'B';
        LDI(3, 1234 * 65536);
        OP(MSOP_TXTNUM, 3, 4, 0);                      /* "1234" (4 digits)            */
        OP(MSOP_RET, 0, 0, 0);
        #undef OP
        #undef LDI
        if (n & 1u) n++;
        ms_wr32(img, MS_PROG_MAGIC); ms_wr32(img + 4, 1);
        ms_wr32(img + 8, (uint32_t)n); ms_wr32(img + 12, (uint32_t)(32 + n));
        ms_wr16(img + 16, 1);
        ms_wr16(img + 32 + n + 0, 0xFFFF);
        ms_wr16(img + 32 + n + 2, 0);
        memcpy(img + 32 + n + 16, "txt", 3);

        ms_program_t pr; ms_vm_t vm;
        const int arc = ms_program_parse(&pr, img, sizeof img);
        ms_vm_init(&vm, &pr, &gm);
        ms_input_t in; memset(&in, 0, sizeof in);
        ms_vm_update(&vm, &in);

        const uint16_t tag = (uint16_t)(2u << MS_TEXT_SLOT_SHIFT);
        const uint16_t c21 = gm.text.map[1u * MS_TEXT_MAP_W + 2u], c31 = gm.text.map[1u * MS_TEXT_MAP_W + 3u];
        const uint16_t c42 = gm.text.map[2u * MS_TEXT_MAP_W + 4u], c52 = gm.text.map[2u * MS_TEXT_MAP_W + 5u];
        const uint16_t c61 = gm.text.map[1u * MS_TEXT_MAP_W + 6u], c91 = gm.text.map[1u * MS_TEXT_MAP_W + 9u];
        const uint16_t c121 = gm.text.map[1u * MS_TEXT_MAP_W + 12u];
        snprintf(buf, sizeof buf, "parse %d err %d: face %d slot %d shadow %d outline %d bold %d wave %d/%d/%d scroll %d,%d",
                 arc, vm.error, gm.text.face, gm.text.slot, gm.text.shadow, gm.text.outline, gm.text.bold,
                 gm.text.wave_amp, gm.text.wave_speed, gm.text.wave_shift, gm.text.scroll_x, gm.text.scroll_y);
        check("VM: TXTCUR/TXTCOL/TXTSHD/TXTSCL/TXTSTM/TXTWAV/TXTSCR set the plane's state",
              arc == 0 && !vm.error && gm.text.face == 1 && gm.text.slot == 2 && gm.text.shadow == 0 &&
              gm.text.outline == 1 && gm.text.bold == 1 && gm.text.wave_amp == 4 && gm.text.wave_speed == 3 &&
              gm.text.wave_shift == 5 && gm.text.scroll_x == -8 && gm.text.scroll_y == 4, buf);
        snprintf(buf, sizeof buf, "A %#06x %#06x / %#06x %#06x | '1' %#06x '2' %#06x '4' %#06x, cursor (%d,%d)",
                 c21, c31, c42, c52, c61, c91, c121, gm.text.x, gm.text.y);
        check("VM: TXTPUT 'AB' at 16 px fills 2x2 cells each; TXTNUM 1234,4 follows, 2 cells a digit",
              c21 == (uint16_t)(324 | tag) && c31 == (uint16_t)(325 | tag) && c42 == (uint16_t)(330 | tag) &&
              c52 == (uint16_t)(331 | tag) && c61 == (uint16_t)(260 | tag) && c91 == (uint16_t)(265 | tag) &&
              c121 == (uint16_t)(272 | tag) && gm.text.x == 14 && gm.text.y == 1, buf);

        uint8_t img2[32 + 8 + 32];
        memset(img2, 0, sizeof img2);
        img2[32] = MSOP_TXTCLR; img2[36] = MSOP_RET;
        ms_wr32(img2, MS_PROG_MAGIC); ms_wr32(img2 + 4, 1);
        ms_wr32(img2 + 8, 8); ms_wr32(img2 + 12, 32 + 8);
        ms_wr16(img2 + 16, 1);
        ms_wr16(img2 + 32 + 8 + 0, 0xFFFF); ms_wr16(img2 + 32 + 8 + 2, 0);
        memcpy(img2 + 32 + 8 + 16, "clr", 3);
        const int b2 = ms_program_parse(&pr, img2, sizeof img2);
        ms_vm_init(&vm, &pr, &gm);
        ms_vm_update(&vm, &in);
        snprintf(buf, sizeof buf, "parse %d: enabled %d, cell %u, face still %d, slot still %d", b2, gm.text.enabled,
                 gm.text.map[1u * MS_TEXT_MAP_W + 2u], gm.text.face, gm.text.slot);
        check("VM: TXTCLR blanks the plane and turns it off; size and slot survive",
              b2 == 0 && gm.text.enabled == 0 && gm.text.map[1u * MS_TEXT_MAP_W + 2u] == 0 && gm.text.face == 1 && gm.text.slot == 2, buf);
    }

    /* 7. the cost of a screen of text ----------------------------------------------- */
    {
        ms_ppu_t ppu; ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        ppu.fx.backdrop = col(2, 2, 6);
        ppu.pal_bg[1] = col(31, 31, 31); ppu.pal_bg[2] = col(0, 0, 0); ppu.pal_bg[3] = col(31, 0, 0);
        ms_text_t t; ms_text_init(&t); ms_text_bind(&ppu, &t);
        ms_text_set_shadow(&t, 0); ms_text_sync(&ppu, &t);
        const double us_empty = bench(&ppu, 120);

        ms_text_set_shadow(&t, 1);
        for (int i = 0; i < (int)(MS_TEXT_COLS * MS_TEXT_ROWS); i++) ms_text_putc(&t, 'A' + (i % 26));
        ms_text_sync(&ppu, &t);
        int filled = 0;
        for (int i = 0; i < (int)(64 * 32); i++) if (t.map[i]) filled++;
        const double us_text = bench(&ppu, 120);

        ms_text_set_outline(&t, 1);
        ms_text_set_bold(&t, 1);
        ms_text_sync(&ppu, &t);
        const double us_fx = bench(&ppu, 120);

        snprintf(buf, sizeof buf, "backdrop %.0f us; %d cells shadowed %.0f us (+%.0f); outline+bold %.0f us (+%.0f)",
                 us_empty, filled, us_text, us_text - us_empty, us_fx, us_fx - us_empty);
        check("cost: a full 40x30 screen of shadowed text adds well under 1 ms per frame",
              filled == 1200 && (us_text - us_empty) < 1000.0, buf);
        snprintf(buf, sizeof buf, "plain %.2f%% of a 60 fps frame, outline+bold %.2f%%",
                 100.0 * (us_text - us_empty) / 16667.0, 100.0 * (us_fx - us_empty) / 16667.0);
        check("cost: the text pass stays under 6% of a 60 fps frame with outline+bold too",
              (us_fx - us_empty) < 1000.0, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
