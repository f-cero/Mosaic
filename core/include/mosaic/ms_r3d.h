/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_r3d.h: the 3D layer, in integers.
 *
 * What this is: walls, a floor, a ceiling and billboards, rendered into an
 * RGB565 buffer at 320x240, from a grid, using `ms_cam` for every projection and
 * `ms_cull` for how far to draw. It is the engine port of `tools/bench3d.c`,
 * which measured the idea on a host in doubles; this is the version a cart runs.
 *
 * Three decisions worth knowing before reading the code:
 *
 * 1. EVERY projection is ms_cam's. Walls, floor edges and billboards all go
 *    through the same two routines, so the layer cannot disagree with the camera
 *    about where a thing is -- which is the failure that makes a 3D game feel
 *    wrong without an obvious bug. It costs two divides per wall column, which
 *    the camera's design already assumed.
 *
 * 2. The buffer starts as the FOG COLOUR, not black. `ms_cull` guarantees it
 *    never draws past a distance where fog is opaque, so anything culled is
 *    already the fog colour; clearing to that colour makes "not drawn" and
 *    "fogged out" the same pixels and there is no boundary to see. Clearing to
 *    black would draw a black void behind the fog, which is the artifact.
 *
 * 3. Texture coordinates along a vertical wall are interpolated linearly in
 *    screen space. For a straight vertical edge that is exact in the geometry;
 *    the texel spacing is slightly off when the camera is pitched hard, because
 *    perspective is not affine along the line. Every renderer of this class makes
 *    the same approximation, and the error only exists at the far end of a steep
 *    look, where fog is doing the work.
 */
#ifndef MOSAIC_MS_R3D_H
#define MOSAIC_MS_R3D_H
#include "mosaic/ms_types.h"
#include "mosaic/ms_cam.h"
#include "mosaic/ms_cull.h"
#include "mosaic/ms_mat.h"

#define MS_R3D_W       320
#define MS_R3D_H       240
#define MS_R3D_MAXDIM  96       /* cells per side; 96*96 bytes of map    */
#define MS_R3D_TEXDIM  64       /* texels per side, 8bpp                 */
#define MS_R3D_MAXTEX  16       /* named surfaces, and their palettes    */
#define MS_R3D_MAXPAL  MS_MAT_MAX

/* A wall that is not a grid cell -- see the `seg` field of ms_r3d_world_t and
 * docs/54. Endpoints are on the floor; the wall rises `h` from y=0. */
typedef struct ms_r3d_seg {
    ms_fix x0, z0, x1, z1;   /* endpoints, world px, 16.16              */
    ms_fix h;                /* height; 0 means the world's wall_h      */
    ms_fix u0;               /* texel coordinate at (x0,z0), 16.16 px   */
    uint8_t tex;
    ms_fix y0;                   /* height of the base, px (hills)         */
} ms_r3d_seg_t;

/* The circuit's road surface -- a closed ribbon of chords laid over the floor
 * (PLAT-075). A grid cell cannot carry a road: the cell is axis-aligned and 8 px
 * long, so a road edge that runs at an angle steps in 8 px blocks, which is the
 * same defect the segment walls removed for barriers. The ribbon is the DRAWN
 * model; the grid stays the simulation model, exactly as docs/54 argues.
 *
 * The texture is sampled with u ACROSS the road and v ALONG the arc, so kerbs,
 * edge lines and centre dashes follow the circuit. Sampling it in world space
 * instead would paint the markings along world z, which is what made the last
 * demo read as "a straight road with a curve drawn next to it": the floor had no
 * direction in it that could turn.
 *
 * `half` is half the road's width in px; u maps -half..+half onto 0..TEXDIM. */
typedef struct ms_r3d_chord {
    ms_fix lx, lz, rx, rz;       /* the two edges at the near end            */
    ms_fix lx1, lz1, rx1, rz1;   /* ... and at the far end                   */
    ms_fix cx, cz;               /* centre at the near end                   */
    ms_fix tx, tz;               /* unit tangent                             */
    ms_fix s0;                   /* arc length at the near end, px           */
    ms_fix len;                  /* arc length of the chord, px              */
    ms_fix cy, cy1;              /* height of the road at each end, px     */
    ms_fix roll;                 /* left edge higher than right, px, + = left
                                  * up (PLAT-080: a banked cross-section)  */
} ms_r3d_chord_t;

