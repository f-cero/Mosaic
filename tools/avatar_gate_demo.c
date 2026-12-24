/* SPDX-License-Identifier: Apache-2.0 */
/* avatar_gate_demo — the Open House avatar gate picture (PLAT-068 / OH-002).
 *
 * Eight paper-doll avatars (8 layers, 4 facings, 4 looks) wander a 320x240
 * room: a 4bpp tile background (wallpaper, baseboard, carpet, rug), 16
 * furniture sprites, one shadow per avatar. Every avatar is ONE OAM entry: a
 * cached 64x64 composite of its layers (ms_avatar). Avatars in the back of the
 * room use the 4-layer LOD; four avatars swap outfit mid-run (no reload).
 *
 * The same frames are rendered a second time the naive way — every layer as
 * its own sprite entry — to compare: frames must be byte-identical, and the
 * composite must use 8x fewer OAM entries and sprite tests.
 *
 *   avatar_gate_demo <outdir> [frames]
 *
 * Prints the measured OAM usage, sprite tests/hits and host ms per frame
 * (advisory: sandbox, not the P4). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mosaic/ms_avatar.h"

#define W 320
#define H 240
#define NAV 8
#define LOOKS 4
#define NFURN 16
#define TILE_COLS 40
#define TILE_ROWS 30

static uint16_t fb[W * H], fbn[W * H];
static ms_ppu_t ppu_a, ppu_b;
static ms_av_scene_t scene;

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const uint16_t c = fb[i];
        const uint8_t p[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

/* ---- palette indices (pal_spr) --------------------------------------------- */
enum {
    SKIN = 1, SKIN_S, EYE, MOUTH,
    HAIR0 = 10, HAIR1, HAIR2, HAIR3, HAIR_S,
    SHIRT0 = 20, SHIRT1, SHIRT2, SHIRT3, SHIRT_S,
    PANTS = 30, PANTS_S, SHOE,
    HAT1 = 40, HAT2, HAT3,
    ACC0 = 50, ACC1, ACC2, ACC3,
    HELD0 = 60, HELD1, HELD2, HELD3,
    COAT0 = 70, COAT1, COAT2, COAT3,
    SHADOW = 80, WOOD, WOOD_S, CLOTH
};

static void spr_pal(uint16_t *p)
{
    for (int i = 0; i < 256; i++) p[i] = 0;
    p[SKIN]   = col(30, 50, 36);
    p[SKIN_S] = col(24, 36, 26);
    p[EYE]    = col(3, 5, 6);
    p[MOUTH]  = col(24, 10, 12);
    p[HAIR0]  = col(5, 6, 8);   p[HAIR_S] = col(11, 13, 15);
    p[HAIR1]  = col(17, 9, 5);
    p[HAIR2]  = col(29, 24, 10);
    p[HAIR3]  = col(27, 9, 6);
    p[SHIRT0] = col(4, 22, 24);
    p[SHIRT1] = col(30, 16, 4);
    p[SHIRT2] = col(18, 12, 28);
    p[SHIRT3] = col(8, 24, 10);
    p[SHIRT_S] = col(5, 9, 10);
    p[PANTS]  = col(6, 8, 15);  p[PANTS_S] = col(3, 4, 8);   p[SHOE] = col(9, 6, 4);
    p[HAT1]   = col(26, 8, 8);  p[HAT2] = col(6, 14, 28);    p[HAT3] = col(30, 24, 8);
    p[ACC0]   = col(30, 24, 8); p[ACC1] = col(2, 3, 4);
    p[ACC2]   = col(20, 12, 6); p[ACC3] = col(30, 30, 30);
    p[HELD0]  = col(28, 6, 6);  p[HELD1] = col(28, 28, 30);
    p[HELD2]  = col(31, 26, 8); p[HELD3] = col(31, 12, 20);
    p[COAT0]  = col(5, 14, 16); p[COAT1] = col(20, 5, 6);
    p[COAT2]  = col(12, 8, 20); p[COAT3] = col(16, 10, 5);
    p[SHADOW] = col(4, 3, 3);
    p[WOOD]   = col(18, 11, 6); p[WOOD_S] = col(10, 6, 3);   p[CLOTH] = col(22, 10, 8);
}

/* ---- paper-doll art: 8 layers x 3 views x 4 looks, 64x64 cells ------------- */
static uint8_t lcell[LOOKS][MS_AV_LAYERS][MS_AV_VIEWS][MS_AV_CELL_BYTES];
static ms_av_def_t defs[LOOKS];
static uint8_t lin[64 * 64];

