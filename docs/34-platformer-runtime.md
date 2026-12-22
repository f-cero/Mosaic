# 34 · Platformer runtime

**Status:** implemented 2026-12-22 (`core/src/ms_plat.c`, `tools/plat_test.c`).
Unbalanced is the first cart that runs on it: one room, six verbs, one enemy.

## Why this exists separately from the VM

The bytecode VM is the right place for game logic: it is deterministic, it is
what the Studio exports, and a cart that needs an enemy patrol should express it
as nodes. It is the wrong place for **a body**. A platformer's feel is a set of
constants and an order of operations — gravity before the move, coyote time
after the ledge, the contact test after the move but judged by the state the
move began in — and every one of those is a line of code the designer tunes as a
unit.

So the split is: the VM owns *what happens in the level*, the platformer runtime
owns *what the player's body does, and what the world does to it*.

## Room format

A room is authored as text, one character per 8×8 cell, and packed into the
cart as asset kind 13 (`room`):

```
u16 w | u16 h | u16 spawn x | u16 spawn y | w*h bytes of cell kinds
      | u8 n_actors | n_actors * (u8 x | u8 y | u8 kind | u8 dir)
```

| Char | Cell | Blocks | Notes |
|---|---|---|---|
| `.` | empty | no | |
| `#` | solid | every side | |
| `-` | one-way | from above only | jump up through it, land on it |
| `/` | slope, rises right | as a surface | 8 px of rise per cell; chains into ramps |
| `^` | hazard | no | hurts on contact; pits and spikes |
| `P` | spawn | — | a marker, not a cell |
| `E` | one actor | — | a marker, not a cell; appended to the actor table |

`P` and `E` occupy no cell, which is the point: **the collision grid and the art
grid are the same grid**, so an enemy can never be authored floating in a wall
and the level art can never disagree with where things are.

`games/unbalanced/art/make_room.py` is the single source: it writes `room.txt`
(collision) and `level.png` (art) from one grid. The build refuses a room that
does not parse; the cart validator refuses a `room` asset with an impossible
size; unpacking tolerates a room with no actor table.

**A cart that carries a `room` asset is a platformer.** Presence is the
declaration — there is no manifest flag that can drift out of sync with the
asset.

## The body

| Property | Value |
|---|---|
| Body | 6 × 14 px, 6 × 8 while sliding |
| Position | feet centre, 16.16 fixed point |
| Integration | at most 1 px per substep, so no dash can tunnel |

| Verb | Binding | Constant |
|---|---|---|
| Run | D-pad | accel 0.40, max 2.20 px/frame (132 px/s) |
| Jump | A | 4.6 px/frame, apex ≈ 36 px |
| Double jump | A in air | 4.1 px/frame, +63 px total |
| Dash | B | 5.2 px/frame for 9 frames ≈ 57 px, 24-frame cooldown |
| Slide | Down on ground | 4.0 px/frame for 20 frames, body halves |
| Wall cling | hold into a wall in air | fall clamped to 0.9 px/frame, one wall jump |
| Spin attack | R | 14 frames, **40-frame cooldown** |
| Shoot | L | 10-frame cooldown |

Forgiveness is deliberate and measured: coyote time 5 frames, jump buffer 6
frames, a 1 px step-up assist that walks slopes without a jump. None of these
are feel-guesses — each is a constant in `ms_plat.c` with a test that would
catch a change.

## UB-004 · the husk

One enemy, and the whole of it is a reading test. Three visual states, and only
one of them can hurt you.

| State | Sprite | What the player sees | Can hurt |
|---|---|---|---|
| walk | grey body, red eye band | it is patrolling | no |
| windup | **amber body**, same silhouette | it stopped and flashed | no |
| strike | amber, leaning, claws out | it is committed — 14 frames | **yes** |
| recover | grey, **eyes dark** | it is exposed | no |

