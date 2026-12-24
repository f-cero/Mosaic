/* SPDX-License-Identifier: Apache-2.0 */
/* ms_text acceptance test (PLAT-085, docs/62). The bitmap text plane: font
 * table, character grid, number formatting, the PPU plane and its priority,
 * and the VM seam (TXTCLR/TXTCUR/TXTCOL/TXTPUT/TXTNUM). */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_text.h"
#include "mosaic/ms_render.h"
#include "mosaic/ms_vm.h"
#include "mosaic/ms_game.h"

static int fails = 0;
static char buf[256];
static void check(const char *name, int ok, const char *detail)
{
    printf("  %-60s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

static uint16_t fb[MS_SCREEN_W * MS_SCREEN_H];

/* One pixel of a font tile: 0 empty, 1 ink, 2 shadow. */
static int font_px(int tile, int x, int y)
{
    const uint8_t *t = ms_font_tiles + (size_t)tile * 16;
    const uint8_t b = t[y * 2 + (x >> 2)];
    return (b >> ((x & 3) * 2)) & 3;
}

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

/* Read the string that sits at (col,row) (shadow off, one slot) until the first
 * blank cell. Returns length. */
static int read_cells(const ms_text_t *t, int col, int row, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < cap - 1 && col + i < (int)MS_TEXT_COLS; i++) {
        const uint16_t e = t->map[(unsigned)row * MS_TEXT_MAP_W + (unsigned)(col + i)];
        int tile = e & 0x3FF;
        if (tile == 0) break;
        if (tile >= MS_TEXT_GLYPHS) tile -= MS_TEXT_GLYPHS;
        out[n++] = (char)(tile + MS_TEXT_FIRST);
    }
    out[n] = 0;
    return n;
}

int main(void)
{
    printf("ms_text (PLAT-085)\n");

    /* 1. the font table ------------------------------------------------------- */
    {
        int ink = 0, shadow = 0;
        for (int i = 0; i < 96 * 2 * 16; i++) if (ms_font_tiles[i]) ink++;
        int space_empty = 1;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) if (font_px(0, x, y)) space_empty = 0;
        int shadow_ok = 1, shadow_px = 0, glyphs = 0;
        for (int g = 1; g < 96; g++) {
            int has = 0;
            for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
                const int a = font_px(g, x, y), b = font_px(MS_TEXT_GLYPHS + g, x, y);
                if (a) has = 1;
                if ((a == 1) != (b == 1)) shadow_ok = 0;              /* same ink pixels */
                if (b == 2) {
                    shadow_px++;
                    if (!(x > 0 && y > 0 && font_px(g, x - 1, y - 1) == 1 && a == 0)) shadow_ok = 0;
                }
            }
            if (has) glyphs++;
        }
        snprintf(buf, sizeof buf, "%d non-zero bytes, %d/94 printable glyphs have ink, space empty %d", ink, glyphs, space_empty);
        check("192 font tiles: every printable glyph 33..126 has ink, space is blank",
              ink > 2000 && glyphs == 94 && space_empty, buf);
        snprintf(buf, sizeof buf, "%d shadow pixels, pattern matches %d", shadow_px, shadow_ok);
        check("shadow font: index 2 where the glyph is empty and the up-left pixel is ink",
              shadow_ok && shadow_px > 200, buf);
        (void)shadow;
    }

    /* 2. the grid ---------------------------------------------------------------- */
    {
        ms_text_t t; ms_text_init(&t);
        snprintf(buf, sizeof buf, "x %d y %d slot %d prio %d shadow %d enabled %d", t.x, t.y, t.slot, t.priority, t.shadow, t.enabled);
        check("init: cursor home, slot 0, priority 0, shadow on, plane off",
              t.x == 0 && t.y == 0 && t.slot == 0 && t.priority == 0 && t.shadow == 1 && t.enabled == 0, buf);

        ms_text_puts(&t, "A");
        const uint16_t e0 = t.map[0];
        ms_text_set_shadow(&t, 0);
        ms_text_puts(&t, "B");
        const uint16_t e1 = t.map[1];
        snprintf(buf, sizeof buf, "[0]=%u (want %d: 'A' 33 + shadow 96), [1]=%u (want 34), x=%d", e0, 33 + 96, e1, t.x);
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

        /* wrap at 40 columns: "AB" at (38,0) wraps after two more */
        ms_text_init(&t);
        ms_text_cursor(&t, 38, 0);
        const int w = ms_text_puts(&t, "ABCD");
        read_cells(&t, 38, 0, a, sizeof a);
        read_cells(&t, 0, 1, b, sizeof b);
        snprintf(buf, sizeof buf, "wrote %d, row0[38] '%s', row1[0] '%s', cursor (%d,%d)", w, a, b, t.x, t.y);
        check("the cursor wraps from column 39 to column 0 of the next row",
              w == 4 && !strcmp(a, "AB") && !strcmp(b, "CD") && t.x == 2 && t.y == 1, buf);

        /* past the last row: dropped */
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
        ms_text_putc(&t, 1);                            /* no glyph */
        snprintf(buf, sizeof buf, "tile %u (want '?' = 63-32+96 = 127)", (unsigned)(t.map[0] & 0x3FF));
        check("a character with no glyph is drawn as '?'",
              (t.map[0] & 0x3FF) == (unsigned)('?' - 32 + 96), buf);

        ms_text_init(&t);
        ms_text_set_slot(&t, 5);
        ms_text_puts(&t, "A");
        ms_text_set_priority(&t, 9);
        const int pc = t.priority;
        ms_text_set_priority(&t, -3);
        const int p0 = t.priority;
        snprintf(buf, sizeof buf, "entry %#06x (bits 10..12 = %u), priority clamp %d then %d", t.map[0], (t.map[0] >> 10) & 7, pc, p0);
        check("slot 5 tags bits 10..12 of the cell; priority clamps to 0..3",
              ((t.map[0] >> 10) & 7) == 5 && pc == 3 && p0 == 0, buf);
    }

    /* 3. numbers ------------------------------------------------------------------ */
    {
        ms_text_t t; ms_text_init(&t); ms_text_set_shadow(&t, 0);
        char s[24];
        ms_text_num(&t, 1234, 4); read_cells(&t, 0, 0, s, sizeof s);
        const int d0 = t.x;
        ms_text_num(&t, 42, 0);  read_cells(&t, d0, 0, s + 4, sizeof s - 4);
        const int d1 = t.x;
        ms_text_num(&t, -7, 5);  read_cells(&t, d1, 0, s + 6, sizeof s - 6);
        snprintf(buf, sizeof buf, "'%s'", s);
        check("num: 1234 -> '1234', 42 -> '42', -7 in 5 columns -> '-0007'", !strcmp(s, "123442-0007"), buf);

        ms_text_clear(&t);
        ms_text_num(&t, 0, 0); read_cells(&t, 0, 0, s, sizeof s);
        const int z = t.x;
        ms_text_num(&t, 1234, 8); read_cells(&t, z, 0, s + 1, sizeof s - 1);
        snprintf(buf, sizeof buf, "'%s'", s);
        check("num: 0 prints '0'; 1234 in 8 columns -> '00001234'", !strcmp(s, "000001234"), buf);

        ms_text_clear(&t);
        ms_text_hex(&t, 0xBEEF, 4); read_cells(&t, 0, 0, s, sizeof s);
        const int h0 = t.x;
        ms_text_hex(&t, 0x5, 4); read_cells(&t, h0, 0, s + 4, sizeof s - 4);
        const int h1 = t.x;
        ms_text_hex(&t, 0xABCDEF, 0); read_cells(&t, h1, 0, s + 8, sizeof s - 8);
        snprintf(buf, sizeof buf, "'%s'", s);
        check("hex: BEEF, 0005, ABCDEF (uppercase, zero padded)", !strcmp(s, "BEEF0005ABCDEF"), buf);
    }

    /* 4. the plane on the PPU -------------------------------------------------------- */
    {
        ms_ppu_t ppu; ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        ppu.fx.backdrop = col(2, 2, 6);
        ppu.pal_bg[1] = col(31, 31, 31);    /* slot 0 ink     */
        ppu.pal_bg[2] = col(31, 0, 0);      /* slot 0 shadow  */
        ppu.pal_bg[5] = col(0, 31, 0);      /* slot 1 ink     */
        ppu.pal_bg[6] = col(0, 0, 31);      /* slot 1 shadow  */

        ms_text_t t; ms_text_init(&t);
        ms_text_set_shadow(&t, 0);
        ms_text_bind(&ppu, &t);
        const int off_before = ppu.text.enabled;
        ms_text_puts(&t, "A");
        ms_text_sync(&ppu, &t);
        snprintf(buf, sizeof buf, "bound disabled %d, after one glyph %d", off_before, ppu.text.enabled);
        check("the plane is bound off and turns on with the first glyph", off_before == 0 && ppu.text.enabled == 1, buf);

        ms_ppu_render(&ppu, fb);
        int match = 0, ink = 0, bad = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int want = font_px('A' - 32, x, y) == 1 ? 1 : 0;
            const uint16_t got = fb[y * MS_SCREEN_W + x];
            const uint16_t exp = want ? col(31, 31, 31) : col(2, 2, 6);
            if (got == exp) match++; else bad++;
            if (want) ink++;
        }
        snprintf(buf, sizeof buf, "%d/64 pixels as the glyph says, %d ink pixels drawn, %d off", match, ink, bad);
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
            const int v = font_px('B' - 32 + MS_TEXT_GLYPHS, x, y);
            const uint16_t got = fb[y * MS_SCREEN_W + 16 + x];
            const uint16_t exp = v == 1 ? col(0, 31, 0) : v == 2 ? col(0, 0, 31) : col(2, 2, 6);
            if (got == exp) m2++; else 0;
            if (v == 2) sh++; if (v == 1) ink2++;
        }
        /* the old 'A' cell is blank now */
        const int cleared = fb[0] == col(2, 2, 6) && fb[7] == col(2, 2, 6);
        snprintf(buf, sizeof buf, "%d/64 pixels (ink %d in slot 1, shadow %d in slot 1), old cell blank %d", m2, ink2, sh, cleared);
        check("slot 1 recolours ink and shadow; the shadow glyph draws index 2 pixels",
              m2 == 64 && ink2 > 8 && sh > 8 && cleared, buf);

        /* priority against a tile layer: the text is always over every tile layer */
        static uint8_t bgtile[32], bgtiles[16 * 32];
        memset(bgtile, 0x11, sizeof bgtile);          /* 4bpp: index 1 everywhere */
        static const uint16_t bgmap[1] = { (uint16_t)(2 << 10) };   /* palette slot 2 */
        ppu.pal_bg[2 * 16 + 1] = col(6, 20, 6);
        ppu.bg[0].tiles = bgtiles; memset(bgtiles, 0, sizeof bgtiles);
        memcpy(bgtiles, bgtile, 32);
        ppu.bg[0].map = bgmap; ppu.bg[0].bpp = 4; ppu.bg[0].map_w = 1; ppu.bg[0].map_h = 1;
        ppu.bg[0].enabled = 1; ppu.bg[0].priority = 0;
        ms_text_set_priority(&t, 3);
        ms_text_sync(&ppu, &t);
        ms_ppu_render(&ppu, fb);
        int over = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            if (font_px('B' - 32 + MS_TEXT_GLYPHS, x, y) == 1 && fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) over++;
        const uint16_t bgpix = fb[100 * MS_SCREEN_W + 100];
        snprintf(buf, sizeof buf, "%d ink pixels still over the tile layer, bg pixel %#06x (want %#06x)", over, bgpix, col(6, 20, 6));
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
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            if (font_px('B' - 32 + MS_TEXT_GLYPHS, x, y) == 1) {
                if (fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) ink_cell++;
                if (fb[y * MS_SCREEN_W + 16 + x] == col(31, 31, 0)) spr_cell++;
            }
        }
        snprintf(buf, sizeof buf, "text p0 / sprite p0: %d ink vs %d sprite pixels", ink_cell, spr_cell);
        check("a sprite of the same priority draws over the text", spr_cell == ink2 && ink_cell == 0, buf);

        ppu.oam[0].priority = 1;
        ms_ppu_render(&ppu, fb);
        ink_cell = spr_cell = 0;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            if (font_px('B' - 32 + MS_TEXT_GLYPHS, x, y) == 1) {
                if (fb[y * MS_SCREEN_W + 16 + x] == col(0, 31, 0)) ink_cell++;
                if (fb[y * MS_SCREEN_W + 16 + x] == col(31, 31, 0)) spr_cell++;
            }
        }
        snprintf(buf, sizeof buf, "text p0 / sprite p1: %d ink vs %d sprite pixels", ink_cell, spr_cell);
        check("text at priority 0 draws over a sprite at priority 1", ink_cell == ink2 && spr_cell == 0, buf);

        ms_text_clear(&t);
        ms_text_sync(&ppu, &t);
        ppu.oam_count = 0;
        ms_ppu_render(&ppu, fb);
        snprintf(buf, sizeof buf, "cleared cell pixel %#06x (want backdrop %#06x)", fb[0], col(2, 2, 6));
        check("a cleared plane leaves the backdrop", fb[0] == col(2, 2, 6) && fb[5 * MS_SCREEN_W + 5] == col(2, 2, 6), buf);
    }

    /* 5. the VM seam: a cart writes text with the TXT* opcodes -------------------- */
    {
        static ms_game_t gm;
        memset(&gm, 0, sizeof gm);
        ms_text_init(&gm.text);

        uint8_t img[32 + 64 + 32];
        memset(img, 0, sizeof img);
        size_t n = 0;
        uint8_t *c = img + 32;
        #define OP(op, a, b, cc) do { c[n] = (uint8_t)(op); c[n+1] = (uint8_t)(a); c[n+2] = (uint8_t)(b); c[n+3] = (uint8_t)(cc); n += 4; } while (0)
        #define LDI(reg, v) do { c[n] = MSOP_LDI32; c[n+1] = (uint8_t)(reg); \
            c[n+2] = (uint8_t)((uint32_t)(v)); c[n+3] = (uint8_t)((uint32_t)(v) >> 8); \
            c[n+4] = (uint8_t)((uint32_t)(v) >> 16); c[n+5] = (uint8_t)((uint32_t)(v) >> 24); n += 6; } while (0)
        LDI(1, 4 << 16); LDI(2, 1 << 16);
        OP(MSOP_TXTCUR, 1, 2, 0);                     /* cursor (4,1) */
        OP(MSOP_TXTCOL, 0, 2, 0);                     /* slot 2 */
        {
            const char *s = "HI\nOK";
            const size_t at = n;
            c[n++] = MSOP_TXTPUT; c[n++] = (uint8_t)strlen(s);
            memcpy(c + n, s, strlen(s)); n += strlen(s);
            while ((n - at) & 3u) c[n++] = 0;
        }
        LDI(3, 1234 << 16);
        OP(MSOP_TXTNUM, 3, 4, 0);                     /* digits 4 */
        OP(MSOP_RET, 0, 0, 0);
        #undef OP
        #undef LDI
        if (n & 1u) n++;
        ms_wr32(img, MS_PROG_MAGIC); ms_wr32(img + 4, 1);
        ms_wr32(img + 8, (uint32_t)n); ms_wr32(img + 12, (uint32_t)(32 + n));
        ms_wr16(img + 16, 1);
        ms_wr16(img + 32 + n + 0, 0xFFFF);            /* start_pc: none */
        ms_wr16(img + 32 + n + 2, 0);                 /* update_pc: 0   */
        memcpy(img + 32 + n + 16, "txt", 3);

        ms_program_t pr; ms_vm_t vm;
        const int arc = ms_program_parse(&pr, img, sizeof img);
        ms_vm_init(&vm, &pr, &gm);
        ms_input_t in; memset(&in, 0, sizeof in);
        ms_vm_update(&vm, &in);

        const uint16_t slot2 = (uint16_t)(2 << 10);
        const uint16_t h = gm.text.map[1u * MS_TEXT_MAP_W + 4u], i = gm.text.map[1u * MS_TEXT_MAP_W + 5u];
        const uint16_t o = gm.text.map[2u * MS_TEXT_MAP_W + 0u], k = gm.text.map[2u * MS_TEXT_MAP_W + 1u];
        const uint16_t d1 = gm.text.map[2u * MS_TEXT_MAP_W + 2u], d4 = gm.text.map[2u * MS_TEXT_MAP_W + 5u];
        snprintf(buf, sizeof buf, "parse %d err %d: H=%#06x I=%#06x | row2 O=%#06x K=%#06x 1=%#06x 4=%#06x",
                 arc, vm.error, h, i, o, k, d1, d4);
        check("TXTCUR/TXTCOL/TXTPUT/TXTNUM: 'HI', newline to column 0, 'OK', then 1234 padded to 6",
              arc == 0 && !vm.error &&
              h == (uint16_t)(('H' - 32 + 96) | slot2) && i == (uint16_t)(('I' - 32 + 96) | slot2) &&
              o == (uint16_t)(('O' - 32 + 96) | slot2) && k == (uint16_t)(('K' - 32 + 96) | slot2) &&
              d1 == (uint16_t)(('1' - 32 + 96) | slot2) && d4 == (uint16_t)(('4' - 32 + 96) | slot2) &&
              gm.text.map[2u * MS_TEXT_MAP_W + 6u] == 0, buf);

        /* a second program clears the plane */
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
        snprintf(buf, sizeof buf, "parse %d: enabled %d, cell %u, slot still %d", b2, gm.text.enabled, gm.text.map[1u * MS_TEXT_MAP_W + 4u], gm.text.slot);
        check("TXTCLR blanks the plane and turns it off; the slot setting survives",
              b2 == 0 && gm.text.enabled == 0 && gm.text.map[1u * MS_TEXT_MAP_W + 4u] == 0 && gm.text.slot == 2, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
