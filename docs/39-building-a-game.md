# 39 — Building a game on this thing

*Practical. Every section is "do this", in the order you would actually do it.
The contracts live in `docs/34`, `docs/37`, `docs/38`; this file is the recipe
that uses them, written for whoever starts a cart in six months — me.*

## What you already have

Before writing anything, know what you do not have to write:

| piece | entry point | contract |
|---|---|---|
| room: collision, slopes, one-way, spikes | `ms_room_parse`, `ms_room_unpack` | `docs/34` |
| per-actor animation tracks and frame events | `ms_plat_set_tracks`, `ms_plat_set_events` | `docs/34` |
| a level the cart can rewrite at runtime | `ms_plat_cell_set`, `CELLSET` | `docs/38` |
| line of sight, vision cone, camera pull-in | `ms_occ_*` | `docs/37` |
| authoritative host, per-seat filtered state | `ms_host_*`, `ms_net_*` | `docs/23`, `docs/37` |
| cart saves with identity and integrity | `ms_save_*` | `docs/35` |
| deterministic RNG | `SEED`, `RAND`, `ms_rng` | `docs/03` |
| frame cost in deterministic units | `mosaic budget` | `docs/36` |
| palette cycling and per-plane palette swap | `ms_pal_*`, `cycle=`, `bg_pal=` | `docs/40` |

If a game needs something in that table and it is not there, the table is the
place to add it — not the game.

## 1. Start with a room, not with code

A cart that carries a `room` asset **is** a platformer. That presence is the
declaration; there is no `platformer=1` flag, and there will not be one, because
two ways to say the same thing is two ways to disagree.

```
# my-game.mpj
title=My Game
mode=rich
rating=green
level=assets/level.png 4
room=assets/room.txt
tracks=assets/tracks.txt
sheet player assets/player.png 16 16 4
```

Then the room, as text — the same grid the art is drawn from:

```
....................
....................
.......E............
....................
....P...............
##########.#########
##########.#########
```

| glyph | cell | meaning |
|---|---|---|
| `#` | `MS_CELL_SOLID` | blocks movement and sight |
| `-` | `MS_CELL_ONEWAY` | stand on it, pass through from below; sight passes |
| `/` | `MS_CELL_SLOPE_R` | ramp up to the right; not an occluder |
| `\` | `MS_CELL_SLOPE_L` | ramp up to the left; not an occluder |
| `^` | `MS_CELL_HAZARD` | hurts on contact, does not block |
| `P` | — | player spawn (a marker, not a cell) |
| `E` | — | actor spawn, 12×14 body |
| `.` | `MS_CELL_EMPTY` | nothing |

Two rules that will bite you:

- **`P` and `E` occupy no cell.** They are markers, so the collision grid and the
  art grid stay the same grid. A room drawn with `E` sitting on a `#` has a husk
  standing in a wall.
- **The largest row width defines `w`, the row count defines `h`.** Ragged rows
  are padded with empty, silently. Make them all the same width or geometry will
  be somewhere you did not draw it.

Author once, emit twice: the room text is the source, and the art is generated
from it so a tile can never disagree with the collision underneath it.

## 2. Animation: tracks, then events, then windows

A track is an 8-byte animation record. The thing to internalise is that
**states are stored consecutively in `MS_ACT_*` order**, so `base + state`
resolves — walk is `base + 0`, windup `base + 1`, and so on. That is why an
actor declares a `base` and not a list.

Byte 6 is a **signed stride**, which is how a track flashes backwards (a husk's
telegraph is its walk rows reversed). Negative stride is legal and tested.

Sheet order is append-only, and it is:

```
0 idle   1 walk A   2 walk B   3 air   4 husk   5 huskStep   6 telegraph
7 strike  8 exposed  9 dead  10 spin wind  11 spin blur  12 spin recover
```

Append, never insert. Inserting renumbers every cart in the wild.

Frame events are keyed on **(record, frame index)**, deliberately not on time: a
frame index is the thing an animator can point at. They fire when a frame
*becomes* current, so a held frame fires once, not every tick — and a one-frame
track can carry no event at all, because there is no change to hang it on. That
is a property, not a limitation.