static const uint8_t shirt_c[LOOKS] = { SHIRT0, SHIRT1, SHIRT2, SHIRT3 };
static const uint8_t hair_c[LOOKS]  = { HAIR0, HAIR1, HAIR2, HAIR3 };
static const uint8_t coat_c[LOOKS]  = { COAT0, COAT1, COAT2, COAT3 };
static const uint8_t held_c[LOOKS]  = { HELD0, HELD1, HELD2, HELD3 };

static void L_clear(void) { memset(lin, 0, sizeof lin); }
static void P(int x, int y, uint8_t c) { if (x >= 0 && x < 64 && y >= 0 && y < 64) lin[y * 64 + x] = c; }
static void R(int x0, int y0, int x1, int y1, uint8_t c)
{
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) P(x, y, c);
}
static void D(int cx, int cy, int r, uint8_t c)
{
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++)
        if (x * x + y * y <= r * r) P(cx + x, cy + y, c);
}

/* layer 0 body, 1 legs, 2 torso, 3 hair (core) — 4 coat, 5 hat, 6 accessory,
 * 7 held item (detail, dropped by the LOD). Returns 0 = layer absent. */
static int draw_layer(int look, int view, int layer)
{
    L_clear();
    const uint8_t shirt = shirt_c[look], hair = hair_c[look];
    const uint8_t coat = coat_c[look], held = held_c[look];
    switch (layer) {
    case 0:
        if (view == 1) {
            R(25, 9, 38, 22, SKIN); P(25, 9, 0); P(38, 9, 0); P(25, 22, 0); P(38, 22, 0);
            R(24, 37, 29, 40, SKIN);
            R(27, 16, 28, 17, EYE); R(25, 20, 27, 20, MOUTH);
        } else {
            R(24, 9, 39, 22, SKIN); P(24, 9, 0); P(39, 9, 0); P(24, 22, 0); P(39, 22, 0);
            R(18, 35, 21, 38, SKIN); R(42, 35, 45, 38, SKIN);
            if (view == 0) { R(27, 16, 28, 17, EYE); R(35, 16, 36, 17, EYE); R(30, 20, 33, 20, MOUTH); }
        }
        break;
    case 1:
        if (view == 1) {
            R(24, 39, 30, 54, PANTS); R(31, 39, 37, 54, PANTS_S);
            R(23, 55, 30, 58, SHOE); R(31, 55, 38, 58, SHOE);
        } else {
            R(24, 39, 31, 54, PANTS); R(32, 39, 39, 54, PANTS);
            R(31, 39, 31, 54, PANTS_S);
            R(23, 55, 31, 58, SHOE); R(32, 55, 40, 58, SHOE);
        }
        break;
    case 2:
        if (view == 1) {
            R(25, 23, 38, 38, shirt); R(24, 24, 29, 36, shirt); R(25, 23, 26, 38, SHIRT_S);
        } else {
            R(22, 23, 41, 38, shirt);
            R(18, 24, 21, 34, shirt); R(42, 24, 45, 34, shirt);
            R(22, 37, 41, 38, SHIRT_S); R(28, 23, 35, 24, SHIRT_S);
        }
        break;
    case 3:
        if (view == 0) { R(23, 7, 40, 14, hair); R(23, 15, 25, 21, hair); R(38, 15, 40, 21, hair); }
        else if (view == 1) { R(25, 7, 40, 14, hair); R(35, 15, 40, 21, hair); }
        else R(23, 7, 40, 22, hair);
        break;
    case 4:
        if (view == 1) { R(24, 24, 28, 41, coat); R(36, 24, 39, 41, coat); }
        else if (view == 2) R(22, 24, 41, 41, coat);
        else { R(21, 24, 26, 40, coat); R(37, 24, 42, 40, coat); }
        break;
    case 5:
        if (look == 1) {
            if (view == 1) { R(25, 5, 39, 10, HAT1); R(24, 10, 40, 12, HAT1); }
            else { R(23, 5, 40, 10, HAT1); R(22, 10, 41, 12, HAT1); }
        } else if (look == 2) {
            if (view == 1) { R(25, 5, 38, 10, HAT2); R(18, 10, 26, 12, HAT2); }
            else { R(24, 5, 39, 10, HAT2); R(22, 10, 41, 12, HAT2); }
        } else if (look == 3) {
            R(19, 10, 44, 12, HAT3); R(26, 4, 37, 10, HAT3);
        } else return 0;
        break;
    case 6:
        if (look == 0) {
            if (view == 2) R(24, 21, 39, 25, ACC0);
            else if (view == 1) { R(25, 21, 36, 24, ACC0); R(30, 25, 32, 30, ACC0); }
            else { R(24, 21, 39, 24, ACC0); R(34, 25, 36, 31, ACC0); }
        } else if (look == 1) {
            if (view == 2) return 0;
            if (view == 1) {
                R(25, 15, 29, 15, ACC1); R(25, 18, 29, 18, ACC1); R(25, 15, 25, 18, ACC1);
                R(29, 16, 34, 16, ACC1);
            } else {
                R(26, 15, 29, 15, ACC1); R(26, 18, 29, 18, ACC1); R(26, 15, 26, 18, ACC1); R(29, 15, 29, 18, ACC1);
                R(34, 15, 37, 15, ACC1); R(34, 18, 37, 18, ACC1); R(34, 15, 34, 18, ACC1); R(37, 15, 37, 18, ACC1);
                R(30, 16, 33, 16, ACC1);
            }
        } else if (look == 2) {
            if (view == 0) return 0;
            if (view == 1) { R(21, 24, 27, 39, ACC2); R(27, 25, 31, 25, ACC2); }
            else { R(23, 24, 40, 40, ACC2); R(27, 29, 36, 36, WOOD_S); }
        } else {
            if (view == 2) R(26, 34, 37, 36, ACC3);
            else if (view == 1) R(27, 25, 37, 42, ACC3);
            else { R(26, 25, 37, 42, ACC3); R(26, 23, 27, 24, ACC3); R(36, 23, 37, 24, ACC3); }
        }
        break;
    case 7:
        if (view == 2) return 0;
        if (look == 0) {
            if (view == 1) { R(23, 34, 28, 41, HELD0); R(23, 34, 23, 41, WOOD_S); }
            else { R(42, 34, 47, 41, HELD0); R(42, 34, 42, 41, WOOD_S); }
        } else if (look == 1) {
            if (view == 1) { R(23, 33, 28, 38, HELD1); R(29, 34, 30, 37, HELD1); }
            else { R(42, 33, 47, 38, HELD1); R(48, 34, 49, 37, HELD1); }
        } else if (look == 2) {
            if (view == 1) { R(24, 26, 25, 41, WOOD_S); D(25, 25, 3, HELD2); }
            else { R(44, 26, 45, 41, WOOD_S); D(45, 25, 3, HELD2); }
        } else {
            if (view == 1) { R(24, 34, 24, 41, SHIRT3); D(24, 32, 2, held); }
            else { R(45, 34, 45, 41, SHIRT3); D(45, 32, 2, held); }
        }
        break;
    default:
        return 0;
    }
    for (int i = 0; i < 64 * 64; i++) if (lin[i]) return 1;
    return 0;
}

