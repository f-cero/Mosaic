# Mode 7: what the SNES actually did, and what we take from it

This is a reference document, not a changelog. It exists because the roadside
demo's last visible defect — a barrier that steps in 8 px increments — is a
problem the SNES solved in 1992 by never having it, and the reason is
architectural rather than clever.

Sources are listed at the end. Everything in §1–§2 is verifiable from the
hardware documentation; §3's design conclusions are mine, drawn from those
facts and from what the games visibly did with them.

---

## 1. The hardware, precisely

Mode 7 is not a 3D renderer. It is **one background layer with an affine texture
matrix that can be rewritten every scanline.** That is the whole of it.

| Thing | Value |
|---|---|
| Layer | BG1 only, 8bpp (256 colours, no sub-palettes) |
| Map | 128×128 tilemap of 8×8 tiles = **1024×1024 texels** |
| Sampling | nearest texel, **no interpolation** |
| Matrix registers | `$211B–$211E` = M7A, M7B, M7C, M7D |
| Number format | signed 16-bit **8.8 fixed point**, one matrix element per register |
| Pivot | `$211F/$2120` = M7X, M7Y (13-bit signed) |
| Scroll | `$210D–$2110` = M7HOFS, M7VOFS (13-bit signed) |
| Out-of-bounds | `$211A` bits: wrap / backdrop / tile-0 repeat |
| Per-line update | **HDMA** writes any of the above each scanline |
| Arithmetic | all 16-bit signed fixed point, radix between bits 7 and 8 |

The transform, per pixel:

```
[Tx]   [A B] ( [Sx + M7HOFS - M7X] )   [M7X]
[Ty] = [C D] ( [Sy + M7VOFS - M7Y] ) + [M7Y]
```

Read as vectors: **(A,C) is how far the texel moves when the screen moves one
pixel right, (B,D) when it moves one pixel down.** Identity `(1,0)(0,1)` is a
plain background. Rotation is a rotated pair; scale is a longer or shorter pair;
shear is one vector leaning. A single matrix is *one* affine transform — a
parallelogram selected from the map and stretched onto the screen. Straight
lines stay straight, and parallel stays parallel. **One matrix cannot make
perspective**, because perspective is not affine: equal world distances are not
equal screen distances.

## 2. So where does the perspective come from?

From the scanline. Perspective is recovered by *changing the matrix per row*, so
each row gets its own affine approximation and the approximation error is
invisible because a row has no vertical extent.

For a level camera of eye height `h`, focal length `f`, horizon at row `y0`:

```
depth of row y:      z(y) = h·f / (y - y0)
texel x at column x: u(x,y) = (x - cx) · h / (y - y0)
```

`u` is **linear in x with slope proportional to 1/(y−y0)**, and per row it is a
constant. That is exactly `A = k/(y−y0)`, `B = C = D = 0`, with the row's
position in the map supplied by the scroll/origin registers. **The entire
perspective effect is a per-scanline reciprocal.** Four consequences follow, and
all four are visible in every Mode 7 racer:

1. **The horizon is a singularity.** `z → ∞` at `y = y0`. Games clamp it, and
   the far plane is therefore a *line* across the screen, not a fade — which is
   why Mode 7 racers have such hard, clean horizon lines and why the road
   texture visibly stops at one.
2. **A level floor cannot pitch.** `D = 0` is a level plane; a non-zero `D`
   shears the map, which is how games faked hills and jumps — and the shear
   warps the texture rather than rotating the ground, which is the "swimming"
   you see in F-Zero's jump plates.
3. **The map wraps at 1024 texels.** Anything longer than that must be
   periodic, or you see the seam. Tracks are built to loop.
4. **Everything is 8.8 fixed point**, so the reciprocal is quantised — the
   distant floor crawls and shimmers as the value steps. That crawl is not a
   bug to be fixed; it is the look.

Walls, hills and figures cannot be Mode 7 at all: a Mode 7 surface is a floor.
Anything vertical is a **sprite**, scaled by the hardware's OBJ scaling, sorted
and drawn over the plane. This is why F-Zero's track walls are billboards and
why Super Mario Kart's pipes and Thwomps are sprites.

## 3. What the games did with it

**F-Zero (1990, Japanese launch).** One Mode 7 plane for the track, sprites for
the machines, and a per-scanline matrix for the banking. It is the pure case:
the track is *paint on the floor*, so its edges are diagonal for free, at any
angle, at no cost. Its "walls" are sprite strips standing on that paint.

**Super Mario Kart (1992).** 256×224, Mode 7 plane for the track, and a DSP-1
coprocessor on the cartridge for the maths the 65816 could not afford — the
per-scanline matrix is a real multiplication job. Characters are 2D sprites with
~22 frames to cover rotation and three distance sets (an LOD table by depth).
Two details worth stealing:

- *The split screen is a constraint that became an identity.* The engine was
  built for two players first, so single player still shows the track in the
  bottom half with a map above it. Nobody asked for half a screen; it shipped
  because the engine could not afford the rewrite. Lesson: a fixed framing
  budget is a design decision, and living inside one is what makes the frame
  readable.
