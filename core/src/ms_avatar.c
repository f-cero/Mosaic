/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_avatar.c: paper-doll avatars under the OAM cap (PLAT-068). */
#include "mosaic/ms_avatar.h"
#include <string.h>

#define CW  MS_AV_CELL_W
#define CH  MS_AV_CELL_H
#define WT  (CW >> 3)

/* 0 down, 1 left, 2 up; 3 right is the side view (1) mirrored by OAM FLIP_H. */
static unsigned view_of(uint8_t facing)
{
    if (facing == 3) return 1u;
    return facing < MS_AV_VIEWS ? (unsigned)facing : 0u;
}

void ms_av_put(uint8_t *cell, const uint8_t *px, int w, int h, int ox, int oy)
{
    if (!cell || !px || w <= 0 || h <= 0) return;
    for (int y = 0; y < h; y++) {
        const int cy = oy + y;
        if (cy < 0 || cy >= CH) continue;
        const int ty = cy >> 3, ry = cy & 7;
        for (int x = 0; x < w; x++) {
            const int cx = ox + x;
            if (cx < 0 || cx >= CW) continue;
            const uint8_t v = px[y * w + x];
            if (!v) continue;
            /* tile order: tile (cx>>3, cy>>3), 64 bytes per 8x8 tile at 8bpp */
            cell[((ty * WT + (cx >> 3)) << 6) + (ry << 3) + (cx & 7)] = v;
        }
    }
}

static uint32_t fnv(uint32_t h, uint32_t v)
{
    h ^= v;
    h *= 16777619u;
    return h;
}

uint32_t ms_av_key(const ms_av_def_t *def, uint8_t facing, uint8_t lod)
{
    if (!def) return 0;
    const unsigned view = view_of(facing);
    uint32_t h = 2166136261u;
    unsigned n = def->n;
    if (n > MS_AV_LAYERS) n = MS_AV_LAYERS;
    h = fnv(h, (uint32_t)(n | (lod ? 0x100u : 0u) | (view << 9)));
    for (unsigned i = 0; i < n; i++) {
        const ms_av_layer_t *L = &def->layer[i];
        const uintptr_t a = (uintptr_t)L->px[view];
        h = fnv(h, (uint32_t)(a & 0xFFFFFFFFu));
        h = fnv(h, (uint32_t)(((uint64_t)a >> 32) ^ ((uint32_t)L->tag << 8) ^ L->lod));
    }
    return h;
}

int ms_av_compose(uint8_t *cell, const ms_av_def_t *def, uint8_t facing, uint8_t lod)
{
    if (!cell || !def) return 0;
    memset(cell, 0, MS_AV_CELL_BYTES);
    const unsigned view = view_of(facing);
    unsigned n = def->n;
    if (n > MS_AV_LAYERS) n = MS_AV_LAYERS;
    for (unsigned i = 0; i < n; i++) {
        const ms_av_layer_t *L = &def->layer[i];
        if (lod && L->lod) continue;                  /* detail layer dropped */
        const uint8_t *p = L->px[view];
        if (!p) continue;                             /* absent in this view  */
        for (size_t k = 0; k < MS_AV_CELL_BYTES; k++)
            if (p[k]) cell[k] = p[k];                 /* zero is transparent  */
    }
    int px = 0;
    for (size_t k = 0; k < MS_AV_CELL_BYTES; k++) px += cell[k] != 0;
    return px;
}

void ms_av_scene_reset(ms_av_scene_t *s)
{
    if (s) memset(s, 0, sizeof *s);
}

ms_av_t *ms_av_add(ms_av_scene_t *s, const ms_av_def_t *def, int x, int y, uint8_t facing)
{
    if (!s || s->n >= MS_AV_OCCUPANTS) return NULL;
    ms_av_t *a = &s->av[s->n];
    memset(a, 0, sizeof *a);
    a->def = def;
    a->x = (int16_t)x;
    a->y = (int16_t)y;
    a->facing = facing;
    a->id = s->n;
    s->n++;
    return a;
}

void ms_av_swap(ms_av_scene_t *s, int i, int j)
{
    if (!s || i < 0 || j < 0 || i >= (int)s->n || j >= (int)s->n || i == j) return;
    ms_av_t ta = s->av[i];
    s->av[i] = s->av[j];
    s->av[j] = ta;
    ms_av_cell_t tc = s->cell[i];
    s->cell[i] = s->cell[j];
    s->cell[j] = tc;
}

void ms_av_sort(ms_av_scene_t *s)
{
    if (!s) return;
    for (int i = 1; i < (int)s->n && i < (int)MS_AV_OCCUPANTS; i++) {
        for (int j = i; j > 0; j--) {
            const ms_av_t *a = &s->av[j - 1], *b = &s->av[j];
            if (a->y < b->y || (a->y == b->y && a->x <= b->x)) break;
            ms_av_swap(s, j - 1, j);
        }
    }
}

int ms_av_emit(ms_av_scene_t *s, ms_ppu_t *ppu)
{
    if (!s || !ppu) return 0;
    s->frame_comps = 0;
    s->frame_hits = 0;
    s->frame_oam = 0;
    s->dropped = 0;
    int written = 0;
    for (unsigned i = 0; i < s->n && i < MS_AV_OCCUPANTS; i++) {
        ms_av_t *a = &s->av[i];
        ms_av_cell_t *c = &s->cell[i];
        if (!a->visible || !a->def) continue;
        const uint32_t key = ms_av_key(a->def, a->facing, a->lod);
        if (!c->valid || c->key != key) {
            c->px = (uint16_t)ms_av_compose(c->cell, a->def, a->facing, a->lod);
            c->key = key;
            c->valid = 1;
            s->frame_comps++;
            s->composites++;
        } else {
            s->frame_hits++;
        }
        if (ppu->oam_count >= MS_MAX_SPRITES) { s->dropped++; continue; }
        ms_oam_t *o = &ppu->oam[ppu->oam_count++];
        memset(o, 0, sizeof *o);
        o->x = a->x;
        o->y = a->y;
        o->w = MS_AV_CELL_W;
        o->h = MS_AV_CELL_H;
        o->bpp = 8;
        o->priority = a->priority & 3u;
        o->flags = (a->facing == 3) ? MS_OAM_FLIP_H : 0;
        o->affine = -1;
        o->zoom = 0;
        o->tiles = c->cell;
        written++;
        s->frame_oam++;
    }
    return written;
}
