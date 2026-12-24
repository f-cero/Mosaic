/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_radial.c: the encoder-driven radial. See ms_radial.h. */
#include "mosaic/ms_radial.h"
#include "mosaic/ms_game.h"
#include <string.h>

void ms_radial_defaults(ms_radial_cfg_t *c)
{
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->hipal = 1;
    c->detents = MS_RADIAL_DETENTS_DEFAULT;
    c->idle_frames = MS_RADIAL_IDLE_DEFAULT;
    c->cx = -1; c->cy = -1;
    c->radius = 56;
}

/* A non-negative or negative decimal integer, no sign but '-', no junk. */
static int take_int(const char **pp, int *out)
{
    const char *p = *pp;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p < '0' || *p > '9') return -1;
    int v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        if (v > 1000000) return -1;
        p++;
    }
    *out = neg ? -v : v;
    *pp = p;
    return 0;
}

int ms_radial_cfg_parse(ms_radial_cfg_t *c, const char *record)
{
    if (!c || !record) return -1;
    ms_radial_cfg_t t;
    ms_radial_defaults(&t);
    int have_frames = 0;
    const char *p = record;
    for (;;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *e = p;
        while (*e && *e != ' ' && *e != '\t') e++;
        const char *eq = memchr(p, '=', (size_t)(e - p));
        if (!eq || eq == p) return -1;
        const size_t klen = (size_t)(eq - p);
        const char *v = eq + 1;
        int iv = 0;
        if (klen == 6 && !memcmp(p, "frames", 6)) {
            int n = 0;
            for (;;) {
                if (take_int(&v, &iv) != 0 || iv < 0 || iv > 255 || n >= MS_RADIAL_MAX) return -1;
                t.frames[n++] = (uint8_t)iv;
                if (v < e && *v == ',') { v++; continue; }
                break;
            }
            if (v != e || n == 0) return -1;
            t.n = (uint8_t)n;
            have_frames = 1;
        } else if (klen == 6 && !memcmp(p, "labels", 6)) {
            /* PLAT-063 labels: comma-separated, one per entry; fewer allowed,
             * an empty item is "no label", 15 printable chars at most. */
            int nl = 0;
            for (;;) {
                if (nl >= MS_RADIAL_MAX) return -1;
                const char *c0 = v;
                while (v < e && *v != ',') {
                    if ((unsigned char)*v < 33 || (unsigned char)*v > 126) return -1;
                    v++;
                }
                const size_t len = (size_t)(v - c0);
                if (len >= MS_RADIAL_LABEL_MAX) return -1;
                memcpy(t.labels[nl], c0, len);
                t.labels[nl][len] = 0;
                nl++;
                if (v < e && *v == ',') { v++; continue; }
                break;
            }
            if (v != e) return -1;
            t.n_labels = (uint8_t)nl;
        } else {
            if (take_int(&v, &iv) != 0 || v != e) return -1;
            if (klen == 5 && !memcmp(p, "sheet", 5)) { if (iv < 0 || iv > 7) return -1; t.sheet = (uint8_t)iv; }
            else if (klen == 5 && !memcmp(p, "hipal", 5)) { if (iv < 0 || iv > 15) return -1; t.hipal = (uint8_t)iv; }
            else if (klen == 7 && !memcmp(p, "detents", 7)) { if (iv < 1 || iv > 8) return -1; t.detents = (uint8_t)iv; }
            else if (klen == 4 && !memcmp(p, "idle", 4)) { if (iv < 0 || iv > 600) return -1; t.idle_frames = (uint16_t)iv; }
            else if (klen == 2 && !memcmp(p, "cx", 2)) { if (iv < -1 || iv > 1023) return -1; t.cx = (int16_t)iv; }
            else if (klen == 2 && !memcmp(p, "cy", 2)) { if (iv < -1 || iv > 1023) return -1; t.cy = (int16_t)iv; }
            else if (klen == 6 && !memcmp(p, "radius", 6)) { if (iv < 8 || iv > 160) return -1; t.radius = (int16_t)iv; }
            else if (klen == 5 && !memcmp(p, "lslot", 5)) { if (iv < 0 || iv > 6) return -1; t.lslot = (uint8_t)iv; }
            else return -1;
        }
        p = e;
    }
    if (!have_frames) return -1;
    if (t.n_labels > t.n) return -1;      /* more labels than entries */
    *c = t;
    return 0;
}