A **cancel window must be earned by a track event.** The window dies with the
track that opened it. If you find yourself wanting "cancel is allowed for 8
frames after the spin starts", the answer is an event on the spin's own frames,
not a timer in C.

## 3. A door, the whole recipe

```c
/* shut */  ms_plat_cell_set(&pl, 12, 9, MS_CELL_SOLID);
/* open */  ms_plat_cell_set(&pl, 12, 9, MS_CELL_EMPTY);

/* from a projectile: pixels, not cells */
ms_plat_cell_set_px(&pl, hit_x, hit_y, MS_CELL_EMPTY);
```

From bytecode:

```
LDI32 r0, 786432     ; 12 << 16  (cell x)
LDI32 r1, 589824     ;  9 << 16  (cell y)
LDI32 r2, 65536      ;  1 << 16  (solid)
CELLSET r0, r1, r2
```

What you get for free, and must not re-implement:

- **Collision follows the array.** Nothing to re-cache.
- **Sight follows the array.** The husk's line of sight and the host's per-seat
  filter read the same cells, so shutting a door hides what is behind it from
  the network with no network code.
- **Bodies are not crushed.** A cell closed on a body ejects it along its
  shallowest axis, four candidates, no solver. A body with no exit stays
  overlapping, because a sealed level should look sealed.

What you must do yourself: **repaint it.** The level's art is a background map
built at build time, so nothing redraws when a cell changes. Draw the open door
with `BGTILE` (or swap a sprite). The runtime will not guess which of the
sixteen tiles in that cell should change, and neither should you — write it down
in the cart.

Refusals are quiet and return `-1`: out of bounds, or a value that is not a
`MS_CELL_*`. A cart that computes a cell from a projectile will eventually
compute `-1`; check the return in a debug build and move on in release.

## 4. A guard that can actually see

```c
ms_occ_world_t w;
ms_occ_grid_world(&w, pl.room.cell, pl.room.w, pl.room.h, 8, 1u << MS_CELL_SOLID);

if (ms_occ_cone(&w, guard_x, guard_y, face_dx, face_dy,
                /*range*/ 120, /*half-angle*/ 35, px, py)) { /* spotted */ }
```

The mask is the whole contract: only `MS_CELL_SOLID` blocks. A one-way platform
is meant to be seen through (that is what "one-way" means) and a slope is a ramp
under your feet, not a wall. If you want a new cell kind to block sight, that is
a data change, not a new branch.

Three answers you get from the same query and should not re-derive:

- `ms_occ_clear` — the boolean.
- `ms_occ_ray` — plus *where*, for a camera or a bullet decal.
- `ms_occ_box_visible` — a body is visible if its centre or any corner is clear.
  A shoulder past a pillar counts. That is what a player expects a hitbox to be.

The query is **closed**: a graze counts as blocked. That is the safe direction —
it costs a camera a couple of pixels and never leaks a position.

## 5. Multiplayer: what the host does, and what you must not do

The host steps one simulation and sends **one state packet per seat**, filtered
by that seat's own sight. A body out of sight goes out frozen where it was last
seen, flagged `MS_NET_EF_UNSEEN`; a body never seen goes out as an id with no
position at all.

Your side of that bargain:

- **Never send a shared packet.** There is no broadcast path in the host any
  more, and adding one back is the whole bug.
- **Treat `UNSEEN` as a memory, not a fix.** Do not interpolate from it, do not
  believe it for hit registration.
- **Keep the rules in the cart.** The host carries a cart, a clock and a seat
  table; it holds no game rules and never invents a body.
- **A slot is an address, not an identity.** Anything that needs to know *who*
  sent a packet belongs in the transport.

## 6. Determinism, or your replays are fiction

- The stream is the VM's and advances only when `RAND` executes. Calling
  `RAND` twice "just to be safe" changes every subsequent value in the match.
- `SEED 0` is legal and means seed zero. The default when a cart says nothing is
  `0x00C0FFEE`, and that is a contract: two units with no `SEED` must agree.