| Number | Value | Why |
|---|---|---|
| Sight | 56 px, needs clear line of sight | standing behind the pillar is genuinely safe |
| Windup | 30 frames (0.5 s) | five visual flashes; long enough to react at 320×240 |
| Strike | 14 frames at 3.4 px/frame = 47 px | it either reaches you or it does not |
| Recover | 36 frames (0.6 s) | long enough to punish, short enough to stay tense |
| Patrol | 0.5 px/frame | visibly slower than the player's 2.2 |

**The rule is one sentence: if it did not flash, it cannot hurt you.** A husk's
body is not a hazard; only the lunge is. That is what lets a player walk into a
patrolling husk, learn the shape of the thing, and only then learn that the
flash is the threat. It also means the telegraph is not decoration — remove it
and the enemy is unfair, because there is no other signal.

Two answers, both intentional:

- **Spin (R)** — kills it in any state, but costs a 40-frame cooldown. Without
  the cooldown the telegraph stopped mattering in the first playable build: the
  test now fails if the spin can be mashed.
- **Stomp** — land on it, and you bounce (¾ jump velocity). Works in any state.

Only the lunge damages, and a lunge that lands stops the husk where it hit —
it commits, connects, and is left exposed next to you. A lunge that meets a wall
also ends the attack, so scenery is a third answer.

Two bugs this contract caught, both invisible in a screenshot and both found by
the trace:

1. The contact test ran *before* the state machine advanced, so a lunge that
   arrived on its last frame was already in recovery when it touched you — the
   enemy dealt exactly zero damage and looked like it worked.
2. The spin cooldown was stored in the dash cooldown, which the "standing on
   the ground" recharge cleared, so the cooldown never lasted.

## What is verified, and how

`tools/plat_test.c` drives the same `ms_plat_update` the console runs, on a
fixed test room, and asserts the arithmetic. 17 checks, 0 failures, wired into
`ctest` (`mosaic_plat`):

| Check | Measured |
|---|---|
| Stand 120 frames | no sink, no drift |
| Input latency | velocity changes on the **same frame** (≤ 2 frames required) |
| Run | 2.2 px/frame exactly, 82 px in 40 frames |
| Jump apex | 36 px |
| Double jump | 63 px vs 36 px single |
| Dash | 57 px in 21 frames |
| One-way | jumps through, lands on the top surface at y=128 |
| Slope | climbs walking the ramp |
| Hazard | 3 → 2 hp, hurt event raised |
| Wall cling | held, fall clamped at 0.9 px/frame |
| Collision query | solid vs open air correct |
| Husk patrol | moves, turns at terrain, never leaves the floor |
| Husk telegraph | stands still for the full wind-up; walking out of it costs nothing |
| Husk lunge | a lunge you stood in costs 1 hp |
| Spin counter | kills without taking a hit |
| Stomp | kills, and bounces the player |
| Spin cost | 2 spins in 60 frames of mashing, not 13 |

## Reading a fight: the trace

`mosaic run --trace` now carries the platformer's numbers beside the VM's:

```json
{"f":60,...,"plat":{"hp":2,"og":1,"x":29.30,"y":208.00,
                    "a":[{"st":3,"t":29,"x":40.90,"up":1}]}}
```

`st` is the actor state (0 walk, 1 windup, 2 strike, 3 recover, 4 dead), `t` is
the frames left in it. Pixels lie about a 16 px sprite; state ids and frames of
warning do not.

## What this does not do yet

- **One enemy, one behaviour.** A second kind is new behaviour, not a new number.
- **Shots are an event, not an object.** L reports `MS_PEV_SHOOT` and the shell
  plays a sound; nothing is spawned or collided yet.
- **No sprite tracks.** The 9-frame sheet is drawn by frame index from C
  (FR-2 / PLAT-027 is still the proper answer).
- **No moving platforms, ladders, or water.** Each is a new cell behaviour with
  its own test.
- **The constants are tuned against arithmetic, not against a hand on a pad.**
  The first playtest will move them, and the tests exist so that moving them is
  a decision rather than a regression.
