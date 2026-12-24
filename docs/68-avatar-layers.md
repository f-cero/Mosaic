# 68 — Paper-doll avatars under the OAM cap

*2026-12-24. PLAT-068, OH-002. The gate Open House was waiting on.*

Open House's avatar is eight paper-doll layers (body, legs, torso, hair, coat,
hat, accessory, held item) in four facings. Eight occupants that each spent an
OAM entry per layer would take 64 of the 128 entries before a single chair,
shadow or name plate: add a shadow, a name plate and an emote bubble per avatar
and it is 88, and 16 furniture entries make 104 with nothing left for items,
effects or a ninth arrival. The item's done-condition was modest and concrete:
*eight avatars on screen with measured sprite usage*.

`core/include/mosaic/ms_avatar.h`, `core/src/ms_avatar.c` turn an avatar into
**one** entry: its layers are composited into a 64×64 8bpp cell — the PPU's own
sprite currency — and that cell *is* the sprite. A cached cell is only
recomposited when the avatar's view, distance LOD or appearance changes.

## The module

```c
ms_av_def_t    layer[8]: px[3 views] (down, left, up), tag, lod ; n
ms_av_t        def, x, y, facing (0..3), lod, priority, visible, id
ms_av_scene_t  av[8], cell[8] { cell[64*64], key, px, valid }, n, counters
```

| call | what it does |
|---|---|
| `ms_av_put(cell, px, w, h, ox, oy)` | linear image → cell (tile order): how a layer is authored. Zero texels stay holes; anything outside the cell is clipped. |
| `ms_av_compose(cell, def, facing, lod)` | layers → one cell. Byte-wise: a non-zero texel of a later layer overwrites, zero is transparent. No coordinates, so no offsets to get wrong. `lod = 1` drops the detail layers (`layer.lod != 0`). Returns opaque texels. |
| `ms_av_key(def, facing, lod)` | FNV-1a over layer count, view, lod and each layer's image pointer, tag and lod. |
| `ms_av_scene_reset` / `ms_av_add` | empty the scene / append an occupant (≤ 8; the ninth returns NULL). |
| `ms_av_swap`, `ms_av_sort` | swap two occupants **with their cells**; insertion sort by y then x so the lowest on screen is emitted last and drawn in front. |
| `ms_av_emit(scene, ppu)` | once per frame: recomposite any visible avatar whose key changed (counts `frame_comps`), then append one OAM entry per visible avatar at `ppu->oam_count` — `w = h = 64`, `bpp = 8`, `tiles = cell`, `flags = MS_OAM_FLIP_H` on facing 3, `affine = -1`. Counts `frame_hits`, stops at `MS_MAX_SPRITES` and counts `dropped`. |

## What a cell is, and why tile order

A `ms_oam_t` at 8bpp reads `tiles` as 64 bytes per 8×8 tile, tiles row-major
(`tile = ty * (w >> 3) + tx`). A 64×64 cell is therefore 8 tiles across × 8 rows
= 4 096 bytes, and the composite **is** the sprite's tile data with nothing to
re-pack: `ms_av_compose` writes exactly the bytes the PPU will read.

Because composition is byte-wise, it is also trivially cheap and the layer art
has no per-layer offsets to get out of step with the facing art.

**Four facings from three views.** `facing` 0 down, 1 left, 2 up; facing 3
(right) composes the *left* view and sets `MS_OAM_FLIP_H` on the entry, so
turning from left to right costs no composite at all (same key, same cell).

**The LOD.** Layers 0–3 are the core (body, legs, torso, hair) and layers 4–7
are detail (coat, hat, accessory, held item) with `lod = 1`: a far avatar sets
`av->lod = 1` and the same pipeline composites the core four only. In the demo
"far" is the back row (`y < 112`).

**The cache.** The key covers view, lod, layer count and every layer's image
pointer and tag. `av->def = &other_look` (outfit swap) or any tag change
changes the key, so the next `ms_av_emit` recomposites — a live swap with no
reload. A steady frame composites nothing. The cell belongs to its occupant and
travels with it through `ms_av_sort`.

RAM: `sizeof(ms_av_scene_t)` ≈ 33 KiB (8 cells of 4 KiB + the avatars), static.
A cart that wants smaller avatars can define `MS_AV_CELL_W/H` (multiples of 8)
before including the header; compose does not care.

## The OAM budget, measured

`avatar_gate_demo` (below) renders each frame twice: the composite path, and
the *naive* path that emits every layer of every avatar as its own OAM entry —
what the same picture costs without this module.

| per frame, 240 frames | composite | naive (one entry per layer) |
|---|---|---|
| avatars | **8** | 48 (4 front-row avatars × 8 + 4 back-row × 4 LOD; **64** at full detail) |
| shadows | 8 | 8 |
| furniture | 16 | 16 |
| **OAM entries** | **32** | **72** (88 with no LOD in use) |
| sprite tests (`stat_spr_tests`) | 38 912 | 194 901 (**5.0×**) |
| sprite hits (`stat_spr_hits`) | 8 897 | 11 640 |

