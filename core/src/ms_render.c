/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_render.c: software PPU. 8x8 tiles, SNES-style maps, OAM
 * sprites, affine layers, RGB565 scanout. Pure integer. */
#include "mosaic/ms_render.h"
#include "mosaic/ms_types.h"
#include <string.h>

#define RANK_BACKDROP 9

static void ppu_clear(ms_ppu_t *p)
{
    memset(p, 0, sizeof(*p));
    p->fx.brightness = 16;
}

void ms_ppu_reset(ms_ppu_t *ppu, ms_mode_t mode, uint16_t w, uint16_t h)
{
    ppu_clear(ppu);
    ppu->mode = mode;
    ppu->width = w;
    ppu->height = h;
    for (unsigned i = 0; i < MS_MAX_SPRITES; i++) ppu->oam[i].affine = -1;
    for (unsigned i = 0; i < MS_MAX_BG; i++) ppu->bg[i].bpp = 4;
}

/* One tile pixel: packed rows, x<<bpp bits. */
static inline unsigned tile_px(const uint8_t *tiles, unsigned bpp,
                               unsigned tile, unsigned x, unsigned y)
{
    const uint8_t *t = tiles + tile * (bpp == 8 ? 64u : bpp == 4 ? 32u : 16u);
    if (bpp == 8) return t[y * 8 + x];
    if (bpp == 4) {
        uint8_t b = t[y * 4 + (x >> 1)];
        return (x & 1) ? (b >> 4) : (b & 0xF);
    }
    uint8_t b = t[y * 2 + (x >> 2)];
    return (b >> ((x & 3) * 2)) & 3;
}

static int is_affine_mode(ms_mode_t m) { return m == MS_MODE_AFFINE || m == MS_MODE_AFFINE2; }

/* One pixel of an affine plane (PLAT-065): (u, v) is 16.16 texel space. */
static inline void affine_px(const ms_ppu_t *ppu, const ms_bg_t *bg, uint8_t rank_bg,
                             int64_t u, int64_t v, int scroll_x, int scroll_y,
                             int mw, int mh, int x, uint16_t *color, uint8_t *rank)
{
    int sx = (int)((u + scroll_x) % mw); if (sx < 0) sx += mw;
    int sy = (int)((v + scroll_y) % mh); if (sy < 0) sy += mh;
    unsigned mt = (unsigned)((sy >> 3) * bg->map_w + (sx >> 3));
    uint16_t e = bg->map[mt];
    const unsigned ti = bg->map_raw ? e : (e & 0x3FF);   /* MVID v2 MAPRAW layer */
    unsigned idx = tile_px(bg->tiles, bg->bpp, ti, (unsigned)(sx & 7), (unsigned)(sy & 7));
    if (!idx) return;
    if (rank_bg < rank[x]) { rank[x] = rank_bg; color[x] = ppu->pal_bg[idx & 0xFF]; }
}

/* Draw one tile background scanline (or an affine layer when layer is
 * affine). rank[] carries the compositing order; lower is in front. */