void ms_radial_init(ms_radial_t *r)
{
    if (!r) return;
    memset(r, 0, sizeof *r);
    r->push_prev = 1;      /* a fresh ring is never opened on a commit edge */
}

int ms_radial_open(ms_radial_t *r, const ms_radial_cfg_t *c, int start)
{
    if (!r || !c || c->n == 0 || c->n > MS_RADIAL_MAX) return -1;
    r->open = 1;
    r->n = c->n;
    if (start >= 0 && start < (int)c->n) r->sel = (uint8_t)start;
    else r->sel = (uint8_t)(r->last < c->n ? r->last : 0);
    r->acc = 0;
    r->push_ok = 0;
    r->push_prev = 1;      /* the opening press is down and must not commit */
    r->idle = 0;
    return (int)r->sel;
}

int ms_radial_step(ms_radial_t *r, const ms_radial_cfg_t *c, int16_t enc_delta, uint8_t push)
{
    if (!r || !r->open) return MS_RADIAL_CLOSED;
    if (!c || c->n == 0) { r->open = 0; return MS_RADIAL_CLOSED; }
    const int dps = c->detents ? (int)c->detents : 1;
    const uint8_t p = push ? 1 : 0;
    const uint8_t edge = (uint8_t)(p && !r->push_prev);
    r->push_prev = p;

    /* A press commits — unless it is the press that opened the ring (swallowed
     * by open(), which set push_prev) or it arrived before the knob was let go. */
    if (edge && r->push_ok) {
        r->open = 0;
        r->last = r->sel;
        return (int)r->sel;
    }
    if (!p) r->push_ok = 1;

    /* Rotate: one entry per `detents` clicks, wrapping both ways. Leftover
     * detents are kept, so a two-detent sprite does not lose a slow turn. */
    int acc = (int)r->acc + (int)enc_delta;
    int moved = 0;
    while (acc >= dps) { r->sel = (uint8_t)((r->sel + 1u) % r->n); acc -= dps; moved = 1; }
    while (acc <= -dps) { r->sel = (uint8_t)((r->sel + r->n - 1u) % r->n); acc += dps; moved = 1; }
    r->acc = (int8_t)acc;

    /* The still clock: it runs only while the knob is up. A held knob is a
     * player still deciding, not a timeout. */
    if (p) { r->idle = 0; moved = 1; }
    else if (moved || enc_delta) r->idle = 0;
    else if (r->idle < 0xFFFF) r->idle++;

    if (c->idle_frames && r->idle >= c->idle_frames) {
        r->open = 0;
        r->last = r->sel;
        return (int)r->sel;
    }
    return MS_RADIAL_OPEN;
}

int ms_radial_lit(const ms_radial_t *r)
{
    return (r && r->open) ? (int)r->sel : -1;
}

int ms_radial_xy(const ms_radial_cfg_t *c, int i, int sw, int sh, int16_t *x, int16_t *y)
{
    if (!c || i < 0 || i >= (int)c->n) return -1;
    const int cx = c->cx >= 0 ? c->cx : sw / 2;
    const int cy = c->cy >= 0 ? c->cy : sh / 2;
    /* Entry 0 at the top, clockwise. ms_sin/ms_cos take turns in 16.16 and
     * return Q15 (32767 = 1.0), so the product is shifted back 15 and rounded:
     * a quarter turn lands on +radius exactly, not a pixel shy. */
    const ms_fix t = (ms_fix)(((int64_t)MS_FIX_ONE * i) / c->n);
    const int32_t dx = (int32_t)(((int64_t)ms_sin(t) * c->radius + 16384) >> 15);
    const int32_t dy = (int32_t)(((int64_t)ms_cos(t) * c->radius + 16384) >> 15);
    if (x) *x = (int16_t)(cx + dx);
    if (y) *y = (int16_t)(cy - dy);
    return 0;
}

/* PLAT-063: the ring, into the top of the OAM table. Called by ms_game's
 * frame and by the demo; the cart's own sprites were capped below this band
 * while the ring was up (ms_game_update), so nothing here is ever clipped. */
