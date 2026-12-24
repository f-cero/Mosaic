/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_render.h: the picture processor. Targets a register file and
 * scans out RGB565. Software PPU: tile backgrounds, OAM sprites, affine
 * layers, palettes, colour math, mosaic, brightness, QFA upscale.
 * Reference behaviour extracted from the ESP-16 / PPU-16 contract. */
#ifndef MOSAIC_MS_RENDER_H
#define MOSAIC_MS_RENDER_H
#include "mosaic/ms_limits.h"
#include "mosaic/ms_types.h"

/* PLAT-065: one scanline of a per-scanline affine plane (a ground plane).
 * With cx = x - width/2:  u = u0 + (du * cx >> 16),  v = v0 + (dv * cx >> 16).
 * du/dv are the texels the row advances per screen pixel (16.16), u0/v0 the
 * texel at the centre column. du == 0 && dv == 0 marks a row with no ground
 * on it (the sky above the horizon). */
typedef struct { ms_fix du, u0, dv, v0; } ms_affine_row_t;

typedef enum {
    MS_MODE_TEXT = 0,   /* 2 x 4bpp tile BGs + sprites            */
    MS_MODE_RICH,       /* 8bpp BG + 4bpp BG + sprites            */
    MS_MODE_AFFINE,     /* 1 affine + 1 tile BG + sprites         */
    MS_MODE_AFFINE2     /* 2 affine + sprites                     */
} ms_mode_t;

#define MS_OAM_FLIP_H  0x01u
#define MS_OAM_FLIP_V  0x02u
#define MS_OAM_HIDE    0x80u

typedef struct {
    const uint8_t  *tiles;      /* tile pixel data, 8x8, bpp packed      */
    const uint16_t *map;        /* map entries, 16-bit SNES packing      */
    uint8_t  bpp;               /* 2, 4 or 8                             */
    uint8_t  map_w, map_h;      /* in tiles; powers of two               */
    int16_t  scroll_x, scroll_y;
    /* PLAT-028: per-layer scroll scale, 8.8 fixed (256 = 1.0). par_on = 0 is
     * the old behaviour (scroll used as written); par_on = 1 makes the plane
     * scroll at par/256 of scroll_x/y, so a cart writes its camera once and
     * every layer scales it. Each bg layer carries its own pair. */
    uint16_t par_x, par_y;
    uint8_t  par_on;
    uint8_t  priority;          /* 0 (front) .. 3 (back)                 */
    uint8_t  enabled;
    uint8_t  mosaic;            /* 0 = off, else pixel block size        */
    uint8_t  pal_slot;          /* added to every tile's palette slot    */
                                /* (PLAT-036): a whole plane moves bank  */
    uint8_t  map_raw;           /* 1 = entries are raw 16-bit tile indices
                                 * (video layer, MVID F_MAPRAW); 0 = SNES
                                 * packing (10-bit tile | 3-bit pal slot) */
    const int16_t *line_scroll_x; /* optional 240-entry raster table     */
    const int16_t *line_scroll_y;
    /* PLAT-065: a per-scanline affine plane — one ms_affine_row_t per screen
     * row, NULL = the layer's single matrix (ppu->mat[layer]). Used instead of
     * the matrix in the affine modes; a zeroed ms_bg_t is NULL. */
    const ms_affine_row_t *aff_rows;
} ms_bg_t;

/* Background palette index for one pixel (PLAT-036). The tile's own slot comes
 * out of the map entry; the plane's `pal_slot` is added on top, so two planes
 * sharing a tileset can sit in different banks. One add per pixel, and the whole
 * of "per-plane palette swap". */
static inline unsigned ms_bg_pal_index(const ms_bg_t *bg, unsigned map_slot, unsigned idx)
{
    if (bg->bpp == 8) return idx & 0xFFu;
    if (bg->bpp == 4) return (((map_slot & 0xFu) + bg->pal_slot) & 0xFu) * 16u + (idx & 0xFu);
    return (((map_slot & 0x3Fu) + bg->pal_slot) & 0x3Fu) * 4u + (idx & 0x3u);
}

typedef struct {
    int16_t  x, y;              /* top-left, screen space                */
    uint8_t  w, h;              /* 8..64, multiples of 8                 */
    uint8_t  bpp;               /* 4 or 8                                */
    uint8_t  pal_slot;          /* 4bpp: 16-colour slot in sprite bank   */
    uint8_t  priority;          /* 0 front .. 3 back                     */
    uint8_t  flags;             /* MS_OAM_*                              */
    int8_t   affine;            /* matrix index or -1                    */
    /* PLAT-066: per-sprite depth scale — the sampling step through the sprite
     * in 16.16: 0 = off (1:1), 0x10000 = 1:1, 0x20000 = drawn half size,
     * 0x8000 = drawn double. A distinct primitive: uses no matrix slot.
     * Ignored when `affine` names a matrix (the matrix wins). */
    uint32_t zoom;
    const uint8_t *tiles;       /* NULL -> ppu.spr_tiles                 */
} ms_oam_t;

