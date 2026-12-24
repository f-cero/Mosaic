/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_text.c: the bitmap text plane (PLAT-085, PLAT-086). */
#include "mosaic/ms_text.h"
#include <string.h>

static const ms_font_t *text_font(const ms_text_t *t)
{
    return (t && t->font) ? t->font : &ms_font_builtin;
}

void ms_text_init(ms_text_t *t)
{
    if (!t) return;
    memset(t, 0, sizeof *t);
    t->shadow = 1;
    t->font = &ms_font_builtin;
    t->wave_shift = 5;                 /* 32-px wavelength until told otherwise */
}

void ms_text_clear(ms_text_t *t)
{
    if (!t) return;
    memset(t->map, 0, sizeof t->map);  /* tile 0 = blank                     */
    t->x = 0;
    t->y = 0;
    t->enabled = 0;
}

void ms_text_set_font(ms_text_t *t, const ms_font_t *font)
{
    if (!t) return;
    if (!font || !font->blob) font = &ms_font_builtin;
    t->font = font;
    if ((int)t->face >= ms_font_nfaces(font)) t->face = 0;
}

void ms_text_set_face(ms_text_t *t, int face)
{
    if (!t) return;
    const int nf = ms_font_nfaces(text_font(t));
    if (nf < 1) return;
    t->face = (uint8_t)(face < 0 ? 0 : face >= nf ? nf - 1 : face);
}

void ms_text_set_px(ms_text_t *t, int px)
{
    if (!t) return;
    t->face = (uint8_t)ms_font_face_for_px(text_font(t), px);
}

void ms_text_set_scale(ms_text_t *t, int scale)
{
    if (!t) return;
    if (scale < 1) scale = 1;
    ms_text_set_px(t, 8 * scale);
}

void ms_text_set_slot(ms_text_t *t, int slot)
{
    if (t) t->slot = (uint8_t)(slot & (MS_TEXT_SLOTS - 1));
}

void ms_text_set_priority(ms_text_t *t, int priority)
{
    if (!t) return;
    t->priority = (uint8_t)(priority < 0 ? 0 : priority > 3 ? 3 : priority);
}

void ms_text_set_shadow(ms_text_t *t, int on)  { if (t) t->shadow  = on ? 1 : 0; }
void ms_text_set_bold(ms_text_t *t, int on)    { if (t) t->bold    = on ? 1 : 0; }
void ms_text_set_outline(ms_text_t *t, int on) { if (t) t->outline = on ? 1 : 0; }

void ms_text_set_wave(ms_text_t *t, int amp, int period_px, int speed)
{
    if (!t) return;
    t->wave_amp = (uint8_t)(amp < 0 ? 0 : amp > 15 ? 15 : amp);
    unsigned shift = 3;                        /* 8 px .. 128 px, a power of two */
    while (shift < 7 && (1u << shift) < (unsigned)(period_px < 8 ? 8 : period_px)) shift++;
    t->wave_shift = (uint8_t)shift;
    t->wave_speed = (uint8_t)(speed < 0 ? 0 : speed > 255 ? 255 : speed);
}

void ms_text_set_scroll(ms_text_t *t, int x, int y)
{
    if (!t) return;
    t->scroll_x = (int16_t)x;
    t->scroll_y = (int16_t)y;
}

void ms_text_tick(ms_text_t *t)
{
    if (t) t->wave_phase = (uint16_t)(t->wave_phase + t->wave_speed);
}

void ms_text_cursor(ms_text_t *t, int col, int row)
{
    if (!t) return;
    t->x = (uint8_t)(col < 0 ? 0 : col >= (int)MS_TEXT_COLS ? MS_TEXT_COLS - 1 : col);
    t->y = (uint8_t)(row < 0 ? 0 : row >= (int)MS_TEXT_ROWS ? MS_TEXT_ROWS - 1 : row);
}

/* Glyph metrics for the current face: width in cells, tiles per glyph height,
 * first tile. Falls back to '?' when the font has no glyph for ch. */
static int glyph_of(const ms_text_t *t, int ch, int *w, int *ht, int *tile)
{
    const ms_font_t *f = text_font(t);
    const int face = (int)t->face < ms_font_nfaces(f) ? (int)t->face : 0;
    *ht = ms_font_ht_cells(f, face);
    if (*ht < 1) return -1;
    if (ms_font_glyph(f, face, t->shadow, ch, w, tile) == 0) return 0;
    if (ch == '?') return -1;
    return ms_font_glyph(f, face, t->shadow, '?', w, tile);
}