static void build_defs(void)
{
    for (int l = 0; l < LOOKS; l++) {
        ms_av_def_t *d = &defs[l];
        memset(d, 0, sizeof *d);
        d->n = MS_AV_LAYERS;
        for (int k = 0; k < MS_AV_LAYERS; k++) {
            d->layer[k].lod = k >= (int)MS_AV_LOD_CORE ? 1 : 0;
            d->layer[k].tag = (uint16_t)(100 + l * 10 + k);
            for (int v = 0; v < MS_AV_VIEWS; v++) {
                if (!draw_layer(l, v, k)) continue;
                ms_av_put(lcell[l][k][v], lin, 64, 64, 0, 0);
                d->layer[k].px[v] = lcell[l][k][v];
            }
        }
    }
}

/* ---- the room: 4bpp tile background ---------------------------------------- */
static uint8_t  bg_tiles[8 * 32];
static uint16_t bg_map[TILE_COLS * TILE_ROWS];
static ms_bg_t  bg;

static void px4(uint8_t *t, int x, int y, int v)
{
    uint8_t *row = t + y * 4;
    if (x & 1) row[x >> 1] = (uint8_t)((row[x >> 1] & 0x0F) | ((v & 15) << 4));
    else       row[x >> 1] = (uint8_t)((row[x >> 1] & 0xF0) | (v & 15));
}

