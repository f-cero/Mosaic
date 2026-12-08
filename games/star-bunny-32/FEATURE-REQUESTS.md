# Star Bunny 32 — Feature Requests for Mosaic repos

Derived from the intro-cinematic and free-flight combat plans (GDD v0.2).
Each item names the repo, the gap, and the acceptance test.

## mosaic (tools/video_main.c — `mosaic video compose`)

### FR-1: Multi-layer shots (parallax)
Today a shot is ONE image. We need N images per shot, each bound to its own
BG layer with an independent scroll span (`layer1 image=... par=0.5`).
Without this, every "doves over sky" or "smoke over globe" setup is a flat
pre-composited PNG — which kills the tile-reuse economics MVID exists for.
Accept: a 3-layer shot where layers pan at different rates encodes at
<2× single-layer cost.

### FR-2: Sprite track per shot
Doves, jets, characters, Emelia's blink — actor motion over the BG. Needs
sprite-sheet input + per-frame OAM deltas in the compose model, muxed into
the MVID as an optional sprite track (or carried by the cart's own entity
system driven by the VM). Accept: a shot with 8 moving doves over a panning
sky.

### FR-3: SVG input path
`svg2ppv` exists (ESP-PPU) but the composer only takes PNGs. Add
`svg=...` (or a rasterize step inside compose) so studio idents and scene
art stay vector-authored. Accept: compose a shot from a .svg directly.

### FR-4: Instancing / rotation-around-center
Seven Arms ident = ONE arm drawn once, instanced 7× at 1/7th rotations
around a center point, animated through a flex sweep. Today: 7 separate
assets and no pivot control. Either (a) sprite instances with a pivot
affine, or (b) we pre-render the 7 instances in SVG (feasible TODAY via
`<use>` + rotate in the source SVG — confirm during prototype). Accept:
ident renders from one arm asset + 7 placement/rotation directives.

### FR-5: Palette-cycle frame type
Frame type 3: "rotate palette entries a..b by k" — fire shimmer, star
twinkle, emergency lights on Calliopea. Costs ~6 bytes/frame instead of
re-sending tile defs. Classic 16-bit trick, fits MVID v1's frame-record
model cleanly. Accept: 60 frames of shimmer at <10 B/frame.

### FR-6: Crossfade between shots
Transitions are brightness-fade-to-black only. The dove sweep needs a
dissolve/wipe. A wipe (scroll mask) is cheap in tile terms. Accept:
shot-to-shot wipe transition encoded without an INTRA at the join.

### FR-7: Audio attach in compose
MVID header has audio_off (SMF) but compose can't set it, and the engine
has no "play clip + its score" one-call. Accept: `audio=assets/wedding.mid`
in .mvj; A/V sync already sample-locked per docs/10 §5.

### FR-8: Shot count + map ceiling
32 shots max, 64×64-tile map per shot. The intro is 7 beats; fine, but the
map cap means wide pans are capped at 512 px source width per shot. Raise
or chain shots with shared maps. Accept: 768-px pan without seams.

## mosaic (core) — combat path

### FR-9: Particle primitives
Free-flight dogfights want explosions/sparks/engine trails at 60 fps within
128 sprites + 64 entities. Request: a lightweight particle layer (tile-sized,
OAM-driven or span-buffer driven, VM-spawned) so we don't spend entities on
spark #37. Accept: 100-particle explosion in the frame budget, traced via
ms_frame_stats.

### FR-10: Rotation for 16×16 ships (sprite affine or pre-rotated atlas)
Free flight means ships point many directions. Either sprite-level rotation
(PPU supports affine for 2 layers only) or a pre-rotated atlas generator in
the asset pipeline. Accept: a 32-step rotation atlas for one ship sheet
within the 1024-tile budget (32 dirs × 16 tiles = 512 — needs the 8×16 or
shared-frame trick, see GDD §6).
