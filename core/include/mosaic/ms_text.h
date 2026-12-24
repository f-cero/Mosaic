/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_text.h: the bitmap text plane (PLAT-085 + PLAT-086, docs/62,
 * docs/63).
 *
 * A cart (or the host) writes characters into a 40x30 grid of 8x8 cells; the
 * PPU composites that grid as a text plane over the game, in the sprite
 * priority scale. Nothing is a sprite: text costs zero OAM entries and has no
 * 128-sprite ceiling.
 *
 *   - The grid IS the plane's map: 64x32 entries (power-of-two, wraps like a
 *     tile layer) of tile | slot << 13. Tile 0 is blank, so a cleared grid
 *     draws nothing and clear() is a memset. 4 KiB of RAM for the whole plane.
 *   - A font is an FNT1 blob (ms_font.h) with one or more faces (sizes). The
 *     engine font has 8/16/24/32 px faces; a cart can ship its own via the
 *     manifest's `font=` key. `ms_text_set_px` picks the face nearest a pixel
 *     height. A glyph is w_cells x ht_cells tiles; its width IS its advance,
 *     so proportional fonts are just glyphs with different widths.
 *   - Colour is a palette GROUP: a cell carries slot 0..7 and the ink, shadow
 *     and outline come from pal_bg[slot*4 + 1], +2 and +3. Index 0 is
 *     transparent. Eight 4-colour text slots share pal_bg, re-pointable per
 *     frame for a flash or fade.
 *   - Effects (docs/63): drop shadow (font variant, index 2), outline (1-px
 *     ring around ink, index 3, computed at draw time), bold (1-px double
 *     strike), wave (per-scanline sine x shift) and scroll (pixel offset).
 *   - Priority is the sprite scale (0 front .. 3 back): the plane is always
 *     over every tile layer, and a sprite of the same priority draws on top.
 *
 * Cost: the plane is off until the first glyph is written; when on, the
 * scanline pass skips empty cells eight pixels at a time (docs/63 has the
 * measured numbers).
 */
#ifndef MOSAIC_MS_TEXT_H
#define MOSAIC_MS_TEXT_H
#include <stdint.h>
#include "mosaic/ms_render.h"
#include "mosaic/ms_font.h"

#define MS_TEXT_COLS     40u    /* cells per row on 320x240                      */
#define MS_TEXT_ROWS     30u    /* rows on 320x240                               */
#define MS_TEXT_MAP_W    MS_TEXT_PLANE_W   /* the plane's map (power of two: it wraps) */
#define MS_TEXT_MAP_H    MS_TEXT_PLANE_H
#define MS_TEXT_SLOTS    8u     /* 4-colour palette groups in pal_bg             */
#define MS_TEXT_TILE_MASK 0x1FFFu   /* bits 0..12 = tile index (ms_font.h)       */
#define MS_TEXT_SLOT_SHIFT 13u      /* bits 13..15 = palette group               */

typedef struct {
    uint16_t map[MS_TEXT_MAP_W * MS_TEXT_MAP_H]; /* cells: tile | slot << 13      */
    int16_t  scroll_x, scroll_y; /* pixel offset (marquee)                        */
    uint16_t wave_phase;         /* 8.8 turns, advanced by ms_text_tick           */
    const ms_font_t *font;       /* NULL = ms_font_builtin                        */
    uint8_t  x, y;               /* cursor, in 8-px cells                         */
    uint8_t  slot;               /* palette group 0..7 for cells written next     */
    uint8_t  priority;           /* 0 front .. 3 back                             */
    uint8_t  face;               /* face index in the font (size)                 */
    uint8_t  shadow;             /* 1: drop shadow glyphs (if the face has them)  */
    uint8_t  bold;               /* 1: 1-px double strike                         */
    uint8_t  outline;            /* 1: 1-px ring around ink (slot colour index 3) */
    uint8_t  wave_amp;           /* 0..15 px; 0 = off                             */
    uint8_t  wave_shift;         /* 3..7: wavelength = 1 << shift pixels          */
    uint8_t  wave_speed;         /* 8.8 turns per ms_text_tick                    */
    uint8_t  enabled;            /* 1 once anything has been written; clear() = 0 */
} ms_text_t;

/* Empty plane, cursor home, slot 0, priority 0, face 0, shadow on, 8-px
 * glyphs, engine font, disabled. */
void ms_text_init(ms_text_t *t);
/* Blank every cell, cursor home, plane off (the PPU stops looking at it). */
void ms_text_clear(ms_text_t *t);

/* Use a font (NULL = the engine font). The face is clamped to the font. */
void ms_text_set_font(ms_text_t *t, const ms_font_t *font);
void ms_text_set_face(ms_text_t *t, int face);          /* index in the font     */
void ms_text_set_px(ms_text_t *t, int px);              /* face nearest px       */
void ms_text_set_scale(ms_text_t *t, int scale);        /* px = 8 * scale        */
void ms_text_set_slot(ms_text_t *t, int slot);          /* 0..7                  */
void ms_text_set_priority(ms_text_t *t, int priority);  /* 0..3                  */
void ms_text_set_shadow(ms_text_t *t, int on);
void ms_text_set_bold(ms_text_t *t, int on);
void ms_text_set_outline(ms_text_t *t, int on);
/* Wave: amp px (0..15, 0 = off), period in pixels (snapped to 8..128),
 * speed in 8.8 turns per tick (ms_text_tick). */
void ms_text_set_wave(ms_text_t *t, int amp, int period_px, int speed);
void ms_text_set_scroll(ms_text_t *t, int x, int y);
/* Advance the animation by one frame (wave phase). ms_game_update calls it. */
void ms_text_tick(ms_text_t *t);

void ms_text_cursor(ms_text_t *t, int col, int row);

/* Write one character at the cursor and advance by its width. '\n' moves to
 * column 0 of the next line (y += the face's height); the cursor wraps when
 * the glyph does not fit in the remaining columns. A character with no glyph
 * is drawn as '?' if the font has one. Writing past the last row is dropped
 * (return 0). Returns 1 if the character was written. */
int  ms_text_putc(ms_text_t *t, int ch);
/* Write a string; returns the number of characters written. */
int  ms_text_puts(ms_text_t *t, const char *s);
/* Decimal (zero-padded to at least `digits`, sign counts in the width; digits
 * 0 = natural width) and uppercase hex. Return characters written. */
int  ms_text_num(ms_text_t *t, int32_t v, int digits);
int  ms_text_hex(ms_text_t *t, uint32_t v, int digits);

/* Attach the plane to a PPU: copies the font's tiles, the map and the plane's
 * state. ms_game_load does this; a host using the PPU directly (text_demo)
 * calls it once and ms_text_sync after changes. */
void ms_text_bind(ms_ppu_t *ppu, ms_text_t *t);
/* Copy the plane's state to the PPU (ms_game_update calls it every frame,
 * after the VM has run). */
void ms_text_sync(ms_ppu_t *ppu, const ms_text_t *t);

/* PLAT-063 labels: the PPU's second text plane (ppu->text_top, ms_render.h).
 * It composites AFTER the sprites at priority 0 — it wins ties and sits on
 * top of everything — and the radial's labels live there so the ring never
 * touches the cart's own plane. Bound off; costs nothing while disabled. */
void ms_text_bind_overlay(ms_ppu_t *ppu, ms_text_t *t);
void ms_text_sync_overlay(ms_ppu_t *ppu, const ms_text_t *t);

#endif