- `RAND dst, bound` is unbiased. `bound <= 0` means the whole 32-bit range. Do
  not do the modulo yourself — that is where the bias comes from.
- **Never let wall-clock time into simulation.** Timers are frame counts. The
  frame budget tool prints host milliseconds labelled advisory for exactly this
  reason.

## 7. Engine noise and ambience: retune, never retrigger

Anything that is *on* — an engine, wind, a reactor — is a **tracked voice**
(`docs/41`), not a repeating sfx. An sfx retriggered to change pitch restarts
its attack, and the player hears a click instead of a sweep.

```
TRKOPEN r2, r0, r1      ; r0 = program, r1 = 900 Hz in 16.16 -> handle in r2
TRKGLIDE r2, r3         ; 100 ms to double the pitch, once
; every frame:
TRKSET r2, r4, r5       ; pitch from speed, level from load
```

The recipe for an engine that reads as an engine, and not as a tone:

1. **Two handles, an octave apart.** A saw at the firing frequency and a second
   at 2× with a third the level. One oscillator reads as a synth note; two read
   as a machine.
2. **Pitch is a function of speed, level of load.** `hz = idle + speed * span`
   in integers; the glide does the smoothing, so do not low-pass your own input.
3. **Glide once, at open.** `TRKGLIDE h, ms` is exponential — it takes `ms` to
   double, whatever the pitch. 60–120 ms reads as an engine; 300 ms reads as a
   synth pad.
4. **Add a little per-frame jitter.** One or two milli-Hz of `RAND`-driven
   wobble at the current pitch is what stops a drone sounding like a test tone —
   and because it comes from the VM stream, it is still deterministic.
5. **Close it when the player leaves the vehicle.** `TRKCLOSE` releases; it does
   not cut. A cut is a click.

Ambience is the same call with the glide left off: open a soft program at a low
level, set the level from how deep the player is, and leave the pitch alone.

Never retune a voice by closing and reopening it — that is the click you were
trying to avoid, with extra steps.

## 8. Before you believe a cart is done

```sh
./build/mosaic build my-game.mpj -o /tmp/my.mcart
./build/mosaic validate /tmp/my.mcart
./build/mosaic run /tmp/my.mcart --frames 600 --seed 1 --shot 600=/tmp/a.png
./build/mosaic budget /tmp/my.mcart --frames 300
```

- `validate` clean.
- Two runs at the same `--seed` and the same script produce the same framebuffer
  hash. If they do not, something reads time or memory it does not own.
- `budget` shows deterministic work, not milliseconds, and the headroom is
  honest. If it is over, the answer is fewer pixels moved, not a smaller screen.
- A screenshot at the frame you care about, looked at with your eyes. Not "the
  test passed" — `gsk`-style screenshot review is cheap and catches what tests
  cannot: a sprite one pixel into the floor, a palette that reads as mud.

## 9. The pitfalls, in the order they will hit you

1. **A `room` asset means platformer.** Adding one to a shooter changes who
   drives the player.
2. **`P`/`E` are not cells.** A husk on a `#` is a husk in a wall.
3. **Ragged room rows pad with empty.** The floor you did not type is not there.
4. **Inserting a sheet frame renumbers the world.** Append.
5. **A one-frame track cannot carry an event.** No frame change, no event.
6. **A cancel window dies with its track.** Do not expect it afterwards.
7. **A cell write does not repaint.** `BGTILE` is yours to call.
8. **`UNSEEN` is a memory.** Interpolating it is a teleport.
9. **Broadcast state is a leak.** One packet per seat, always.
10. **`RAND` order is part of the RNG's contract.** Adding a draw changes the
    stream for every cart that shares the build.
11. **`mosaic budget` measures work, not time.** A P4 number is the only number
    that settles a fill-rate argument.
12. **Half-res is a player option, never a cart setting.** `qfa=1` does not ship.
13. **A tracked voice is on until you close it.** No `ttl`, no note-off — a
    forgotten handle is a drone that outlives its scene, and there are only four.