- *Mode 7 can be drawn in front of sprites.* Several games (Contra III, Super
  Metroid, Mario Kart's fall-off-the-track) run a second plane with higher
  priority so the floor hides the figure. That is the same problem as our
  `wtop[]`: a surface that occludes from a line down rather than as a whole
  column.

**The frame-rate discipline.** Every Mario Kart except the N64 one held 60 fps,
including Super Mario Kart in two-player. That is the budget target this engine
should be judged against — 320×240 at 60 Hz is 4.6 Mpx/s, and our fill figure of
141 % means ~6.5 Mpx/s of writes, which is in the same order and therefore
something to keep measuring.

### The four tricks, in order of how much they bought

| Trick | What it does | Why it works |
|---|---|---|
| Per-scanline matrix (HDMA) | perspective on a flat plane | each row is affine; error has no vertical extent |
| Sprite scaling + depth sort | everything vertical | hardware OBJ scaling, back-to-front |
| Second plane in front | floors that hide things | priority, per-column top row |
| Colour math per line | haze and fade to the horizon | a gradient, not a constant |
| Mosaic register | cheap pixelation at distance | 2×2 / 4×4 blocks hide crawl and save fill |

## 4. What Mosaic already has

| Mode 7 thing | SNES | Mosaic | Status |
|---|---|---|---|
| Affine floor | M7A–M7D per line | per-row ray/plane intersection | **have** |
| Per-line update | HDMA | the row loop | **have** |
| Texture wrap | 1024×1024 tilemap, power-of-two mask | 64×64, mask wrap | **have**, smaller |
| Sky | BG2 + parallax | PLAT-071 elevation panorama | **have** |
| Per-line haze | colour math | per-column haze sampled from the sky | **have**, better |
| Vertical things | OBJ sprites, scaled | billboards + dissolve | **have** |
| Floor hides figure | second plane in front | `wtop[]` occlusion | **have** |
| Diagonal edges | free — it is a texture | grid cells only | **fixed in this commit** |
| Mosaic | `$2106` | — | missing, PLAT-073 |
| Sprite frame sets / LOD | 22 frames, 3 distance sets | one texture per object | missing, PLAT-074 |

## 5. The diagonal lesson

Our barriers stepped because `ms_r3d`'s walls **are** the cell grid: a wall face
is axis-aligned, one cell long, so a curve that crosses a cell boundary jumps
8 px sideways. Interpolating the top edge inside a face cannot fix that — the
jump is in world x, not in projection.

Mode 7 never had the problem because it kept two models apart:

- the **course** is a grid of tiles, used by the game logic (collision, AI,
  who is on the road);
- the **picture** is a texture with arbitrary diagonal edges.

We had conflated them. `ms_r3d` now has the same split: the grid remains the
simulation model and the far-plane walk, and a new `ms_r3d_seg_t` list is the
drawn model — two points on the floor, a height, a texture. Per column the ray
is intersected with each segment's line, nearest wins against whatever the grid
already wrote, and the column is drawn from **that column's own strike point**,
so the top edge is exact rather than interpolated. Diagonals cost one 2D cross
product per column per segment.

## 6. Plan, ordered by how many games stop waiting

1. **Segment walls** — done here. Unblocks any track with a curve: every
   racing game in the tree.
2. **Mosaic** (PLAT-073) — a 2×2/4×4 block mode for distance, driven by the same
   depth the fog uses. Kills texture crawl and buys fill back; two games asked
   for it by name.
3. **Vertical haze ramp** — we have per-column haze; a per-*row* gradient would
   let the far field fade up into the sky instead of flattening to one band.
   Cheap: one more table indexed by the row's own depth.
4. **Sprite frame sets** (PLAT-074) — 22 frames became 22 variations of a
   character; for us it is rotation frames plus a distance LOD table, which is
   also the draw-distance answer for faces.
5. **Road paint decals** — kerbs, starting grid, skid marks as texture patches
   on the floor plane. Mode 7 got these for free; we need a patch list.
6. **60 fps budget check** — the counters exist (PLAT-004). Measure a real cart,
   not a harness, before promising the number.

## Sources

- [Mode 7 transform — SNESdev Wiki](https://snes.nesdev.org/wiki/Mode_7_transform) — registers, matrix equation, per-scanline HDMA.
- [Mode 7 — Super Famicom Development Wiki](https://wiki.superfamicom.org/mode-7-scaling) — 1024×1024 256-colour map, 8.8 fixed point, `$211A` out-of-bounds modes.
- [Mode 7 — Wikipedia](https://en.wikipedia.org/wiki/Mode_7) — per-scanline parameters, fixed-point/13-bit limits, the "plane in front of sprites" technique and the games that use it.
- [Tech Evolution: 25 years of Super Mario Kart — Digital Foundry](https://www.digitalfoundry.net/articles/digitalfoundry-2017-tech-evolution-25-years-of-super-mario-kart) — 256×224, DSP-1, sprite frame counts and distance sets, the split-screen constraint, 60 fps across the series.
