# 67 — The shooter view: 1P/3P switch, viewmodel, one hitscan

*2026-12-24. PLAT-009, PLAT-010, PLAT-011. The gate both shooters were waiting on.*

Current Conflict's CC-002/CC-004/CC-005 and Lambda's first-person work all name
the same three things: a camera that can sit in front of or behind the shooter,
a weapon drawn over the 3D frame, and the promise that changing the camera does
not change what a shot hits. The renderer (`ms_r3d`) and the camera maths
(`ms_cam`) existed and were measured; the module that ties them into a *view*
did not. This is it: `core/include/mosaic/ms_view.h`, `core/src/ms_view.c`.

## The module

```c
ms_view_cfg_t  orbit, shoulder, eye_up, fov, ads_fov, pull_min
ms_view_pose_t x, y, z (feet), yaw, pitch, ads
ms_view_t      third, pulled, ads, orbit, aim[3], cam
```

`ms_view_cam(v, cfg, pose, world)` places `v->cam` once per frame:

- **The aim point is one value in both views**: the shooter's eye
  (`pose + eye_up`). 1P places the camera *at* it (`ms_cam_look`); 3P places the
  camera *behind and right of* it (`ms_cam_place`), looking at it. So the
  forward vector — `ms_cam_ray_centre`, the authority ray (docs/49) — is the same
  bits in both views.
- **Pull-in.** In 3P the eye is tested against the world's grid cells; if the
  cell is solid (or outside the grid — a camera cannot back out of the world),
  the orbit is bisected between `pull_min` and the full orbit in 8 steps
  (under 0.2 px of resolution) for the farthest free eye. `v->pulled` says it
  happened.
- **ADS** is `ms_view_ads(v, on)`: the lens is re-derived at `ads_fov` when it
  is set (0 = ADS off). The ray does not move.

`ms_view_toggle(v)` flips `third` — one byte, no init, no table rebuild.

`ms_view_shot(v, world, sprites, n, &hit)` resolves a shot along the authority
ray from the **aim point** (not the camera): in 1P the aim point is the eye, in
3P it is the target 48 px ahead of the eye, so both cameras cast the same ray
from the same place. It returns what was hit (`WALL`, `ACTOR`, `FLOOR`,
`CEIL`, `MISS`), the actor index, the distance and the impact point. Walls are a
2D DDA over the grid; floor and ceiling are the planes at `y = 0` and
`y = wall_h`; billboards are square cards facing the viewer.

## The viewmodel (`ms_weapon_*`)

Its own layer, drawn **last over the 3D frame with no depth test** — the thing
a software renderer draws after everything because a gun never collides with the
world.

| call | what it does |
|---|---|
| `ms_weapon_sway(s, look_dx16, look_dy16)` | the weapon lags the look; ±`MS_WEAPON_SWAY_MAX` (12 px) |
| `ms_weapon_fire(s, kick)` | sets `flash = MS_WEAPON_FLASH_FRAMES` (2) and adds `kick` to `recoil` |
| `ms_weapon_tick(s)` | decays sway and recoil by 3/4 (integer), burns one flash frame |
| `ms_weapon_draw(fb, w, h, art, s)` | the box at rest + sway − recoil, then the flash at the muzzle; 0 = transparent, clipped at the frame edge |

Art is a `w×h` byte mask + RGB565 palette, a muzzle point, and an optional flash
sprite. No matrix, no OAM slot, no PPU involvement: this is the 3D path's own
layer.

## Verified — `tools/shoot_gate_test.c` (ctest `mosaic_shoot_gate`, 27 checks)