static void bg_scanline(const ms_ppu_t *ppu, const ms_bg_t *bg, int layer, int base_rank, int y,
                        uint16_t *color, uint8_t *rank, int w)
{
    /* ppu->bg[layer] (affine in the affine modes), ranked 4..7 behind every
     * sprite. A map entry's bit 13 lifts a cell one rank forward. The text
     * plane has its own pass (text_scanline below, PLAT-086). */
    const uint8_t rank_bg = (uint8_t)(base_rank + (bg->priority & 3));
    if (!bg->enabled) return;

    int scroll_x = bg->scroll_x, scroll_y = bg->scroll_y;
    if (bg->par_on) {         /* PLAT-028: the cart scrolls the camera, the layer scales it */
        scroll_x = (int)(((int32_t)scroll_x * (int32_t)bg->par_x) >> 8);
        scroll_y = (int)(((int32_t)scroll_y * (int32_t)bg->par_y) >> 8);
    }
    if (bg->line_scroll_x) scroll_x += bg->line_scroll_x[y];
    if (bg->line_scroll_y) scroll_y += bg->line_scroll_y[y];

    if (is_affine_mode(ppu->mode) && layer >= 0 && layer < (int)MS_MAX_AFFINE) {
        if (!bg->map || !bg->tiles) return;
        const int mw = bg->map_w * 8, mh = bg->map_h * 8;
        if (mw <= 0 || mh <= 0) return;
        const int hw = ppu->width / 2;
        if (bg->aff_rows) {
            /* PLAT-065: a per-scanline affine plane — the ground of a racer.
             * This row has its own slopes and origin, so one tile map reads as
             * a perspective floor; a row with both slopes 0 is sky. */
            const ms_affine_row_t *r = &bg->aff_rows[y];
            if (r->du == 0 && r->dv == 0) return;
            for (int x = 0; x < w; x++) {
                const int cx = x - hw;
                const int64_t u = (int64_t)r->u0 + (((int64_t)r->du * cx) >> 16);
                const int64_t v = (int64_t)r->v0 + (((int64_t)r->dv * cx) >> 16);
                affine_px(ppu, bg, rank_bg, u, v, scroll_x, scroll_y, mw, mh, x, color, rank);
            }
            return;
        }
        const ms_matrix_t *m = &ppu->mat[layer];
        const int cy = y - ppu->height / 2;
        for (int x = 0; x < w; x++) {
            int cx = x - ppu->width / 2;
            int64_t u = ((int64_t)m->a * cx + (int64_t)m->b * cy) >> 16;
            int64_t v = ((int64_t)m->c * cx + (int64_t)m->d * cy) >> 16;
            int sx = (int)((u + scroll_x) % mw); if (sx < 0) sx += mw;
            int sy = (int)((v + scroll_y) % mh); if (sy < 0) sy += mh;
            unsigned mt = (unsigned)((sy >> 3) * bg->map_w + (sx >> 3));
            uint16_t e = bg->map[mt];
            const unsigned ti = bg->map_raw ? e : (e & 0x3FF);
            unsigned idx = tile_px(bg->tiles, bg->bpp, ti, (unsigned)(sx & 7), (unsigned)(sy & 7));
            if (!idx) continue;
            if (rank_bg < rank[x]) { rank[x] = rank_bg; color[x] = ppu->pal_bg[idx & 0xFF]; }
        }
        return;
    }

    if (!bg->map || !bg->tiles || bg->map_w == 0 || bg->map_h == 0) return;
    const int mask_x = bg->map_w - 1, mask_y = bg->map_h - 1;
    /* The 8-bpp cinematic path normally holds a tilemap in VRAM and changes
     * scroll registers. Decode each tile row once rather than rereading its
     * map entry for every pixel. Keep the generic path for mosaic effects. */
    if (bg->bpp == 8 && bg->mosaic <= 1) {
        const int sy = y + scroll_y;
        const int ty = (sy >> 3) & mask_y;
        int x = 0;
        while (x < w) {
            const int sx = x + scroll_x;
            const uint16_t e = bg->map[ty * bg->map_w + ((sx >> 3) & mask_x)];
            const uint8_t rk = (!bg->map_raw && (e & 0x2000)) ? (uint8_t)(rank_bg - 1) : rank_bg;
            unsigned px = (unsigned)sx & 7u;
            unsigned py = (unsigned)sy & 7u;
            if (!bg->map_raw && (e & 0x8000)) py = 7u - py;
            const uint8_t *tile_row = bg->tiles + (bg->map_raw ? e : (e & 0x3ffu)) * 64u + py * 8u;
            int count = 8 - (int)px;
            if (count > w - x) count = w - x;
            for (int i = 0; i < count; i++, x++, px++) {
                const unsigned ix = (!bg->map_raw && (e & 0x4000)) ? 7u - px : px;
                const unsigned idx = tile_row[ix];
                if (idx && rk < rank[x]) { rank[x] = rk; color[x] = ppu->pal_bg[idx]; }
            }
        }
        return;
    }
    for (int x = 0; x < w; x++) {
        int sx = x + scroll_x, sy = y + scroll_y;
        if (bg->mosaic > 1) { sx &= ~(bg->mosaic - 1); sy &= ~(bg->mosaic - 1); }
        int tx = (sx >> 3) & mask_x, ty = (sy >> 3) & mask_y;
        uint16_t e = bg->map[ty * bg->map_w + tx];
        unsigned px = (unsigned)(sx & 7), py = (unsigned)(sy & 7);
        if (!bg->map_raw) {
            if (e & 0x4000) px = 7 - px;
            if (e & 0x8000) py = 7 - py;
        }
        unsigned idx = tile_px(bg->tiles, bg->bpp, bg->map_raw ? e : (e & 0x3FF), px, py);
        if (!idx) continue;
        /* PLAT-036: the tile names a slot, the plane shifts it.
         * MVID v2 MAPRAW: entries are raw 16-bit tile indices, slot 0. */
        const unsigned pal_slot = bg->map_raw ? 0u : ((e >> 10) & 7u);
        const uint16_t c = ppu->pal_bg[ms_bg_pal_index(bg, pal_slot, idx)];
        uint8_t rk = ((e & 0x2000) && !bg->map_raw && rank_bg > 0) ? (uint8_t)(rank_bg - 1) : rank_bg;
        if (rk < rank[x]) { rank[x] = rk; color[x] = c; }
    }
}