void ms_radial_draw(ms_ppu_t *ppu, const ms_radial_t *r, const ms_radial_cfg_t *c, const ms_sheet_t *sh)
{
    if (!ppu || !r || !c || !sh || !r->open) return;
    if (c->n == 0 || c->n > MS_RADIAL_MAX) return;
    for (int i = 0; i < (int)c->n && ppu->oam_count < MS_MAX_SPRITES; i++) {
        ms_frame_t fr;
        ms_sheet_frame(sh, c->frames[i], &fr);
        int16_t x = 0, y = 0;
        if (ms_radial_xy(c, i, (int)ppu->width, (int)ppu->height, &x, &y) != 0) continue;
        ms_oam_t *o = &ppu->oam[ppu->oam_count++];
        memset(o, 0, sizeof(*o));
        o->x = (int16_t)(x - (int)(fr.wt * 8) / 2);
        o->y = (int16_t)(y - (int)(fr.ht * 8) / 2);
        o->w = (uint8_t)(fr.wt * 8);
        o->h = (uint8_t)(fr.ht * 8);
        o->bpp = sh->bpp;
        o->pal_slot = (uint8_t)((i == (int)r->sel && c->hipal) ? c->hipal : 0);
        o->priority = 0;
        o->flags = fr.flags;
        o->affine = -1;
        o->tiles = sh->tiles + (size_t)fr.tile_base * (sh->bpp == 8 ? 64u : 32u);
    }
}

/* PLAT-063 labels (docs/61): the label's width in cells in the plane's face.
 * Characters with no glyph fall back to '?' like ms_text_putc; one the font
 * lacks entirely is skipped. */
static int label_cells(const ms_font_t *f, int face, int shadow, const char *s)
{
    int total = 0;
    for (; *s; s++) {
        int w = 0, tile = 0;
        if (ms_font_glyph(f, face, shadow, (unsigned char)*s, &w, &tile) != 0 &&
            ms_font_glyph(f, face, shadow, '?', &w, &tile) != 0) continue;
        total += w;
    }
    return total;
}

int ms_radial_labels(ms_text_t *t, const ms_radial_t *r, const ms_radial_cfg_t *c,
                     const ms_sheet_t *sh, int sw, int sh_h)
{
    if (!t) return 0;
    ms_text_clear(t);                     /* also leaves the plane disabled */
    if (!r || !c || !r->open || c->n == 0 || c->n > MS_RADIAL_MAX || c->n_labels == 0) return 0;
    const ms_font_t *f = t->font ? t->font : &ms_font_builtin;
    ms_text_set_px(t, 8);                 /* the nearest face to 8 px */
    const int face = (int)t->face;
    const int ht = ms_font_ht_cells(f, face);
    if (ht < 1) return 0;
    ms_text_set_shadow(t, ms_font_has_shadow(f, face));
    ms_text_set_outline(t, 0);
    ms_text_set_bold(t, 0);
    ms_text_set_wave(t, 0, 32, 0);
    ms_text_set_scroll(t, 0, 0);
    ms_text_set_priority(t, 0);
    const int shadow = t->shadow;
    int written = 0;
    /* normal labels first, the lit one last so it is on top where they touch */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < (int)c->n && i < (int)c->n_labels; i++) {
            const int lit = (i == (int)r->sel);
            if (lit != (pass == 1)) continue;
            const char *s = c->labels[i];
            if (!s[0]) continue;
            int16_t x = 0, y = 0;
            if (ms_radial_xy(c, i, sw, sh_h, &x, &y) != 0) continue;
            int icon_h = 16;
            if (sh) {
                ms_frame_t fr;
                ms_sheet_frame(sh, c->frames[i], &fr);
                icon_h = (int)fr.ht * 8;
            }
            const int wc = label_cells(f, face, shadow, s);
            if (wc < 1) continue;
            /* centred on the entry's point, its top just below the icon, then
             * clamped inside the screen so it is never cut off or wrapped */
            int col = ((int)x - wc * 4) >> 3;
            if (col < 0) col = 0;
            if (col > (int)MS_TEXT_COLS - wc) col = (int)MS_TEXT_COLS - wc;
            if (col < 0) col = 0;
            int row = ((int)y + (icon_h >> 1) + 2) >> 3;
            if (row < 0) row = 0;
            if (row > (int)MS_TEXT_ROWS - ht) row = (int)MS_TEXT_ROWS - ht;
            if (row < 0) row = 0;
            ms_text_set_slot(t, (int)c->lslot + (lit ? 1 : 0));
            ms_text_cursor(t, col, row);
            if (ms_text_puts(t, s) > 0) written++;
        }
    }
    return written;
}