| area | check | evidence |
|---|---|---|
| 1P | the camera is the eye, looking +Z, orbit 0 | cam (64 24 120), fwd[2] 65528 (0.99988 = `ms_cos` in Q15), orbit 0 |
| 3P | the eye is orbit behind and shoulder right of the same aim point | eye (72 24 72), target (64 24 120), pulled 0, orbit 48.0 |
| ray | 1P and 3P aim along a bit-identical ray (yaw 0.1 turn, pitch 0.05 turn) | 1P (36629 20250 50412) = 3P (36629 20250 50412) |
| shot | an actor is hit at the same actor, distance and point from both views | kind 2 actor 0 dist 40 px (1P = 3P, all six fields) |
| shot | the end wall is hit 64 px ahead, same hit from both views | kind 1 dist 64.01 px y 24 px (1P = 3P) |
| switch | the toggle frame does exactly the work of the steady frame after it | switch-frame fill 95703 cols 148 = steady 3P fill 95703 cols 148 (1P was 76961 / 1) |
| pull-in | a wall behind the player shortens the orbit; the eye lands in a free cell | pulled 1, orbit < 48 and ≥ 8, eye z in [8, 9] px |
| pull-in | nothing behind: the full orbit is used | pulled 0, orbit 48.0 |
| ADS | the lens narrows and the fov becomes `ads_fov` | hip proj 160.0 px (90°) → ADS proj 386.3 px (45°) |
| ADS | the authority ray does not move; releasing restores the hip lens | ray equal before/after; proj back to 160.0 |
| hitscan | aiming down hits the floor at y = 0 | kind 3 dist 33.9 px y 0.00 px (= 24 px / sin 45°) |
| hitscan | aiming up hits the ceiling at y = wall_h | kind 4 dist 45.3 px y 56.00 px (= 32 px / sin 45°) |
| hitscan | a look-up shot over an actor's head does not hit it | kind 4 (ceiling), no actor |
| hitscan | an actor behind the end wall is not hit: the wall stops the shot | kind 1 actor −1 dist 64.0 px |
| hitscan | nothing to hit → miss, returns 0 | kind MISS, actor −1 |
| weapon | at rest: box drawn, transparent pixel (local 0,0) left alone, outside untouched | (10,10) backdrop, (11,11) weapon colour, (14,10) backdrop |
| weapon | sway moves the box by the offset | box at (14,8), rest (10,10) backdrop |
| weapon | recoil lifts the box by `recoil` | box at y 6, backdrop at 10 |
| weapon | firing sets flash 2, recoil 4; flash drawn at the muzzle over the recoiled box | flash px (11,7) = flash colour, weapon (11,6) |
| weapon | one tick: flash 1, recoil 3 (4×3/4), flash still drawn | flash px (11,8) |
| weapon | two ticks: flash 0, flash-coloured pixels 0, recoil 2, weapon still drawn | 0 flash px, weapon (11,8) |
| weapon | sway lags opposite the look and clamps at ±12 | sway_x −12, sway_y +12 |
| weapon | drawn over a pre-filled frame: no depth test | wall colour 1 px under the muzzle replaced |
| weapon | half off the corner: visible part drawn, nothing written past the frame | canary clean, (0,238) and (1,239) drawn |

`ctest` 32/32.

## The gate picture — `tools/shoot_gate_demo.c`

240 frames at 320×240 (60 fps) in a 16×64-cell corridor with pillars: eight
hostile billboards down the hall (bobbing), the player walking it 1 px/frame
from 16 px off the rear wall, weaving the aim so the weapon sways, five shots
fired. Schedule: **f 0–9** 1P hip; **f 10–69** 3P (own soldier as a billboard,
the `SG_TEX_SOLDIER` card, 20 px, 6 px ahead of the aim point); **f 70–179** 1P hip;
**f 180–239** 1P ADS.

| view | frames | fill px/frame | cols/f | planes/f | sprites/f | host ms/f (advisory) |
|---|---|---|---|---|---|---|
| 1P hip | 120 | 150 962 | 259 | 65 907 | 46 300 | 1.48 |
| 3P hip | 60 | 113 539 | 258 | 68 912 | 10 938 | 1.39 |
| 1P ADS | 60 | 192 359 | 178 | 49 157 | 89 244 | 1.54 |

- **CC-005 answered:** ADS is *more* fill in this scene, not less: the narrower
  lens lengthens the focal length, so the same eight cards project larger
  (sprites 46 300 → 89 244 px/frame) even though fewer columns are stepped
  (259 → 178). Hip vs ADS is a trade of sprite fill for column work.
- 5 shots, 5 hits, all actors (distances 53.8, 24.0, 9.6, 34.0, 2.0 px).
- Viewmodel: the generated rifle, 6 121 opaque pixels in a 106×94 box at
  (210,146) (muzzle at (3,9)), plus 146 flash pixels on the two frames after a
  shot. Between the shot frame (f 40) and a quiet one (f 45) the lower-right
  120×100 px differ in 11 386 pixels (weapon kick, flash, enemy bob).