/* ---- PLAT-086: the text plane (docs/63) ---------------------------------- */

/* Sample one plane scanline (plane row sy, plane x offset sx) into out[0..w-1]:
 * 0 = transparent, else the pal_bg index slot*4 + pixel (1 ink, 2 shadow).
 * Empty cells are skipped a full eight pixels at a time — that is what keeps
 * a screen of text nearly free. */
static void text_sample_row(const ms_text_plane_t *t, int sy, int sx, uint8_t *out, int w)
{
    const uint16_t *map = t->map;
    const uint8_t *tiles = t->tiles;
    const unsigned mrow = (unsigned)((sy >> 3) & (int)(MS_TEXT_PLANE_H - 1));
    const unsigned py = (unsigned)(sy & 7);
    int x = 0;
    while (x < w) {
        const int px0 = x + sx;
        const unsigned cx = (unsigned)((px0 >> 3) & (int)(MS_TEXT_PLANE_W - 1));
        const uint16_t e = map[mrow * MS_TEXT_PLANE_W + cx];
        const unsigned tile = e & 0x1FFFu;
        const int off = px0 & 7;
        int n = 8 - off;
        if (n > w - x) n = w - x;
        if (!tile) {
            memset(out + x, 0, (size_t)n);
        } else {
            const uint8_t *row = tiles + (size_t)tile * 16u + py * 2u;
            const unsigned bits = (unsigned)row[0] | ((unsigned)row[1] << 8);
            const unsigned base = ((e >> 13) & 7u) * 4u;
            for (int k = 0; k < n; k++) {
                const unsigned v = (bits >> ((unsigned)(off + k) * 2u)) & 3u;
                out[x + k] = v ? (uint8_t)(base + v) : 0;
            }
        }
        x += n;
    }
}

/* One text scanline: sample, apply bold/outline on the sampled row(s), then
 * composite in the sprite priority scale. `scratch` is 3 * MS_SCREEN_W bytes.
 * `over` = 0 for the cart's plane (drawn before the sprites, loses ties); 1 for
 * the overlay plane (PLAT-063 labels), drawn after them: it wins ties and is
 * always on top. */
static void text_scanline(ms_ppu_t *ppu, const ms_text_plane_t *t, int over, int y,
                          uint16_t *color, uint8_t *rank, int w, uint8_t *scratch)
{
    if (!t->enabled || !t->map || !t->tiles) return;
    int sx = t->scroll_x, sy = y + t->scroll_y;
    if (t->wave_amp && t->wave_shift >= 3u && t->wave_shift <= 7u) {
        /* 8.8 phase -> turns in 16.16 (1.0 = one full turn) */
        const uint32_t turns = ((uint32_t)(uint8_t)((t->wave_phase >> 8) + ((y << 8) >> t->wave_shift)) << 8)
                             | (uint32_t)(t->wave_phase & 0xFFu);
        sx += (int)(((int32_t)t->wave_amp * ms_sin((ms_fix)turns)) >> 15);
    }
    uint8_t *cur = scratch;
    text_sample_row(t, sy, sx, cur, w);
    if (t->bold) {                       /* double strike: smear ink 1 px right */
        for (int x = w - 1; x > 0; x--)
            if ((cur[x] & 3u) == 0 && (cur[x - 1] & 3u) == 1) cur[x] = cur[x - 1];
    }
    if (t->outline) {                    /* 1-px ring around ink, index 3        */
        uint8_t *above = scratch + MS_SCREEN_W, *below = scratch + 2 * MS_SCREEN_W;
        text_sample_row(t, sy - 1, sx, above, w);
        text_sample_row(t, sy + 1, sx, below, w);
        for (int x = 0; x < w; x++) {
            if (cur[x] & 3u) continue;
            uint32_t src = 0;
            const int x0 = x > 0 ? x - 1 : 0, x1 = x < w - 1 ? x + 1 : w - 1;
            for (int nx = x0; nx <= x1 && !src; nx++) {
                if ((above[nx] & 3u) == 1) src = above[nx];
                else if ((below[nx] & 3u) == 1) src = below[nx];
            }
            if (!src && x > 0 && (cur[x - 1] & 3u) == 1) src = cur[x - 1];
            if (!src && x < w - 1 && (cur[x + 1] & 3u) == 1) src = cur[x + 1];
            if (src) cur[x] = (uint8_t)((src & 0x1Cu) | 3u);
        }
    }
    const uint8_t rk = t->priority & 3u;
    for (int x = 0; x < w; x++) {
        const unsigned v = cur[x];
        if (!v) continue;
        if (over ? (rk <= rank[x]) : (rk < rank[x])) { rank[x] = rk; color[x] = ppu->pal_bg[v]; }
    }
}

