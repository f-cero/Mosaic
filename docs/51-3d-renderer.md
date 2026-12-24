# 51 — The 3D layer, in integers

*2026-12-22. PLAT-006's runtime port, consuming `ms_cam` and `ms_cull`. Three
passes, one divide per column, and a measured host cost of 0.11 ms a frame.*

## What it is

`ms_r3d` draws walls, a floor, a ceiling and billboards into an RGB565 buffer at
320×240, from a grid of cells, with the camera from `docs/49` and the draw
distance from `docs/50`. It is the port of `tools/bench3d.c`, which proved the
idea in doubles on a host; this is the version a cart runs.

## Three passes, no allocation

```
cast    one ray per column: DDA over the cell grid, hooking the hit
        (cell, face axis, strike point, perpendicular distance, view depth)
cull    adjacent columns that hit the same face become ONE object; billboards are
        offered into the same budget; ms_cull decides the far plane
draw    floor and ceiling rows, then the wall columns inside the plane, then the
        billboards, depth-tested per column against the wall in front of them
```

Every pixel written is counted, so `mosaic budget` can price a 3D cart the same
way it prices a tile one. `ms_r3d_overdraw` reports fill as a percentage of the
frame; over 100 % is the overdraw the fill cap is there to bound.

## What is exact and what is approximated

