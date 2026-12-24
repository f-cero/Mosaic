# 66 — Per-scanline affine ground plane (PLAT-065) and per-sprite depth scale (PLAT-066)

Full Send's gate was two questions with one answer between them: can the console
draw a perspective floor and seven opponents that shrink with distance, at
320×240 and 60 fps? The PPU had an affine mode in spec since the start and no
shipped picture ever used it; the sprite side had a 16-entry shared matrix
table and nothing to say what a *depth* is.

## PLAT-065 — the ground plane is one row per scanline

A Mode 7 floor is an affine sample whose parameters change with the scanline:
far rows cover more texels per screen pixel, near rows fewer. `ms_bg_t` gains

    const ms_affine_row_t *aff_rows;      /* NULL = the layer's single matrix */

and `ms_affine_row_t` is one row's map:

    typedef struct { ms_fix du, u0, dv, v0; } ms_affine_row_t;
    u = u0 + (du * cx >> 16)      v = v0 + (dv * cx >> 16)      cx = x - width/2

`du, dv` are the texels a row advances per screen pixel (16.16); `u0, v0` the
texel at the centre column. A row with `du == 0 && dv == 0` is sky (nothing is
drawn). In the affine modes `bg_scanline` uses `aff_rows[y]` when the pointer is
set and the old single `ppu->mat[layer]` when it is not — so a zeroed `ms_bg_t`
and every cart that existed before behave exactly as they did. Outside the
affine modes `aff_rows` is ignored.

The cart does not author 240 rows by hand. `ms_ground_rows` derives them from a
camera:

    void ms_ground_rows(ms_affine_row_t *rows, int h, int horizon, ms_fix focal,
                        ms_fix eye, ms_fix cam_u, ms_fix cam_v,
                        ms_fix cos_y, ms_fix sin_y);

`eye` is camera height in px, `focal` the focal length in px (160 = a 90°
horizontal field at 320 wide), `cam_u/cam_v` the texel under the camera and
`cos_y/sin_y` a yaw about the vertical axis. Per row below the horizon, with
`dy = y - horizon`:

    z  = eye * focal / dy          (16.16 px along the ground)
    du =  z * cos_y / focal        dv = -z * sin_y / focal
    u0 = cam_u + z * sin_y         v0 = cam_v + z * cos_y

That is the whole perspective: `z ∝ 1/dy`, so the slope falls off with distance
and the floor converges at the horizon by geometry, not by a lookup table.

## PLAT-066 — depth scale is its own primitive, not a matrix slot

The decision the ledger asked for: raise the 16-entry matrix cap, or make a
depth-scaled sprite distinct? **Distinct primitive.** `ms_oam_t` gains

    uint32_t zoom;    /* 16.16 sampling step: 0 = off, 0x10000 = 1:1,
                         0x20000 = half size, 0x8000 = double */

sampled about the sprite's centre inside its existing w×h box: one multiply per
pixel for x, and the row's source y computed once per scanline. A sprite that
needs rotation or shear still uses `o->affine` (and when both are set the matrix
wins). `ms_oam_depth_zoom(o, depth, focal)` sets `zoom = depth / focal`, clamped
to 1/16 … 128 source px per screen px, and writes 0 for a non-positive depth.

Why not matrices: seven opponents would have taken 7 of the 16 slots for a
diagonal scale each, would have had to rewrite `ppu->mat[]` every frame, and
would have cost two multiplies per pixel in the affine path. Zoom spends no
slot, needs no table, and costs one multiply per pixel. A zeroed `ms_oam_t` has
`zoom 0`, so nothing authored before this changes.

## What was verified (2026-12-24)

`tools/fs_gate_test.c` (`mosaic_fs_gate`, 17 checks) — through the real PPU:

| area | check | evidence |
|---|---|---|
| rows | rows above the horizon are empty, every row below has a slope | rows 0..100 zero, 101..239 set |
| rows | perspective: a row 10 below the horizon covers four times the texels of one 40 below | du 209715 vs 52428 = 4× |
| rows | the slope is `z / focal` in 16.16 | du 209715 ≈ 3.2 px/px |
| rows | yaw 90°: `du == 0`, `dv < 0`, `u0 = cam_u + z`, `v0 = cam_v` | du 0 dv −209715 u0 99090432 v0 131072000 |
| rows | a yawed row keeps the same scale | du 2.2627, dv −2.2627 → \|m\|² 10.24 = 3.2² |
| pixels | rows above the horizon are backdrop (horizon row included) | row 100 = 0x18aa backdrop, row 101 = ground |
| pixels | 36 probes (6 rows × 6 columns) match the row formula recomputed in the test | 0 of 36 wrong |
| pixels | a layer without `aff_rows` keeps the single-matrix path | identity matrix, row 200 at x 160 = pal_bg[2] |
| pixels | the single-matrix path is unchanged: u advances 1 texel per pixel | every x on row 200 matches the old formula |
| pixels | `aff_rows` is ignored in a non-affine mode | rich mode render byte-identical with and without rows |
| zoom | zoom 1:1 draws identically to zoom 0 (off) | memcmp equal |
| zoom | 1:1: CA for 8 columns then CB for 8 | x100/107 CA, x108/115 CB |
| zoom | 0x20000 (half size): columns 4..11 only, boundary at x+8, 0..3 and 12..15 empty | 0822 CA CA CB CB 0822 |
| zoom | 0x8000 (double size): whole box filled | x100 CA, x115 CB, row 101 x102 CA |
| zoom | `ms_oam_depth_zoom`: focal→0x10000, 2×focal→0x20000, focal/2→0x8000, 0→0 | zoom 0 after depth 0 |
| zoom | a matrix wins over zoom | affine+zoom == affine alone, memcmp equal |
| zoom | a zeroed `ms_oam_t` is zoom 0 | zoom 0 |

`ctest` 31/31.

`tools/fs_gate_demo.c` — the gate picture: 240 frames at 320×240 in
`MS_MODE_AFFINE`: a straight road on grass with a horizon at row 96, camera eye
26 px, focal 160 px, `cam_v` advancing 6 px/frame (1440 px over the run), and
seven karts at depths 110..350 px, each placed by the projection
(`y = horizon + eye·focal/z`, `cx = lane·focal/z`) and scaled by
`ms_oam_depth_zoom` — **0 matrix slots used**. They come toward the camera and
wrap back to the distance.

Fill numbers the ledger asked for, from the run:

| measure | value |
|---|---|
| background pixels scanned / frame (PPU counter) | 76800 = 320×240, one pass a pixel |
| sprite pixels tested / frame | 1792 |
| sprite pixels written / frame | 929 |
| scanlines / frame | 240 |
| host wall time | **1.344 ms/frame** (240 frames in 322.6 ms) — advisory: this is the sandbox, not the P4 |

A 320×240 frame, perspective plane, seven depth-scaled opponents, well inside
any plausible 60 fps budget (16.7 ms) with the host figure alone. The P4 number
is a hardware measurement and stays on the board list.

## Still open

- **The ground plane has no horizon fade.** A far row samples the same tile as
  a near one unless the tile map says otherwise; a haze or distance blend is a
  cart-side palette/tile choice or a later PPU feature.
- **Zoom samples nearest, not filtered** — a half-size kart is a decimated one.
  That is the pixel-art answer; a filtered path is not built.
- **No per-scanline sprite matrix (PLAT-014).** The per-scanline machinery is
  the ground plane's; karts scale per sprite, not per row, and no game asked
  for a row-varying sprite matrix — closed as folded, not built.
- **Full Send is still a harness, not a cart.** `fs_race`/`fs_gp` draw their
  road with `ms_r3d`'s track pass; this PPU affine path is the Mode 7 route the
  ledger's item describes. Which one the cart ships on is the owner's call.