static void sprite_scanline(ms_ppu_t *ppu, const ms_oam_t *o, int y,
                            uint16_t *color, uint8_t *rank, int w)
{
    if ((o->flags & MS_OAM_HIDE) || o->h == 0 || o->w == 0) return;
    const int sy = y - o->y;
    if (sy < 0 || sy >= o->h) return;
    const uint8_t *tiles = o->tiles ? o->tiles : ppu->spr_tiles;
    if (!tiles) return;
    const uint8_t rk = o->priority;
    const int wt = o->w >> 3;
    const ms_matrix_t *m = (o->affine >= 0 && o->affine < (int)MS_MAX_MATRICES) ? &ppu->mat[o->affine] : NULL;
    /* PLAT-066: per-sprite depth scale. One multiply per pixel; the row's
     * source y is the same for the whole scanline. 0 = off. */
    const uint32_t zoom = o->zoom;
    const int zy = zoom ? (int)(((int64_t)(sy - o->h / 2) * (int64_t)zoom) >> 16) + o->h / 2 : sy;
    int x0 = o->x, x1 = o->x + o->w;
    if (x1 <= 0 || x0 >= w) return;
    if (x0 < 0) x0 = 0;
    if (x1 > w) x1 = w;
    ppu->stat_spr_tests += (uint32_t)(x1 - x0);

    for (int x = x0; x < x1; x++) {
        int px = x - o->x, py = sy;
        if (m) {
            int cx = px - o->w / 2, cy = py - o->h / 2;
            px = (int)(((int64_t)m->a * cx + (int64_t)m->b * cy) >> 16) + o->w / 2;
            py = (int)(((int64_t)m->c * cx + (int64_t)m->d * cy) >> 16) + o->h / 2;
            if (px < 0 || py < 0 || px >= o->w || py >= o->h) continue;
        } else if (zoom) {
            if (zy < 0 || zy >= o->h) continue;
            px = (int)(((int64_t)(px - o->w / 2) * (int64_t)zoom) >> 16) + o->w / 2;
            if (px < 0 || px >= o->w) continue;
            py = zy;
        }
        if (o->flags & MS_OAM_FLIP_H) px = o->w - 1 - px;
        if (o->flags & MS_OAM_FLIP_V) py = o->h - 1 - py;
        unsigned tx = (unsigned)(px >> 3), ty = (unsigned)(py >> 3);
        unsigned tile = ty * (unsigned)wt + tx;
        unsigned idx = tile_px(tiles, o->bpp ? o->bpp : 4, tile, (unsigned)(px & 7), (unsigned)(py & 7));
        if (!idx) continue;
        uint16_t c;
        if ((o->bpp ? o->bpp : 4) == 8) c = ppu->pal_spr[idx & 0xFF];
        else c = ppu->pal_spr[((o->pal_slot & 0xF) * 16 + idx) & 0xFF];
        ppu->stat_spr_hits++;
        if (rk <= rank[x]) { rank[x] = rk; color[x] = c; }
    }
}

/* ---- PLAT-065: the ground plane's rows ------------------------------------ */