- 31 of the 60 3P frames ran with pull-in (the camera backs out of the rear wall
  as the player walks away from it).
- host wall time 1.472 ms/frame over the 240 frames — advisory: the sandbox, not
  the P4. The P4 confirmation stays on the board list.

## The art — generated, then indexed

The first pass drew the corridor in code: colour blocks for walls, a
checkerboard floor, a stick-figure card. That was a harness, not a picture. The
demo now carries real art, generated as PNGs (low-quality image generations on
flat magenta) and kept in `art/shoot-gate/` at 512 px:

| asset | file | in the engine | colours |
|---|---|---|---|
| floor | `floor.png` | `SG_TEX_FLOOR`, 64×64 | 28 |
| ceiling | `ceil.png` | `SG_TEX_CEIL`, 64×64 | 28 |
| riveted wall | `wall.png` | `SG_TEX_WALL`, 64×64 | 28 |
| hostile trooper | `hostile_a.png` | `SG_TEX_HOSTILE_A`, 64×64 card, 1 057 opaque px | 26 |
| heavy brute | `hostile_b.png` | `SG_TEX_HOSTILE_B`, 64×64 card, 1 741 opaque px | 26 |
| own soldier, back view | `soldier_back.png` | `SG_TEX_SOLDIER`, 64×64 card, 1 065 opaque px | 26 |
| rifle viewmodel | `rifle_fp.png` | 106×94 mask at (210,146), muzzle (3,9) | 26 |
| muzzle flash | `flash.png` | 24×24 mask, 146 opaque px | 8 |

**`tools/art_index.py` is the recipe** (`python3 tools/art_index.py` →
`tools/shoot_gate_art.h`, 196 colours at indices 1..196 plus index 0 = `0x0000`):

1. **Key** magenta (`r,b > 140, g < 120, r−g and b−g > 70`) to index 0. Index 0
   is transparent in both places the engine reads it: the sprite pass skips
   texel 0, the world grid treats cell 0 as empty. Nothing alive can use it.
2. **Scale** to the budget: textures and cards 64×64 (cards crop to the opaque
   bbox and are centred in a square — a r3d billboard samples the whole 64×64
   card), weapon to 94 px tall (≤124 wide), flash 24×24. Lanczos runs on
   premultiplied alpha so the key colour cannot halo the silhouette.
3. **Quantise** each asset on its own (median cut, no dither) to 24–28 colours,
   then **merge** the per-asset palettes into ONE 256-entry RGB565 palette —
   the world has a single bank (`w.pal`, `n_pal = 1`) and six surfaces plus the
   viewmodel still fit in 197 entries.
4. **Emit** C: `sg_pal[256]`, `sg_tex[6×64×64]` (id-major, matching `w.tex`),
   `sg_weapon`, `sg_flash`, and the `SG_*` constants the demo reads.

**Index 0 is not a colour.** The sprite pass draws a texel only when the
palette lookup is non-zero (`if (t != 0)` in `ms_r3d`), so `pal[0]` must be
`0x0000`. The first run of this script wrote the first colour into slot 0
instead of 1: every texture colour was shifted one index and every sprite card
drew its transparent area as a solid grey block (`pal[0]` = the floor's darkest
tone). Caught by looking at the re-rendered frames, fixed in `art_index.py`
(`vals = [0] + entries`), re-rendered: the same check now reads the cards as
cleanly cut out, and the frames hold 163–185 distinct colours.

A new art pass is: drop PNGs into `art/shoot-gate/`, run the script, rebuild.
The demo reads the header for palette, textures and weapon geometry, so fill,
column, hit and camera numbers do not move.

## Still open

- **Not yet a cart (CC-001).** The VM runtime (mpj graph) has no 3D pass and no
  shader/view state; this module is the engine side the cart will call, gated by
  the same harness every other gate used. Wiring a `shooter` runtime into
  `ms_game` (mpj → world, pad → pose, VM → events) is the next piece.
- **ADS snaps** the lens on the frame it is released/pressed; the smoothing
  (PLAT-022) is aim-module work and not built here.
- **Own character** is now a generated back-view card (`SG_TEX_SOLDIER`);
  CC-003's proper art call is still the owner's.
- **3P body collision is not simulated** in the demo — the player walks the
  corridor on rails; the eye is the only thing pulled in.