static void bg_pal(uint16_t *p)
{
    for (int i = 0; i < 16; i++) p[i] = 0;
    p[1] = col(10, 19, 21);   /* wallpaper */
    p[2] = col(8, 15, 17);    /* stripe / motif */
    p[3] = col(17, 10, 6);    /* baseboard top */
    p[4] = col(10, 6, 4);     /* baseboard */
    p[5] = col(15, 9, 7);     /* carpet A */
    p[6] = col(12, 7, 6);     /* carpet B */
    p[7] = col(22, 7, 9);     /* rug */
    p[8] = col(28, 22, 10);   /* rug border */
}

static void build_room(void)
{
    memset(bg_tiles, 0, sizeof bg_tiles);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        const int d = abs(x - 4) + abs(y - 4);
        px4(bg_tiles + 1 * 32, x, y, x < 2 ? 2 : 1);           /* wallpaper stripe */
        px4(bg_tiles + 2 * 32, x, y, d <= 1 ? 2 : 1);          /* wallpaper motif  */
        px4(bg_tiles + 3 * 32, x, y, y < 2 ? 3 : 4);           /* baseboard        */
        const int c = ((x / 4) + (y / 4)) & 1;
        px4(bg_tiles + 4 * 32, x, y, c ? 6 : 5);               /* carpet           */
        px4(bg_tiles + 5 * 32, x, y, c ? 5 : 6);
        const int edge = (x == 0 || y == 0 || x == 7 || y == 7);
        px4(bg_tiles + 6 * 32, x, y, edge ? 8 : (abs(x - 4) + abs(y - 4) <= 1 ? 8 : 7));   /* rug */
    }
    for (int ty = 0; ty < TILE_ROWS; ty++)
        for (int tx = 0; tx < TILE_COLS; tx++) {
            uint16_t e;
            if (ty < 10) e = (tx % 5 == 2) ? 2 : 1;
            else if (ty == 10) e = 3;
            else e = (((tx >> 1) + (ty >> 1)) & 1) ? 5 : 4;
            if (ty >= 24 && ty <= 27 && tx >= 12 && tx <= 27) e = 6;
            bg_map[ty * TILE_COLS + tx] = e;
        }
    memset(&bg, 0, sizeof bg);
    bg.tiles = bg_tiles; bg.map = bg_map;
    bg.bpp = 4; bg.map_w = TILE_COLS; bg.map_h = TILE_ROWS;
    bg.enabled = 1; bg.priority = 0; bg.pal_slot = 0;
}

/* ---- furniture (16 sprites) and the shadow --------------------------------- */
static uint8_t furn_cell[2][4 * 64];
static uint8_t sh_cell[4 * 64];
static const int16_t furn_pos[NFURN][2] = {
    { 12, 72 }, { 49, 72 }, { 86, 72 }, { 123, 72 }, { 160, 72 }, { 197, 72 }, { 234, 72 }, { 271, 72 },
    { 24, 94 }, { 60, 94 }, { 100, 94 }, { 140, 94 }, { 180, 94 }, { 220, 94 }, { 260, 94 }, { 288, 94 }
};

static void put_any(uint8_t *cell, const uint8_t *px, int cw, int ch, int w, int h)
{
    for (int y = 0; y < h; y++) {
        if (y >= ch) break;
        for (int x = 0; x < w; x++) {
            const uint8_t v = px[y * w + x];
            if (!v) continue;
            cell[((y >> 3) * (cw >> 3) + (x >> 3)) * 64 + ((y & 7) << 3) + (x & 7)] = v;
        }
    }
}

static void build_furn(void)
{
    uint8_t l[16 * 16];
    memset(l, 0, sizeof l);                        /* kind 0: table */
    for (int y = 4; y <= 7; y++) for (int x = 2; x <= 13; x++) l[y * 16 + x] = (y == 7) ? WOOD_S : WOOD;
    for (int y = 8; y <= 13; y++) { l[y * 16 + 3] = WOOD_S; l[y * 16 + 4] = WOOD_S; l[y * 16 + 11] = WOOD_S; l[y * 16 + 12] = WOOD_S; }
    put_any(furn_cell[0], l, 16, 16, 16, 16);
    memset(l, 0, sizeof l);                        /* kind 1: stool */
    for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) if (x * x + y * y <= 16) l[(8 + y) * 16 + 8 + x] = CLOTH;
    for (int y = 12; y <= 13; y++) { l[y * 16 + 5] = WOOD_S; l[y * 16 + 6] = WOOD_S; l[y * 16 + 9] = WOOD_S; l[y * 16 + 10] = WOOD_S; }
    put_any(furn_cell[1], l, 16, 16, 16, 16);
    memset(l, 0, sizeof l);                        /* shadow: dithered ellipse below the feet */
    for (int y = -3; y <= 3; y++) for (int x = -6; x <= 6; x++) {
        if (x * x * 9 + y * y * 36 > 6 * 6 * 9) continue;
        if (((x + y) & 1) == 0) l[(8 + y) * 16 + 8 + x] = SHADOW;
    }
    put_any(sh_cell, l, 16, 16, 16, 16);
}