int ms_text_putc(ms_text_t *t, int ch)
{
    if (!t) return 0;
    if (ch == '\n' || ch == '\r') {
        const ms_font_t *f = text_font(t);
        int ht = ms_font_ht_cells(f, (int)t->face < ms_font_nfaces(f) ? (int)t->face : 0);
        if (ht < 1) ht = 1;
        t->x = 0;
        if (ch == '\n') t->y = (uint8_t)(t->y + ht <= MS_TEXT_ROWS ? t->y + ht : MS_TEXT_ROWS);
        return 1;
    }
    int w, ht, tile;
    if (glyph_of(t, ch, &w, &ht, &tile) != 0) return 0;
    if (t->x + w > (int)MS_TEXT_COLS) {       /* does not fit: next line         */
        t->x = 0;
        t->y = (uint8_t)(t->y + ht <= MS_TEXT_ROWS ? t->y + ht : MS_TEXT_ROWS);
    }
    if (t->y + ht > (int)MS_TEXT_ROWS) { t->x = (uint8_t)MS_TEXT_COLS; return 0; }
    const uint16_t tag = (uint16_t)((t->slot & 7u) << MS_TEXT_SLOT_SHIFT);
    for (int row = 0; row < ht; row++)
        for (int col = 0; col < w; col++)
            t->map[(unsigned)(t->y + row) * MS_TEXT_MAP_W + (unsigned)(t->x + col)] =
                (uint16_t)((tile + row * w + col) | tag);
    t->enabled = 1;
    t->x = (uint8_t)(t->x + w);
    if (t->x >= MS_TEXT_COLS) {
        t->x = 0;
        t->y = (uint8_t)(t->y + ht <= MS_TEXT_ROWS ? t->y + ht : MS_TEXT_ROWS);
        if (t->y >= MS_TEXT_ROWS) t->x = (uint8_t)MS_TEXT_COLS;   /* full           */
    }
    return 1;
}

int ms_text_puts(ms_text_t *t, const char *s)
{
    if (!t || !s) return 0;
    int n = 0;
    while (*s) {
        if (ms_text_putc(t, (unsigned char)*s++)) n++;
        else return n;            /* past the last cell: the rest is dropped */
    }
    return n;
}

int ms_text_num(ms_text_t *t, int32_t v, int digits)
{
    if (!t) return 0;
    char tmp[12];
    int k = 0;
    int64_t a = v;
    const int neg = a < 0;
    if (neg) a = -a;
    do { tmp[k++] = (char)('0' + (int)(a % 10)); a /= 10; } while (a && k < 11);
    if (digits > 10) digits = 10;
    int total = k + (neg ? 1 : 0);
    while (digits > 0 && total < digits && k < 11) { tmp[k++] = '0'; total++; }
    char out[14];
    int m = 0;
    if (neg) out[m++] = '-';
    while (k > 0) out[m++] = tmp[--k];
    out[m] = 0;
    return ms_text_puts(t, out);
}

int ms_text_hex(ms_text_t *t, uint32_t v, int digits)
{
    static const char hex[] = "0123456789ABCDEF";
    if (!t) return 0;
    char tmp[10];
    int k = 0;
    do { tmp[k++] = hex[v & 15u]; v >>= 4; } while (v && k < 8);
    if (digits > 8) digits = 8;
    const int width = digits;
    while (k < width) tmp[k++] = '0';
    char out[10];
    int m = 0;
    while (k > 0) out[m++] = tmp[--k];
    out[m] = 0;
    return ms_text_puts(t, out);
}

static void plane_sync(ms_text_plane_t *p, const ms_text_t *t)
{
    const ms_font_t *f = text_font(t);
    p->tiles = ms_font_tile_base(f);
    p->map = t->map;
    p->enabled = t->enabled;
    p->priority = t->priority;
    p->outline = t->outline;
    p->bold = t->bold;
    p->scroll_x = t->scroll_x;
    p->scroll_y = t->scroll_y;
    p->wave_amp = t->wave_amp;
    p->wave_shift = t->wave_shift;
    p->wave_phase = t->wave_phase;
}

void ms_text_sync(ms_ppu_t *ppu, const ms_text_t *t)
{
    if (ppu && t) plane_sync(&ppu->text, t);
}

void ms_text_bind(ms_ppu_t *ppu, ms_text_t *t)
{
    if (!ppu || !t) return;
    memset(&ppu->text, 0, sizeof ppu->text);
    ppu->text.wave_shift = 5;
    ms_text_sync(ppu, t);
}

/* PLAT-063 labels: the overlay plane (ppu->text_top), composited after the
 * sprites so the ring's labels sit over its icons and over the game. */
void ms_text_sync_overlay(ms_ppu_t *ppu, const ms_text_t *t)
{
    if (ppu && t) plane_sync(&ppu->text_top, t);
}

void ms_text_bind_overlay(ms_ppu_t *ppu, ms_text_t *t)
{
    if (!ppu || !t) return;
    memset(&ppu->text_top, 0, sizeof ppu->text_top);
    ppu->text_top.wave_shift = 5;
    ms_text_sync_overlay(ppu, t);
}