void ms_ground_rows(ms_affine_row_t *rows, int h, int horizon, ms_fix focal,
                    ms_fix eye, ms_fix cam_u, ms_fix cam_v,
                    ms_fix cos_y, ms_fix sin_y)
{
    if (!rows || h <= 0) return;
    for (int y = 0; y < h; y++) {
        ms_affine_row_t *r = &rows[y];
        r->du = r->u0 = r->dv = r->v0 = 0;
        const int dy = y - horizon;
        if (dy <= 0 || focal <= 0) continue;              /* sky row */
        /* z = eye * focal / dy, 16.16 px along the ground. */
        const int64_t z = (((int64_t)eye * focal) / dy) >> 16;
        r->du = (ms_fix)(((int64_t)z * cos_y) / focal);
        r->dv = (ms_fix)(-(((int64_t)z * sin_y) / focal));
        r->u0 = cam_u + (ms_fix)(((int64_t)z * sin_y) >> 16);
        r->v0 = cam_v + (ms_fix)(((int64_t)z * cos_y) >> 16);
    }
}

/* ---- PLAT-066: per-sprite depth scale ------------------------------------- */

uint32_t ms_oam_depth_zoom(ms_oam_t *o, ms_fix depth, ms_fix focal)
{
    if (!o) return 0;
    if (focal <= 0 || depth <= 0) { o->zoom = 0; return 0; }
    int64_t z = (((int64_t)depth << 16) / focal);         /* step, 16.16 */
    if (z < 0x1000) z = 0x1000;                            /* at most 16x size */
    if (z > 0x800000) z = 0x800000;                        /* at least 1/128   */
    o->zoom = (uint32_t)z;
    return o->zoom;
}

/* The frame contract: render the whole PPU into a 320x240 RGB565 framebuffer
 * (QFA carts render at 160x120 and the emulator/panel doubles upstream). */
void ms_ppu_render(ms_ppu_t *ppu, uint16_t *fb)
{
    const int w = ppu->width, h = ppu->height;
    uint16_t color[MS_SCREEN_W];
    uint8_t  rank[MS_SCREEN_W];
    uint8_t  tscratch[3 * MS_SCREEN_W];     /* PLAT-086: text plane row buffers */
    uint16_t backdrop = ppu->fx.backdrop;
    if (ppu->fx.brightness < 16) backdrop = ms_rgb565_bright(backdrop, ppu->fx.brightness);

    const uint32_t bg_layers = (uint32_t)(ppu->bg[0].enabled != 0) + (uint32_t)(ppu->bg[1].enabled != 0)
                             + (uint32_t)(ppu->text.enabled != 0) + (uint32_t)(ppu->text_top.enabled != 0);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) { color[x] = ppu->fx.backdrop; rank[x] = RANK_BACKDROP; }

        ppu->stat_bg_px += bg_layers * (uint32_t)w;
        bg_scanline(ppu, &ppu->bg[1], 1, 4, y, color, rank, w);
        bg_scanline(ppu, &ppu->bg[0], 0, 4, y, color, rank, w);
        text_scanline(ppu, &ppu->text, 0, y, color, rank, w, tscratch);   /* PLAT-086: over the tiles, under same-priority sprites */

        /* sprites: draw back-to-front so ties keep the higher-priority one */
        for (int pr = 3; pr >= 0; pr--)
            for (uint16_t i = 0; i < ppu->oam_count && i < MS_MAX_SPRITES; i++)
                if ((ppu->oam[i].priority & 3) == (unsigned)pr)
                    sprite_scanline(ppu, &ppu->oam[i], y, color, rank, w);

        text_scanline(ppu, &ppu->text_top, 1, y, color, rank, w, tscratch);  /* PLAT-063 labels: after sprites, on top */
        uint16_t *row = fb + (size_t)y * w;
        if (ppu->fx.brightness < 16) {
            for (int x = 0; x < w; x++) row[x] = ms_rgb565_bright(color[x], ppu->fx.brightness);
        } else {
            memcpy(row, color, (size_t)w * sizeof(uint16_t));
        }
    }
    ppu->stat_rows += (uint32_t)h;
    ppu->frame++;
}
void ms_ppu_render_qfa(ms_ppu_t *ppu, uint16_t *fb, uint16_t *scratch)
{
    const int w = ppu->width, h = ppu->height;
    ms_ppu_render(ppu, scratch);
    for (int y = 0; y < h; y++) {
        uint16_t *src = scratch + (size_t)y * w;
        uint16_t *d0 = fb + (size_t)(y * 2) * MS_SCREEN_W;
        uint16_t *d1 = d0 + MS_SCREEN_W;
        for (int x = 0; x < w; x++) {
            d0[x * 2] = d0[x * 2 + 1] = src[x];
            d1[x * 2] = d1[x * 2 + 1] = src[x];
        }
    }
}