| | |
|---|---|
| wall column extent | **exact**: both endpoints projected through `ms_cam` |
| billboard position and scale | **exact**: projected centre, size from `proj / depth` |
| wall texture `u` | exact per column (the strike's fractional cell) |
| wall texture `v` | linear in screen space — exact in geometry, slightly off in texel spacing when pitched hard |
| floor/ceiling | affine per row: exact at both screen edges, linear between |
| occlusion | per column against the wall depth buffer, not per texel |

The approximations are the standard ones for this class of renderer and they are
listed here so that a later bug report can be answered with "known, priced" or
"not known, fix it" instead of an argument.

## Three bugs the picture found that the counters did not

The counters said the frame was drawing; the image said it was drawing a wall in
your face. Both were true.

1. **The buffer cleared to near-black.** With the fog colour at `0x0841` the world
   was a black void above the horizon and read as "no ceiling". The fog colour is
   the *backdrop*; it has to look like atmosphere or the cull's no-hole guarantee
   buys you a black hole instead.
2. **The DDA started at a mixed scale.** The camera's cell position is Q16 cells;
   the cell index is an integer. Subtracting them (`4 − 3.5`) produced a huge
   negative first step, so the first hit was the cell next door at 8 px: a
   full-height wall covering the screen. Measured before the fix: `far 8 px,
   22 objects, fill 8 %`.
3. **A sprite span could be negative.** When a billboard's left edge clamped to 0
   and its right edge was still off-screen left, `x1 − x0 + 1` went negative,
   wrapped as `uint32`, and printed an overdraw of **5 592 405 %**. One guard.

The third is the one worth remembering: an unsigned counter is a place where a
negative number hides successfully.

## Measured — `tools/r3d_shot.c`, 60 frames per scene, host, Release

| scene     | far px | ms/f | obj | cols | floor | spr px | fill% |
|-----------|--------|------|-----|------|-------|--------|-------|
| corridor  |    312 |  0.11 |  22 |  307 | 33920 | 11994 |  142 |
| arena     |    176 |  0.09 |   8 |  196 | 30720 |  8453 |   64 |
| pitched   |     88 |  0.05 |   7 |   72 |     0 |  5650 |   15 |

Reading the table: the corridor draws **307 columns and 22 objects** for 142 % of
a frame's fill — that is 1.42 writes per pixel, which is what a pillared hall at
close range costs. The arena has nothing in front of it, so the object budget
never binds, the plane stops at the outer wall (**176 px**) and the frame is 64 %
fill. Pitched, the floor drops out (0 px) because the camera is above the horizon.

## The visual check, quoted

Two frames were rendered and inspected rather than described:

> "checkered floor texture … receding into the distance … stepped or corrugated
> beige wall extends back with horizontal banded panel patterns … small, low-polygon
> pale humanoid figures … lacks severe vertical smearing or floating detached
> geometry; rendering simply drops off into the flat dark background at the horizon."

and the arena:

> "the checkered floor cleanly terminates against this gray void at the horizon
> line … without an obvious black band, smearing artifacts, or disconnected
> floating panels."

The ceiling is not visible in either frame: above the horizon the rows are past
the far plane and therefore fog, which is the colour the buffer was cleared to.
That is the design working, and it is also the first thing to fix if the look
wants a ceiling — a shorter `wall_h` or a further plane, not a different rule.

## Open, with numbers

- **The emitted far plane reads larger than the deepest drawn wall** in the
  standing corridor: `far 312 px` against `deepest drawn wall 227 px` (room
  diagonal 271). The picture is right because drawing filters on the hit's own
  depth, but the fog ramp is scaled from the inflated plane, so in that frame fog
  never reaches the walls at all. This is a bookkeeping defect in the candidate
  depth, cleared in PLAT-056 (`docs/53`): occlusion-aware offers, spans, and a
  unit-length cast ray; the cull's own
  contract test is unaffected (it uses its own model, where nothing leaks).
- No mip-mapping: a 64×64 texture 4 px from the eye is sampled bilinearly-never,
  so near walls shimmer. Cheap to add later as a per-column LOD choice.
- Billboards sort among themselves, farthest first (PLAT-058 below), and they are
  opaque-only (index 0 is
  transparent, which is the PPU's convention already).
- The P4 run stays checkpoint 3 in `docs/48`. On the host this is 0.11 ms; the
  cycle model, not a board, is what the next decision is priced against.

## Billboard order (PLAT-058)

Two figures standing near each other drew in whatever order the caller's array
happened to hold them, because the per-column test only knows about walls. Two
actors of the same size passing each other therefore swapped which one was in
front as the camera went round — a sprite flickering through its neighbour, with
no single frame looking wrong, which is why it survived three renders.

Billboards are now sorted **farthest first** and painted in that order, so a
nearer figure overwrites a farther one and a transparent texel still shows the
figure behind through it. No per-pixel depth is needed for billboards at all:
they are opaque or index 0.

One sort key per sprite (its view depth) is an approximation — its own columns sit
at different depths — but it can only be wrong between two figures that overlap in
screen space at almost the same depth. Insertion sort over at most 64 entries, no
allocation, no float.

`-DMS_R3D_LIST_ORDER` compiles the old list-order pass back in. It exists so the
test can prove it would have caught the bug, and is never a shipping
configuration: with it, `occlude_test` check 6 fails by 3969 differencing pixels.

## How close a figure may stand, and what alpha actually is (PLAT-059)

### The pop

A figure walking into the camera vanished while it still covered the entire
screen. At 8 px a 30 px body projects `30 * 160 / 8` = **600 px wide** into a
320 px frame, so the last drawn frame was a full-screen figure and the next frame
was empty corridor.

Two independent things ended it, within half a pixel of each other:

1. **The camera's near plane is 8 px.** That constant exists so a wall's
   projection stays finite — it is a property of the arithmetic, not of what an
   eye can see. Billboards inherited it, so a card 7 px in front of the eye was
   discarded as though it were behind it.
2. **The billboard's cost was billed as its whole projected box**, off-screen
   part included. At 7 px that box is 685 x 685 = 469 225 px against a 400 000 px
   budget, so the cull would have rejected it there. The budget is in pixels the
   frame *writes*, and the frame can only write 320 x 240 of that box.

Fixing either one alone changes nothing visible — which is why this looked like
a single bug and why both had to go:

- billboards use their own near plane, `SPR_NEAR` = 2 px (inside the viewer's own
  head, where nothing can be drawn);
- the offer is clamped to the screen, so the cost is the ~76 800 px it can
  actually write.

Also floored: the far plane may not quantize below one cell. With billboards
allowed closer than a cell, a lone figure at 3 px in an open field became the only
candidate and its reach quantized to zero — a far plane of zero makes the fog ramp
paint the whole frame fog.

Measured by walking a figure in one pixel at a time: **drawn from 60 px down to
3 px, no gap**; the pre-fix build stops at **9 px**. 76 800 of 76 800 pixels at
8 px.

`-DMS_R3D_STALE_NEAR` restores the 8 px plane and the unclamped cost, so
`occlude_test` check 7 can prove it fails without the fix (first missing distance
8 px). It is never a shipping configuration.

### Alpha

Per *texel*, there is no alpha — only a cutout. Per *object*, there is
(PLAT-061, next section).

- A texture is one byte per texel, a palette index; surfaces name a palette from
  the 8 x 256 bank (PLAT-057).
- The billboard pass treats **index 0 as transparent and every other index as
  fully opaque** (`if (t != 0)`). There is no per-texel coverage, no blend, no
  additive.
- `fogmix` is already a general 0..32 blend toward a colour, shift-based, three
  channels, no divide — it runs per texel for sprites and walls alike. So the
  arithmetic for a real alpha blend already exists; what is missing is a *source*
  of alpha in the texture.

What that means today: hard stair-stepped silhouette edges, no soft shadow
blobs, no smoke, no muzzle flash, no glass. Every sprite edge is a jaggie, and a
"fade" is impossible.

Three ways to add it, cheapest first:

| Option | Cost | Gets you |
|---|---|---|
| dithered alpha: per-surface level 0..4, 4x4 Bayer threshold in the sprite loop | no memory, one compare per texel | 5 levels, era-correct; edges crawl in motion, which is the look |
| per-texel alpha byte beside the index | 4 KiB -> 8 KiB per texture at 64x64 | 256 levels, soft edges, glass, real fades |
| reserve palette entries as blend levels | colours out of a 256-entry palette the material owns | a few levels per material, no format change |

The cutout path has to stay the default either way — a sprite texel is opaque or
it is not, and that is what makes painter's order work without per-pixel depth
(PLAT-058). Open in the ledger as PLAT-060.

## Per-object opacity (PLAT-061)

No per-texel alpha: a texel is index 0 (transparent) or its palette colour. But a
billboard carries **one opacity for the whole object**, in 32nds, blended toward
whatever is already in the buffer — the floor, a wall, or a farther billboard,
already fogged and composited. Because billboards are painted farthest-first
(PLAT-058), that compositing is already correct: `over()` is a plain source-over
against the pixel that is there.

Two things drive it:

- **the caller's `alpha`**, so a game can dissolve a death, ghost, teleport or
  spawn — the general facility;
- **an automatic dissolve from 8 px to 2 px**, because a figure walking into the
  lens has no other graceful end. At 8 px it is already wider than the frame, so
  the last frame that shows it is the last frame that shows anything and the next
  is empty corridor. The near-plane fix (PLAT-059) moved that cut from 8 px to
  2 px; it did not remove it.

The ramp reaches zero exactly at `SPR_NEAR`, where drawing stops, so there is no
residue at either end. A fully dissolved object is never offered, so it costs no
budget and writes no pixel.

`alpha == 0` in the struct means "unset", which is fully opaque — the same
convention as `ms_cull`'s `max_items`, so a zeroed struct is a solid sprite and
not an invisible one. A caller that wants nothing does not submit it.

Two honest limits of this design:

- **Distance, not time.** A figure sprinting past dissolves in fewer frames than
  one walking. For something crossing the lens that fast that is arguably right —
  it is a blur either way — but a fade that must *read* needs to be time-based,
  and this is not.
- **The band width is a tradeoff.** Narrow (8–2 px) and a fast approach is one or
  two frames of dissolve; wide, and a close figure looks see-through when it
  should not. 6 px is the middle, and it is one constant.

Per-texel alpha stays open as **PLAT-060** (dithered levels / an alpha byte /
palette blend entries), because soft edges, glass and smoke are not reachable by
fading a whole object.

### The truncation cliff

Written wrong first: the distance was floored to whole pixels before the ramp, so
a billboard at 2.9996 px evaluated as 2 px and got alpha 0 — a jump from 5/32 to
nothing, one pixel early. It is the same pop the ramp exists to remove, smaller,
and it only showed up because a test walked a figure in one pixel at a time and
noticed the last step was missing. The ramp is now continuous in 16.16.

## Sky backdrop (PLAT-071)

`ms_r3d` used to write nothing at all for a row whose ray pointed up -- the guard
read `if (!down && rl[1] >= 0) continue;` and `!down` *is* `rl[1] >= 0`. The black
void above the horizon was that `continue`, not `wall_h`; deleting it also brings
the ceiling back in worlds that have one.

A world can now name a sky: RGB565, `sky_w` x `sky_h`, **rows even in
elevation**. The row for a screen line comes from that line's own ray each frame,
so pitch moves the horizon by geometry. Sampling is one add per pixel -- the
column angle is resolved once per frame into a 320-entry table from the camera's
rays, the row elevation once per row. Integer atan, exact at 0 and a quarter
turn, within 0.6 % between.

Rows past the far plane are filled from the backdrop as well: a ground plane
never reaches the horizon, so the gap between the road's last row and the skyline
is the bottom of the panorama, which makes the join structural.

Cost: 240 atan + 320 atan + 320 ray evaluations per frame, against 76 800 pixels
of fill. Measured on `tools/fs_race.c`, 300 frames: backdrop 40 000 px = 52 % of
the frame, fill 121 % with overdraw, far plane 704..992 px derived from the object
budget. See `docs/51` for the approximations table this sits in.

Vertical scale is a data knob, not a mode: the same picture stored in 32 rows
covers the same elevation arc in half the resolution (`--sky-half`). It is a
rasterisation choice inside the backdrop pass and is **not** QFA; QFA remains a
player setting that only ever halves the whole framebuffer.
