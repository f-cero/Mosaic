/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_text.h: the bitmap text plane (PLAT-085, docs/62).
 *
 * The engine's answer to "put letters on the screen". A cart (or the host)
 * writes characters into a 40x30 character grid; the PPU composites that grid
 * as a third, two-bit tile plane over the game, in the sprite priority scale,
 * using the engine's own 8x8 font — so text can carry a HUD, a title, a menu,
 * a prompt or (later) the radial's labels without the cart owning a font or
 * spare sprites.
 *
 *   - 40 columns x 30 rows of 8x8 cells cover 320x240 exactly (QFA is 20x15).
 *   - The glyphs are 2bpp: index 1 is ink, index 2 is a 1-px drop shadow
 *     (the `shadow` variant of the font; default on, switch it off per plane
 *     with ms_text_set_shadow — for text on a flat backdrop).
 *   - Colour is a palette GROUP, not a colour: a cell carries slot 0..7 and
 *     the ink and shadow come from the background palette at
 *     pal_bg[slot*4 + 1] and pal_bg[slot*4 + 2]; index 0 is transparent. That
 *     is the SNES-era budget: eight 4-colour text slots share pal_bg, and the
 *     same slot number can be re-pointed per frame for a flash or a fade.
 *   - Priority: the text plane sits where sprites do (0 front .. 3 back), not
 *     where the tile layers do: it is always over every tile layer, and a
 *     sprite of the same priority draws on top of it. So HUD text at priority
 *     0 is behind a sprite at 0 and in front of a sprite at 1..3.
 *
 * The grid IS the PPU's map (SNES map entries): tile = glyph (+96 for the
 * shadow variant), bits 10..12 = slot. That keeps writing a character to one
 * array store and lets the plane cost only one extra scanline loop per frame.
 * The plane is off (costs nothing) until the first glyph is written.
 */
#ifndef MOSAIC_MS_TEXT_H
#define MOSAIC_MS_TEXT_H
#include <stdint.h>
#include "mosaic/ms_render.h"

#define MS_TEXT_COLS    40u     /* cells per row on 320x240                      */
#define MS_TEXT_ROWS    30u     /* rows on 320x240                               */
#define MS_TEXT_MAP_W   64u     /* the plane's map is a power-of-two sheet       */
#define MS_TEXT_MAP_H   32u
#define MS_TEXT_FIRST   32      /* first glyph: space                            */
#define MS_TEXT_LAST    127     /* last glyph                                    */
#define MS_TEXT_GLYPHS  96      /* MS_TEXT_LAST - MS_TEXT_FIRST + 1              */
#define MS_TEXT_SHADOW  1       /* the shadow font's tile offset (index 2 = shadow) */
#define MS_TEXT_SLOTS   8       /* 4-colour palette groups in pal_bg             */

typedef struct {
    uint16_t map[MS_TEXT_MAP_W * MS_TEXT_MAP_H]; /* cells: tile | slot<<10        */
    uint8_t  x, y;           /* cursor, in cells (0..39, 0..29)                  */
    uint8_t  slot;           /* palette group 0..7 for cells written next       */
    uint8_t  priority;       /* 0 front .. 3 back, in the sprite scale           */
    uint8_t  shadow;         /* 1: glyphs carry the drop shadow                  */
    uint8_t  enabled;        /* 1 once anything has been written; clear() = 0    */
} ms_text_t;

/* The font: MS_TEXT_GLYPHS tiles plain, then MS_TEXT_GLYPHS with shadow,
 * 16 bytes (2bpp 8x8) each. Built by tools/gen_font.py — see ms_font8x8.c. */
extern const uint8_t ms_font_tiles[MS_TEXT_GLYPHS * 2 * 16];

/* Empty plane, cursor home, slot 0, priority 0, shadow on, disabled. */
void ms_text_init(ms_text_t *t);
/* Blank every cell, cursor home, plane off (the PPU stops looking at it). */
void ms_text_clear(ms_text_t *t);

void ms_text_set_slot(ms_text_t *t, int slot);          /* 0..7                  */
void ms_text_set_priority(ms_text_t *t, int priority);  /* 0..3                  */
void ms_text_set_shadow(ms_text_t *t, int on);
void ms_text_cursor(ms_text_t *t, int col, int row);

/* Write one character at the cursor and advance. '\n' moves to column 0 of the
 * next row; '\r' to column 0. A character with no glyph is drawn as '?'. Past
 * the last column the cursor wraps to the next row; writing past the last row
 * is dropped (return 0). Returns 1 if the character was written. */
int  ms_text_putc(ms_text_t *t, int ch);
/* Write a string; returns the number of characters written. */
int  ms_text_puts(ms_text_t *t, const char *s);
/* Decimal (zero-padded to at least `digits`, sign counts in the width; digits
 * 0 = natural width) and uppercase hex. Return characters written. */
int  ms_text_num(ms_text_t *t, int32_t v, int digits);
int  ms_text_hex(ms_text_t *t, uint32_t v, int digits);

/* Attach the plane to a PPU: sets ppu->text's tiles/map/size and its first
 * enabled/priority. ms_game_load does this; a host using the PPU directly
 * (tools/text_demo.c) calls it once and ms_text_sync after changes. */
void ms_text_bind(ms_ppu_t *ppu, ms_text_t *t);
/* Copy the plane's enabled/priority/map to the PPU (ms_game_update calls it
 * every frame, after the VM has run). */
void ms_text_sync(ms_ppu_t *ppu, const ms_text_t *t);

#endif
