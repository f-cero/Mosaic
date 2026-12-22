# 3D gate — LD-001 / PLAT-006

**The question:** can this platform draw a textured, depth-correct 3D view at
320×240 with billboard actors inside a 60 fps budget?

**Status:** a working reference renderer exists and runs; the *hardware* number
does not exist yet. See "What this proves, and what it does not".

![gate frame](room-320x240.png)

## What it renders

One 24×24 room, camera at eye height, both cameras' worth of geometry:

| Element | Technique | Inner loop |
|---|---|---|
| Floor and ceiling | per-row affine spans (Mode 7 shape) | one texel read + one RGB565 store, fixed point, no divide |
| Walls | one DDA per column, texture-mapped span | 64 px texel column, integer `& 63` wrap |
| Billboards | screen-space projection, painter sort, **per-column depth test against wall depth** | one texel read + alpha test |

All four wall textures and both plane textures appear in the saved frame
(crate / brick / panel / stone). Actors are placed twice deliberately behind
geometry to prove the depth test refuses them.

## Run it

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build build --target bench3d -j
./build/bench3d -o bench/3d-gate/room.ppm -frames 240
convert bench/3d-gate/room.ppm bench/3d-gate/room-320x240.png
```

`-x -y -yaw -pitch` move the camera. `-frames N` sets the measurement length.

## Result — host measurement, 2026-12-22

| Metric | Value |
|---|---|
| Resolution | 320×240 (76,800 px) |
| Frames measured | 240 |
| Mean frame time | **0.099 ms** |
| Best / worst | 0.093 / 0.178 ms |
| Writes per frame | 82,863 — 76,800 plane + 4,958 wall + 1,105 sprite |
| Overdraw | 7.9 % |
| Billboards | 8 placed, 7 drawn, 1 fully occluded, 6 columns rejected by wall depth |

These are **[measured]** on the host, and they mean almost nothing in absolute
terms — a desktop core is not a 400 MHz in-order core with no cache-friendly
memory. What they *do* establish:

1. **The pipeline is correct.** Perspective is consistent, textures map without
   seams, and a billboard behind a wall costs zero pixels. That was unknown
   before this harness existed.
2. **The per-frame work is quantifiable.** 82,863 texel reads + stores is the
   number to budget against, and it is dominated by surface fill (93 %), not by
   walls or actors. That is the opposite of the intuition that geometry is the
   expensive part.
3. **The derived estimate has room.** At a deliberately pessimistic 20
   cycles/pixel, 82,863 writes is 1.66 M cycles ≈ **4.1 ms at 400 MHz** — a
   quarter of the 16.67 ms frame. At 10 cycles/pixel it is 2 ms.

**This corridor is a best case for walls.** 4,958 wall pixels is a long sight
line with little geometry on screen. A close-quarters arena could put 40–50 % of
the frame in wall spans, which at the same per-pixel cost changes the derived
number from ~4 ms to ~8 ms. Still inside budget, with the assumption stated. The
harness can be re-run with the camera against a wall to measure that case.

## What this proves, and what it does not

**Proven:** a textured, z-buffered-by-column 3D view at native resolution is
straightforward integer code with no per-pixel divide, and billboard occlusion
works per column against the wall depth buffer.

**Not proven:**

- **The hardware number.** This must be re-run on the actual P4 at 400 MHz
  before the gate can be called passed. Everything above is a host measurement
  plus a stated assumption.
- **Polygon geometry.** This renderer is a grid raycaster with a pitched camera,
  not a vertex pipeline. It answers the *fill rate* and *depth* questions, which
  are the ones that decide affordability, but rooms with non-axis-aligned walls,
  stairs or sloped floors need transformed geometry and that is a different cost
  curve.
- **Per-scanline affine sprite matrix** (PLAT-014). Billboards here are
  axis-aligned screen rectangles. Rotating and skewing them per scanline is
  extra work this harness does not measure.
- **The weapon viewmodel layer** (PLAT-011) — an additional sprite pass with its
  own animation track.
- **Physics, AI, audio and VM time.** The frame budget is not only the renderer.

## Gate verdict

**Proceed, with the hardware run as a hard stop before either shooter leaves
grey-box.** The worst plausible case derived here fits in a quarter to a half of
the frame; if the P4 measures under ~10 ms including VM and audio there is a
game, and if it measures over 16.67 ms the shooters do not exist as designed and
the design changes, not the resolution (`QUALITY.md` Rule 0).

## Worst case, and the viewmodel

The corridor is the cheap case: one long sight line, 6 % of the frame in wall
spans. Two more scenes measure the expensive ones, and every scene now includes
a **viewmodel pass** — a 64x48 weapon layer drawn last with no depth test, which
is the extra pass PLAT-011 asks for.

| Scene | Wall px | Total writes/frame | Overdraw | Derived @ 400 MHz |
|---|---|---|---|---|
| corridor — long sight line | 4,958 | 83,682 | 9.0 % | 4.18 ms |
| arena — mid-room, walls both sides | 37,942 | 116,154 | 51.2 % | 5.81 ms |
| corner — arena corner, looking across | 8,046 | 85,665 | 11.5 % | 4.28 ms |

Reproduce with `./build/bench3d -scene arena` (or `corner`). Actors are placed
per scene, and each scene keeps one actor somewhere it must cost zero pixels, so
the depth test is still under test rather than assumed.

Three conclusions the corridor alone could not give:

1. **The predicted worst case is real and it is 5.8 ms, not 20 ms.** The arena
   puts 37,942 wall pixels on screen — 49 % of the frame, exactly the 40-50 %
   span the earlier estimate guessed at. At a deliberately pessimistic 20
   cycles/pixel that is 5.81 ms of a 16.67 ms budget, with surface fill already
   included. The renderer's shape holds under load; the pressure stays where it
   was, on whatever the VM, physics and audio cost on top.
2. **Overdraw is a geometry property, not a constant.** 9 % in a corridor, 51 %
   against two walls. Any budget written from the corridor number alone would be
   wrong by half.
3. **The viewmodel is 819 px — about 1 % of the frame.** It is effectively free,
   and it is not a reason to cut anything else.

Still host measurements with a stated cycles/pixel assumption. The gate is not
passed until these three scenes run on the P4 at 400 MHz.
