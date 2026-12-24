/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_avatar.h: paper-doll avatars under the OAM cap (PLAT-068 / OH-002).
 *
 * Open House's avatar is eight paper-doll layers (body, legs, torso, hair,
 * coat, hat, accessory, held) in four facings. Eight occupants that each spent
 * one OAM entry per layer would take 64 of the 128 entries before a single
 * chair, shadow or name plate is drawn. This module collapses an avatar to ONE
 * entry: the layers are composited into a 64x64 8bpp cell (the PPU's sprite
 * currency: 64 bytes per 8x8 tile, row-major tiles), and that cell is the
 * sprite.
 *
 *   ms_av_put      linear image -> cell (tile order), for authoring layers.
 *   ms_av_compose  layers -> one cell. Byte-wise: a non-zero texel of a later
 *                  layer overwrites; zero is transparent. No coordinates, so
 *                  no offsets to get wrong. `lod` 1 drops the detail layers
 *                  (layer.lod != 0) — the 4-layer distance LOD.
 *   ms_av_key      signature of (facing, lod, layer images, tags). The facing
 *                  is the VIEW: 0 down, 1 side, 2 up — facing 3 (right) is the
 *                  side view mirrored by MS_OAM_FLIP_H, so it shares the cell.
 *   ms_av_emit     once per frame: refresh each visible avatar's cached cell
 *                  when its key changed, then append one OAM entry per avatar
 *                  (bpp 8, w=h=64, tiles = the cell) at ppu->oam_count.
 *
 * The cell belongs to its occupant and travels with it through ms_av_sort
 * (y-ascending: the lowest on screen is drawn last, i.e. in front). An outfit
 * swap is `av->def = &other_look` or a layer tag change: the key changes, the
 * cell is recomposited on the next ms_av_emit, nothing is reloaded.
 *
 * RAM: sizeof(ms_av_scene_t) is 8 cells x 4 KiB + the avatars ~ 33 KiB.
 * A cart that wants smaller avatars can shrink MS_AV_CELL_W/H (multiples of 8)
 * before including this header; compose is byte-wise and does not care.
 */
#ifndef MOSAIC_MS_AVATAR_H
#define MOSAIC_MS_AVATAR_H
#include "mosaic/ms_types.h"
#include "mosaic/ms_render.h"

#ifndef MS_AV_CELL_W
#define MS_AV_CELL_W 64
#endif
#ifndef MS_AV_CELL_H
#define MS_AV_CELL_H 64
#endif
#define MS_AV_CELL_BYTES ((size_t)MS_AV_CELL_W * (size_t)MS_AV_CELL_H)

#define MS_AV_LAYERS    8u   /* paper-doll layers per avatar (OH-003)         */
#define MS_AV_LOD_CORE  4u   /* good practice: layers 0..3 have lod 0         */
#define MS_AV_VIEWS     3u   /* images per layer: 0 down, 1 side (left), 2 up */
#define MS_AV_OCCUPANTS 8u   /* avatars on screen at once (OH-002)            */

/* One layer. `px[v]` is a cell (MS_AV_CELL_W x MS_AV_CELL_H, tile order, 0 =
 * transparent) for view v, or NULL = the layer does not show in that view.
 * `lod` 1 = detail layer, dropped when the avatar is far. `tag` is an
 * appearance tag: any change to it (or to a px pointer) re-composites. */
typedef struct {
    const uint8_t *px[MS_AV_VIEWS];
    uint16_t tag;
    uint8_t  lod;
} ms_av_layer_t;

/* A look: layers in draw order (layer[0] first, layer[n-1] on top). */
typedef struct {
    ms_av_layer_t layer[MS_AV_LAYERS];
    uint8_t n;
} ms_av_def_t;

/* The cached composite for one occupant. */
typedef struct {
    uint8_t  cell[MS_AV_CELL_BYTES];  /* 8bpp, tile order, 0 = transparent    */
    uint32_t key;                     /* what the cell currently holds         */
    uint16_t px;                      /* opaque texels in it                   */
    uint8_t  valid;
} ms_av_cell_t;

typedef struct {
    const ms_av_def_t *def;
    int16_t  x, y;        /* screen position of the cell's top-left           */
    uint8_t  facing;      /* 0 down, 1 left, 2 up, 3 right (= 1, flipped)     */
    uint8_t  lod;         /* 0 = all layers, 1 = core layers only             */
    uint8_t  priority;    /* OAM priority 0..3                                */
    uint8_t  visible;
    uint8_t  id;          /* caller tag; travels through ms_av_sort           */
} ms_av_t;

typedef struct {
    ms_av_t      av[MS_AV_OCCUPANTS];
    ms_av_cell_t cell[MS_AV_OCCUPANTS];
    uint8_t  n;
    uint32_t composites;   /* cells composited since reset                  */
    uint32_t frame_comps;  /* ms_av_emit: cells composited this frame       */
    uint32_t frame_hits;   /* ms_av_emit: avatars that reused their cell    */
    uint16_t frame_oam;    /* ms_av_emit: entries written                   */
    uint8_t  dropped;      /* ms_av_emit: visible avatars with no OAM slot  */
} ms_av_scene_t;

/* Linear w x h image -> cell at (ox, oy). Zero texels are skipped (leave a
 * hole); anything outside the cell is clipped. */
void ms_av_put(uint8_t *cell, const uint8_t *px, int w, int h, int ox, int oy);

/* Layers -> one cell (cleared first). Returns the opaque texel count. */
int ms_av_compose(uint8_t *cell, const ms_av_def_t *def, uint8_t facing, uint8_t lod);

/* Signature of what a composite would contain. facing 1 and 3 share the key. */
uint32_t ms_av_key(const ms_av_def_t *def, uint8_t facing, uint8_t lod);

void ms_av_scene_reset(ms_av_scene_t *s);
/* Append an occupant (invisible after add; set visible = 1). NULL when full. */
ms_av_t *ms_av_add(ms_av_scene_t *s, const ms_av_def_t *def, int x, int y, uint8_t facing);
/* Swap two occupants AND their cells — cache stays with the avatar. */
void ms_av_swap(ms_av_scene_t *s, int i, int j);
/* Insertion sort by y then x: far (top of screen) first, near drawn last. */
void ms_av_sort(ms_av_scene_t *s);

/* Refresh the cache and append one OAM entry per visible avatar to ppu->oam
 * starting at ppu->oam_count. Stops (and counts `dropped`) at MS_MAX_SPRITES.
 * Returns the entries written. */
int ms_av_emit(ms_av_scene_t *s, ms_ppu_t *ppu);

#endif
