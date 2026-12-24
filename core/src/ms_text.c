/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_text.c: the bitmap text plane (PLAT-085). See ms_text.h. */
#include "mosaic/ms_text.h"
#include <string.h>

void ms_text_init(ms_text_t *t)
{
    if (!t) return;
    memset(t, 0, sizeof *t);
    t->shadow = 1;
}

void ms_text_clear(ms_text_t *t)
{
    if (!t) return;
    memset(t->map, 0, sizeof t->map);     /* tile 0 = space = all-transparent */
    t->x = 0;
    t->y = 0;
    t->enabled = 0;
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

void ms_text_set_shadow(ms_text_t *t, int on)
{
    if (t) t->shadow = on ? 1 : 0;
}

void ms_text_cursor(ms_text_t *t, int col, int row)
{
    if (!t) return;
    t->x = (uint8_t)(col < 0 ? 0 : col >= (int)MS_TEXT_COLS ? MS_TEXT_COLS - 1 : col);
    t->y = (uint8_t)(row < 0 ? 0 : row >= (int)MS_TEXT_ROWS ? MS_TEXT_ROWS - 1 : row);
}

int ms_text_putc(ms_text_t *t, int ch)
{
    if (!t) return 0;
    if (ch == '\n') {
        t->x = 0;
        if (t->y + 1u < MS_TEXT_ROWS) t->y++;
        return 1;
    }
    if (ch == '\r') { t->x = 0; return 1; }
    if (ch < MS_TEXT_FIRST || ch > MS_TEXT_LAST) ch = '?';
    if (t->x >= MS_TEXT_COLS || t->y >= MS_TEXT_ROWS) return 0;
    uint16_t e = (uint16_t)(ch - MS_TEXT_FIRST);
    if (t->shadow) e = (uint16_t)(e + MS_TEXT_GLYPHS);
    e = (uint16_t)(e | ((uint16_t)(t->slot & (MS_TEXT_SLOTS - 1)) << 10));
    t->map[(unsigned)t->y * MS_TEXT_MAP_W + t->x] = e;
    t->enabled = 1;
    if (++t->x >= MS_TEXT_COLS) {
        t->x = 0;
        if (t->y + 1u < MS_TEXT_ROWS) t->y++;
        else t->x = (uint8_t)MS_TEXT_COLS;   /* past the last cell: later writes drop */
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

void ms_text_bind(ms_ppu_t *ppu, ms_text_t *t)
{
    if (!ppu || !t) return;
    ms_bg_t *b = &ppu->text;
    b->tiles = ms_font_tiles;
    b->map = t->map;
    b->bpp = 2;
    b->map_w = (uint8_t)MS_TEXT_MAP_W;
    b->map_h = (uint8_t)MS_TEXT_MAP_H;
    b->scroll_x = 0;
    b->scroll_y = 0;
    b->priority = t->priority;
    b->enabled = t->enabled;
    b->mosaic = 0;
    b->pal_slot = 0;
    b->line_scroll_x = NULL;
    b->line_scroll_y = NULL;
}

void ms_text_sync(ms_ppu_t *ppu, const ms_text_t *t)
{
    if (!ppu || !t) return;
    ppu->text.enabled = t->enabled;
    ppu->text.priority = t->priority;
    ppu->text.map = t->map;
    ppu->text.tiles = ms_font_tiles;
}