The cap is 128. The naive path's hits are higher because overlapped layer
texels are drawn more than once; the composite draws each visible texel once.
The composite's tests are 8 × 4 096 (avatars) + 8 × 256 (shadows) + 16 × 256
(furniture), minus the few sprites clipped at the screen edge.

Sprite tests are what the PPU actually spends on sprites: a 64×64 entry is
4 096 tests, drawn or not.

## Verification

`avatar_test` — 19 checks, `ctest` **33/33**:

- `ms_av_put`: an image lands at the independent tile-order index
  (`(5,3)` → 29 in tile 0), clips at the cell edge (4 texels from a 4×4 put at
  (−2,−2)), keeps zero texels as holes.
- `ms_av_compose`: one layer is its own cell; later layer wins and its zeros
  show the layer below; LOD 1 = core layers only; facings map to views with
  `right == side`; a NULL view yields an empty cell.
- `ms_av_key`: view, lod, tag and image pointer all change it; facing 1 and 3
  are equal.
- `ms_av_emit`: 8 avatars → 8 entries (`64×64`, bpp 8, `tiles == cell`,
  `affine == -1`, flip only on facing 3); unchanged frame = 0 composites and 8
  hits; one avatar turns = 1 composite; outfit swap = 1 composite and flat-4 in
  the cell; hidden avatar = no entry and no composite; with 124 entries used the
  emit writes 4, drops 3 and `oam_count == 128` (never writes past the cap).
- `ms_av_sort`: far first (top id 7 → bottom id 0), cells travel with the
  avatar, 0 composites after the sort.
- Rendering: **composite frame byte-identical to the naive frame** (64 layer
  entries, 0 differing pixels); `stat_spr_tests` 32 768 vs 262 144 (8.0×) for 8
  full-detail avatars, hits = opaque texels exactly; facing 3 is the pixel
  mirror of facing 1 inside the 64×64 box.

`avatar_gate_demo` — 240 frames, 320×240, 8 avatars, 4 looks:

- OAM entries 32 composite / 72 naive, as above.
- Cache: **70 composites over 240 frames** (max 8, the first frame), 1 850 cache
  hits — 16 composites are facing turns, 4 outfit swaps, the rest the LOD
  crossing at the back row.
- **Frames identical composite vs naive: 240 of 240.**
- Host time (advisory, sandbox not P4): `ms_av_emit` 0.005 ms/frame, render
  0.446 ms/frame composite vs 0.847 ms/frame naive.
- Vision check on 3× upscaled frames: "8 small pixel-art characters … all
  character sprites appear intact and clean … free from garbled blocks, split
  elements, or blank patches" (f 20); "Eight people … clean, distinct character
  with no signs of splitting or duplication" (f 100).

### The bug the numbers caught in the demo

The first demo run reported **1 639 composites in 240 frames**. The module was
fine; the demo read facing off *rounded* positions: on frames where a sub-pixel
walk did not cross a whole pixel the delta was 0, facing fell back to "down",
and every avatar flickered facing (and recomposited) every frame. Computing
the facing from the unrounded velocity brought it to 70. If `frame_comps` is
near `n` every frame, something is flipping — read that counter first.

Two layout passes went with it: walkers crossing each other looked like one
split two-colour character in the vision check, so each avatar now owns a 78 px
column (a 64 px cell + 14 px gap, ±6 px sway) and the eight never overlap.

## Using it in a game

1. **Author layers.** Draw each layer in a linear `64×64` buffer (index 0
   transparent), `ms_av_put(cell, buf, 64, 64, 0, 0)` into one cell per view —
   three views per layer: down, left, up. A layer that does not show in a view
   leaves that pointer NULL.
2. **Make the look.** `ms_av_def_t`: `n = 8`, layers in draw order (0 body …
   7 held item), layers 4–7 `lod = 1`, a distinct `tag` per layer.
3. **Fill the scene.** `ms_av_scene_reset`, then `ms_av_add(&scene, &def, x, y,
   facing)` per occupant (≤ 8), set `visible = 1`, `priority`, `id`.
4. **Per frame.** Update `x, y, facing, lod`; `ms_av_sort(&scene)`; reset the
   PPU and add your other OAM entries first (furniture, then shadows); call
   `ms_av_emit(&scene, &ppu)` once; `ms_ppu_render`.
5. **Change the look** with `av->def = &other_def` (or a layer tag). The next
   emit recomposites that avatar only.
6. **Watch `frame_comps`.** Steady play should be near zero; a high count means
   a field the key depends on is oscillating.

## Still open

- **The art here is a harness.** The eight layers are drawn in code (rects and
  discs); the real paper-doll art for Open House is OH-003's call.
- **The LOD is a hard switch.** Crossing the distance threshold drops or
  restores four layers in one frame (a hat pops). Hysteresis or a fade is
  unbuilt; the demo's back row rarely crosses it.
- **A shadow is a second entry.** Shadows are the caller's entries in the
  demo (8 of the 32); with binary transparency they cannot go inside the cell.
- **No P4 number.** "8 avatars at 60 fps" is host-measured (advisory) and
  PPU-counter-measured; the hardware wall time is not.
- **OH-003's live outfit swap** works at the module level (`av->def`), not yet
  wired to a cart or to the OH-005 minigame.