typedef struct ms_r3d_track {
    uint16_t n;
    const ms_r3d_chord_t *c;
    uint8_t  tex;
    /* Averaged copies of the same surface, 2x / 4x / 8x / 16x ALONG V ONLY
     * (PLAT-076). The chain has to reach 16x because a road marking is a 16 px
     * stripe: a 2x box of a 16-on/16-off wave is an 8-on/8-off wave, which is the
     * same stripe seen at half the sample rate -- the period survives and the
     * aliasing survives with it. Only when the box covers the stripe does the
     * marking collapse to the grey it averages to. NULL = level absent. */
    uint8_t  tex2, tex4, tex16;
    uint16_t half;
} ms_r3d_track_t;

/* A world is a grid of wall ids plus the textures and palette they name.
 * 0 is empty. Ids 1..n_wall-1 are walls; `tex[]` holds n_tex surfaces of
 * TEXDIM x TEXDIM bytes, and `pal[]` is 256 RGB565 entries. */
typedef struct {
    uint16_t w, h;
    uint8_t  cell[MS_R3D_MAXDIM * MS_R3D_MAXDIM];
    uint8_t  n_wall;                /* wall ids in use, 1..n_wall-1        */
    uint8_t  floor_id, ceil_id;     /* texture ids for the two planes      */
    ms_fix   wall_h;                /* wall height, world px, 16.16        */
    ms_fix   eye_h;                 /* eye height above the floor, 16.16   */
    uint8_t  n_tex;
    const uint8_t  *tex;            /* n_tex * TEXDIM * TEXDIM             */
    /* The palette bank, n_pal * 256 entries of RGB565, and which palette each
     * texture reads through. Two textures with identical 8bpp content and
     * different palettes are two materials that cost one texture between them --
     * which is how a scene gets twenty distinguishable things into 4 KiB. */
    const uint16_t *pal;
    uint8_t   n_pal;
    uint8_t   tex_pal[MS_R3D_MAXTEX];

    /* Optional sky backdrop (PLAT-071). NULL means the old behaviour: a row that
     * looks up draws nothing and the fog clear shows through.
     *
     * `sky` is RGB565, `sky_w` x `sky_h`, and **rows are even in elevation**, not
     * in screen y. The row for a given screen line is derived from that line's
     * own ray every frame, so pitching the camera moves the horizon by geometry
     * rather than by an offset someone has to keep in sync. `sky_w` must be a
     * power of two so the sampling wraps with a mask: a panorama is a cylinder
     * and its seam is the one place a sky cannot have a visible join.
     *
     * `sky_lo` / `sky_hi` are the elevation of the first and last row in
     * 1/65536 turns. They are the vertical scale knob: the same picture stored in
     * 64 rows and in 32 rows is 1x and 2x vertical resolution over the same arc,
     * with no second code path. */
    const uint16_t *sky;
    uint16_t  sky_w, sky_h;
    int32_t   sky_lo, sky_hi;

    /* Optional walls that are not grid cells (PLAT-072). The grid is the
     * SIMULATION model -- collision, AI, the far-plane walk -- and a wall face in
     * it is axis-aligned and one cell long, so a barrier that curves along z
     * jumps sideways 8 px every time the curve crosses a cell boundary. That jump
     * is in world space, so no amount of interpolating the projected top edge
     * removes it: it reads as a staircase.
     *
     * A segment is the DRAWN model: two points on the floor, a height and a
     * texture, at any angle. Per screen column the ray is intersected with each
     * segment's line and the nearest wins against whatever the grid already
     * wrote, so a diagonal barrier is exact per column rather than approximated
     * per cell.
     *
     * Mode 7 separated the same two things for the same reason: the course was a
     * grid of tiles for the game logic, and the picture was a texture whose edges
     * could go anywhere. See docs/54.
     *
     * `u0` is the texel coordinate at the segment's first endpoint, so a chain of
     * segments can carry one continuous texture instead of restarting it at every
     * join. `h` of 0 means the world's wall height. */
    uint8_t  n_seg;
    const struct ms_r3d_seg *seg;
    const ms_r3d_track_t *track;          /* road ribbon, or NULL */
} ms_r3d_world_t;