/* ---- frame assembly --------------------------------------------------------- */
static void add_oam(ms_ppu_t *p, int x, int y, const uint8_t *tiles, int w, int h)
{
    if (p->oam_count >= MS_MAX_SPRITES) return;
    ms_oam_t *o = &p->oam[p->oam_count++];
    memset(o, 0, sizeof *o);
    o->x = (int16_t)x; o->y = (int16_t)y;
    o->w = (uint8_t)w; o->h = (uint8_t)h;
    o->bpp = 8; o->priority = 0; o->flags = 0; o->affine = -1;
    o->tiles = tiles;
}

static int emit_naive(const ms_av_scene_t *s, ms_ppu_t *p)
{
    int n = 0;
    for (unsigned i = 0; i < s->n; i++) {
        const ms_av_t *a = &s->av[i];
        if (!a->visible || !a->def) continue;
        const unsigned view = a->facing == 3 ? 1u : (a->facing < MS_AV_VIEWS ? a->facing : 0u);
        unsigned nl = a->def->n;
        if (nl > MS_AV_LAYERS) nl = MS_AV_LAYERS;
        for (unsigned k = 0; k < nl; k++) {
            if (a->lod && a->def->layer[k].lod) continue;
            const uint8_t *px = a->def->layer[k].px[view];
            if (!px) continue;
            if (p->oam_count >= MS_MAX_SPRITES) break;
            add_oam(p, a->x, a->y, px, MS_AV_CELL_W, MS_AV_CELL_H);
            p->oam[p->oam_count - 1].flags = (a->facing == 3) ? MS_OAM_FLIP_H : 0;
            p->oam[p->oam_count - 1].priority = a->priority & 3u;
            n++;
        }
    }
    return n;
}

static double t_emit_c, t_emit_n, t_render_c, t_render_n;

static int frame(ms_ppu_t *p, ms_av_scene_t *s, int naive, uint16_t *out)
{
    ms_ppu_reset(p, MS_MODE_TEXT, W, H);
    spr_pal(p->pal_spr);
    bg_pal(p->pal_bg);
    p->bg[0] = bg;
    p->fx.backdrop = col(1, 2, 3);
    p->oam_count = 0;
    for (int i = 0; i < NFURN; i++)
        add_oam(p, furn_pos[i][0], furn_pos[i][1], furn_cell[i & 1], 16, 16);
    for (unsigned i = 0; i < s->n; i++)
        if (s->av[i].visible)
            add_oam(p, s->av[i].x + 24, s->av[i].y + 48, sh_cell, 16, 16);
    const double t0 = now_ms();
    const int n = naive ? emit_naive(s, p) : ms_av_emit(s, p);
    const double t1 = now_ms();
    ms_ppu_render(p, out);
    const double t2 = now_ms();
    if (naive) { t_emit_n += t1 - t0; t_render_n += t2 - t1; }
    else       { t_emit_c += t1 - t0; t_render_c += t2 - t1; }
    return n;
}

/* ---- motion: integer triangle waves, deterministic in the frame number -----
 * Each avatar owns a 78 px column (a 64 px cell + 14 px gap, 6 px sway either
 * side), so the eight never overlap — an earlier version let walkers cross and
 * the frame looked like one glitched two-colour character. Even ids sway along
 * x (left/right facings), odd ids along y (up/down). The facing comes from the
 * UNROUNDED velocity: read off rounded positions it reports "still" on frames
 * where a sub-pixel walk did not cross a pixel, and the avatar flips facing
 * every frame (1 639 composites in 240 frames instead of ~40). */
static int tri(int t)
{
    t &= 511;
    const int v = t < 256 ? t : 512 - t;
    return v - 128;
}

static int av_xa(int id) { return (id & 1) == 0 ? 6 : 3; }
static int av_ya(int id) { return (id & 1) == 0 ? 3 : 8; }

static void pose(int id, int f, int *x, int *y)
{
    const int ph = id * 67;
    const int x0 = 6 + (id % 4) * 78;
    const int y0 = (id < 4) ? 104 : 158;
    *x = x0 + (tri(f * 7 + ph) * av_xa(id)) / 128;
    *y = y0 + (tri(f * 7 + ph * 3) * av_ya(id)) / 128;
}

