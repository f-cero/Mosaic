# 34 · Platformer runtime

**Status:** implemented 2026-12-22 (`core/src/ms_plat.c`, `tools/plat_test.c`).
Unbalanced is the first cart that runs on it.

## Why this exists separately from the VM

The bytecode VM is the right place for game logic: it is deterministic, it is
what the Studio exports, and a cart that needs an enemy patrol should express it
as nodes. It is the wrong place for **a body**. A platformer's feel is a set of
constants and an order of operations — gravity before the move, coyote time
after the ledge, the dash clamp after gravity and not before — and every one of
those decisions is a line of code the designer needs to tune as a unit.

So the split is: the VM owns *what happens in the level*, the platformer runtime
owns *what the player's body does, and what the world does to it*.

## Room format

A room is authored as text, one character per 8×8 cell, and packed into the
cart as asset kind 13 (`room`):

```
u16 w | u16 h | u16 spawn x | u16 spawn y | w*h bytes of cell kinds
```

| Char | Cell | Blocks | Notes |
|---|---|---|---|
| `.` | empty | no | |
| `#` | solid | every side | |
| `-` | one-way | from above only | jump up through it, land on it |
| `/` | slope, rises right | as a surface | 8 px of rise per cell; chains into ramps |
| `^` | hazard | no | hurts on contact; pits and spikes |

`games/unbalanced/art/make_room.py` is the single source: it writes `room.txt`
(collision) and `level.png` (art) from one grid, so the two cannot disagree.
The build refuses a room that does not parse, and the cart validator refuses a
`room` asset with an impossible size.

**A cart that carries a `room` asset is a platformer.** Presence is the
declaration — there is no manifest flag that can drift out of sync with the
asset, and no cart can claim to be one without shipping the collision data.

## The body

| Property | Value |
|---|---|
| Body | 6 × 14 px, 6 × 8 while sliding |
| Position | feet centre, 16.16 fixed point |
| Integration | at most 1 px per substep, so no dash can tunnel |

| Verb | Binding | Constant |
|---|---|---|
| Run | D-pad | accel 0.40, max 2.20 px/frame (132 px/s) |
| Jump | A | 4.6 px/frame, apex ≈ 37 px |
| Double jump | A in air | 4.1 px/frame, +63 px total |
| Dash | B | 5.2 px/frame for 9 frames ≈ 47 px, 24-frame cooldown |
| Slide | Down on ground | 4.0 px/frame for 20 frames, body halves |
| Wall cling | hold into a wall in air | fall clamped to 0.9 px/frame, one wall jump |
| Spin attack | R | 14 frames |
| Shoot | L | 10-frame cooldown |

Forgiveness is deliberate and measured: coyote time 5 frames, jump buffer 6
frames, and a 1 px step-up assist that walks slopes without a jump. None of
these are feel-guesses — each one is a constant in `ms_plat.c` with a test that
would catch a change.

## What is verified, and how

`tools/plat_test.c` drives the same `ms_plat_update` the console runs, on a
fixed test room, and asserts the arithmetic. Current result — 12 checks, 0
failures:

| Check | Measured |
|---|---|
| Stand 120 frames | no sink, no drift |
| Input latency | velocity changes on the **same frame** (≤ 2 frames required) |
| Run | 2.2 px/frame exactly, 82 px in 40 frames |
| Jump apex | 36 px (predicted 37) |
| Double jump | 63 px vs 37 px single |
| Dash | 57 px in 21 frames |
| One-way | jumps through, lands on the top surface at y=128 |
| Slope | climbs 7 px walking the ramp |
| Hazard | 3 → 2 hp, hurt event raised |
| Wall cling | held, fall clamped at 0.9 px/frame |
| Collision query | solid vs open air correct |

## What this does not do yet

- **No enemies.** UB-004 is the next item; the runtime has no actor concept.
- **Shots are an event, not an object.** L reports `MS_PEV_SHOOT` and the shell
  plays a sound; nothing is spawned or collided yet.
- **Sprite animation is a 4-frame stand-in**, not tracks (FR-2 / PLAT-027).
- **No moving platforms, ladders, or water.** Those are new cell behaviours and
  each one needs its own test.
- The constants are tuned against the arithmetic, not against a hand on a pad.
  The first playtest will move them, and the tests exist so that moving them is
  a decision rather than a regression.