typedef struct { ms_fix a, b, c, d; } ms_matrix_t;

typedef struct {
    uint16_t backdrop;          /* RGB565                                */
    uint8_t  brightness;        /* 0..16, 16 = normal                    */
    uint8_t  mosaic;
    uint8_t  color_math;        /* 0 add, 1 sub, 2 add-half, 3 sub-half  */
    ms_fix   math_factor;       /* 0..1                                  */
} ms_ppu_fx_t;

/* PLAT-086: the text plane (docs/63). A 2bpp tile plane over the game,
 * composited after bg[] and before the sprites and ranked 0..3 like a sprite:
 * over every tile layer, under a sprite of the same priority. Its map entries
 * are tile (0..8191) | slot << 13; tiles come from the bound FNT1 font. Set up
 * by ms_text_bind; ignored (costs nothing) while disabled. */
#define MS_TEXT_PLANE_W 64u     /* the text plane's map: 64x32 cells (40x30 visible)   */
#define MS_TEXT_PLANE_H 32u
typedef struct {
    const uint8_t  *tiles;       /* font tiles, 2bpp 8x8, 16 B/tile              */
    const uint16_t *map;         /* 64x32 cells: tile | slot << 13               */
    int16_t  scroll_x, scroll_y; /* pixels (marquee)                             */
    uint16_t wave_phase;         /* 8.8 turns                                    */
    uint8_t  enabled;
    uint8_t  priority;           /* 0 front .. 3 back                            */
    uint8_t  outline;            /* 1-px ring around ink (palette index 3)       */
    uint8_t  bold;               /* 1-px double strike                           */
    uint8_t  wave_amp;           /* 0..15 px per-scanline sine shift; 0 = off    */
    uint8_t  wave_shift;         /* 3..7: wavelength = 1 << shift px             */
} ms_text_plane_t;

typedef struct {
    ms_mode_t   mode;
    uint16_t    width, height;  /* 320x240 or 160x120 (QFA)              */
    uint16_t    pal_bg[MS_PAL_ENTRIES];
    uint16_t    pal_spr[MS_PAL_ENTRIES];
    const uint8_t *spr_tiles;   /* default sprite tileset                */
    ms_bg_t     bg[MS_MAX_BG];
    ms_text_plane_t text;       /* PLAT-085/086: the text plane (ms_text.h)            */
    ms_text_plane_t text_top;   /* PLAT-063 labels: overlay plane, after sprites, on top */
    ms_oam_t    oam[MS_MAX_SPRITES];
    uint16_t    oam_count;
    ms_matrix_t mat[MS_MAX_MATRICES];
    ms_ppu_fx_t fx;
    uint32_t    frame;
    /* Per-frame work counters (PLAT-004). Not a profiler and not a guess: the
     * renderer increments them as it goes, so they are exactly the pixels it
     * looked at and the pixels it wrote. The caller zeroes them per frame. */
    uint32_t    stat_bg_px;      /* background pixels scanned                */
    uint32_t    stat_spr_tests;  /* sprite pixels tested for coverage        */
    uint32_t    stat_spr_hits;   /* sprite pixels that had a non-zero index  */
    uint32_t    stat_rows;       /* scanlines rendered                       */
} ms_ppu_t;

void ms_ppu_reset(ms_ppu_t *ppu, ms_mode_t mode, uint16_t w, uint16_t h);
/* Render one frame to `fb` (w*h RGB565, stride = w). */
void ms_ppu_render(ms_ppu_t *ppu, uint16_t *fb);
/* PLAT-065: fill rows[0..h-1] for a ground plane seen by a camera at height
 * `eye` (px, 16.16) with focal length `focal` (px, 16.16; 160 is a 90 degree
 * horizontal field at 320 wide), looking at screen row `horizon`. `cam_u` and
 * `cam_v` are the texels under the camera (16.16); cos_y/sin_y (16.16) yaw the
 * plane about the vertical axis (65536,0 = no rotation). Rows above the
 * horizon come out empty (du = dv = 0). z = eye * focal / dy at row y, so
 * the far rows sample more texels per pixel — that is the perspective. */
void ms_ground_rows(ms_affine_row_t *rows, int h, int horizon, ms_fix focal,
                    ms_fix eye, ms_fix cam_u, ms_fix cam_v,
                    ms_fix cos_y, ms_fix sin_y);

/* PLAT-066: the sampling step that draws a sprite `focal / depth` of its native
 * size at a camera depth (both 16.16 px). Writes o->zoom and returns it;
 * depth <= 0 writes 0 (off). Clamped to 1/16 .. 128 source px per screen px. */
uint32_t ms_oam_depth_zoom(ms_oam_t *o, ms_fix depth, ms_fix focal);

/* QFA: expand 160x120 2x into 320x240. optional scratch receives the unscaled frame when provided. */
void ms_ppu_render_qfa(ms_ppu_t *ppu, uint16_t *fb, uint16_t *scratch);

#endif