static uint8_t facing_of(int id, int f)
{
    const int ph = id * 67;
    const int dx = (tri(f * 7 + ph) - tri((f - 1) * 7 + ph)) * av_xa(id);
    const int dy = (tri(f * 7 + ph * 3) - tri((f - 1) * 7 + ph * 3)) * av_ya(id);
    if (abs(dx) >= abs(dy)) return dx < 0 ? 1 : 3;
    return dy < 0 ? 2 : 0;
}

static ms_av_t *find_id(ms_av_scene_t *s, int id)
{
    for (unsigned i = 0; i < s->n; i++) if (s->av[i].id == id) return &s->av[i];
    return NULL;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "avframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 240;
    char path[512];

    build_defs();
    build_room();
    build_furn();

    uint8_t look_of[NAV];
    ms_av_scene_reset(&scene);
    for (int i = 0; i < NAV; i++) {
        look_of[i] = (uint8_t)(i & 3);
        ms_av_t *a = ms_av_add(&scene, &defs[look_of[i]], 0, 0, 0);
        if (!a) return 1;
        a->id = (uint8_t)i;
        a->visible = 1;
        a->priority = 0;
    }

    static const int swap_f[4] = { 40, 100, 160, 215 };
    static const int swap_id[4] = { 1, 4, 6, 2 };

    long tests_c = 0, tests_n = 0, hits_c = 0, hits_n = 0;
    unsigned oam_c = 0, oam_n = 0;
    unsigned hits_cache = 0, max_comps = 0;
    int identical = 0;

    for (int f = 0; f < nframes; f++) {
        for (int k = 0; k < 4; k++) {
            if (f != swap_f[k]) continue;
            const int id = swap_id[k];
            look_of[id] = (uint8_t)((look_of[id] + 1) & (LOOKS - 1));
            ms_av_t *a = find_id(&scene, id);
            if (a) a->def = &defs[look_of[id]];
            printf("  f%3d outfit swap: avatar %d -> look %c\n", f, id, (char)('A' + look_of[id]));
        }
        for (unsigned i = 0; i < scene.n; i++) {
            ms_av_t *a = &scene.av[i];
            int ax, ay;
            pose(a->id, f, &ax, &ay);
            a->x = (int16_t)ax;
            a->y = (int16_t)ay;
            a->facing = facing_of(a->id, f);
            a->lod = (ay < 112) ? 1 : 0;
        }
        ms_av_sort(&scene);

        frame(&ppu_a, &scene, 0, fb);
        oam_c = ppu_a.oam_count;
        tests_c += ppu_a.stat_spr_tests;
        hits_c += ppu_a.stat_spr_hits;
        if (scene.frame_comps > max_comps) max_comps = scene.frame_comps;
        hits_cache += scene.frame_hits;

        snprintf(path, sizeof path, "%s/f%04d.ppm", out, f);
        write_ppm(path);

        frame(&ppu_b, &scene, 1, fbn);
        oam_n = ppu_b.oam_count;
        tests_n += ppu_b.stat_spr_tests;
        hits_n += ppu_b.stat_spr_hits;
        if (memcmp(fb, fbn, sizeof fb) == 0) identical++;
    }

    printf("avatar gate: %d avatars, %d looks, %d frames, %dx%d\n", NAV, LOOKS, nframes, W, H);
    printf("OAM entries/frame  composite: %u (8 avatars + 8 shadows + %d furniture)   naive: %u (64 layers + 8 + %d)   cap %u\n",
           oam_c, NFURN, oam_n, NFURN, (unsigned)MS_MAX_SPRITES);
    printf("sprite tests/frame composite %.0f  naive %.0f  (%.1fx)\n",
           (double)tests_c / nframes, (double)tests_n / nframes, (double)tests_n / (double)tests_c);
    printf("sprite hits/frame  composite %.0f  naive %.0f\n", (double)hits_c / nframes, (double)hits_n / nframes);
    printf("cache: %u composites over %d frames (max %u in one frame), %u cache hits\n",
           (unsigned)scene.composites, nframes, max_comps, hits_cache);
    printf("frames identical composite vs naive: %d of %d\n", identical, nframes);
    printf("host ms/frame (advisory): emit c %.3f n %.3f   render c %.3f n %.3f\n",
           t_emit_c / nframes, t_emit_n / nframes, t_render_c / nframes, t_render_n / nframes);
    return 0;
}