/* Per-frame work counters (PLAT-004), the same currency the PPU uses. */
typedef struct {
    uint32_t cols;        /* wall columns stepped                          */
    uint32_t planes;      /* floor/ceiling texels written                  */
    uint32_t sprite_px;   /* billboard texels written                      */
    uint32_t occluded;    /* billboard texels rejected by a wall           */
    uint32_t spr_culled;  /* billboards a wall covered entirely: no pixel  */
    uint32_t sky;         /* backdrop pixels: the rows nothing else covered */
    uint32_t fill;        /* every pixel written, in any pass              */
} ms_r3d_stat_t;

typedef struct {
    ms_r3d_world_t w;
    /* per-column depth, 16.16 px, for billboard occlusion -- the same quantity
     * ms_cam reports as `depth`, so the two can be compared without converting. */
    ms_fix depth[MS_R3D_W];
    /* The top screen row the wall in this column covers. Depth alone says "a
     * wall stands between you and this texel" and clips the WHOLE column, so a
     * palm standing behind a waist-high barrier lost its fronds to a wall it was
     * taller than. The two together say "a wall stands between you and this
     * texel, and only from this row down". */
    uint16_t wtop[MS_R3D_W];
    ms_r3d_stat_t st;
} ms_r3d_t;

void ms_r3d_init(ms_r3d_t *r, const ms_r3d_world_t *w);
void ms_r3d_stat_reset(ms_r3d_t *r);

/* What a frame may show, and how far the DDA is allowed to walk before giving
 * up. `max_dist` is a safety, not a look setting: the emitted far plane is always
 * closer than it in any scene that fills the budget. */
typedef struct {
    uint16_t max_items;
    uint32_t max_px;
    uint8_t  fade;
    ms_fix   max_dist;
} ms_r3d_cfg_t;

/* A billboard. `size` is its world width in px (16.16); the height follows,
 * because every sprite in this engine is square.
 *
 * Transparency is per OBJECT, one level for the whole thing, blended toward
 * whatever is already in the buffer -- the floor, a wall, or a farther billboard,
 * already fogged and already composited. There is no per-texel alpha and no soft
 * edge: a texel of palette index 0 is transparent, every other index is that
 * object's colour. Four bits of silhouette quality is not what a 320x240 screen is
 * short of; a dissolve is.
 *
 * `alpha` is opacity in 32nds, and 0 means "unset", which the renderer treats as
 * fully opaque -- the convention ms_cull uses for max_items, so a zeroed struct is
 * a solid sprite rather than an invisible one. There is therefore no way to ask for
 * 0/32: a caller that wants nothing does not submit it. */
typedef struct {
    ms_fix  x, y, z;
    ms_fix  size;
    uint8_t tex;
    uint8_t alpha;
    /* Contact shadow (PLAT-077): 0 = none, else its strength in 32nds. The
     * renderer darkens a soft ellipse on the ground under the card's base --
     * the point (x, y - size/2, z) -- after the ground and the walls are in
     * and before any billboard is painted, so a figure stands on the road
     * instead of hovering over it. */
    uint8_t shadow;
} ms_r3d_sprite_t;

/* Draw one frame. `fb` is W*H RGB565, stride W. `fog` is the colour the buffer is
 * cleared to and the colour fog blends toward: they must be the same value or
 * the cull's guarantee does not hold. `out`, when given, receives the cull's
 * decision -- objects drawn, the far plane it reached, the fill it spent -- so a
 * caller can assert on the frame instead of guessing from the picture. */
void ms_r3d_frame(ms_r3d_t *r, const ms_cam_t *cam, const ms_r3d_cfg_t *cfg,
                  const ms_r3d_sprite_t *spr, int n_spr, uint16_t *fb, uint16_t fog,
                  ms_cull_res_t *out);

/* How much of a 320x240 frame the last render wrote, in percent. Overdraw is the
 * number the fill budget is actually about: 100 % means every pixel once. */
unsigned ms_r3d_overdraw(const ms_r3d_t *r);

#endif
