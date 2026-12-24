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
      | u8 player_anim | u8 player_sheet
      | u8 n_actors | n_actors * (u8 x | u8 y | u8 kind | u8 dir | u8 anim | u8 sheet)
```

Three shapes decode, distinguished by total size alone (only one can fit):
`cells`, `cells + 1 + 4n` (the old 4-byte actor records), and the form above.
The build writes the widest; older carts keep playing. The size arithmetic has
to include the count byte — getting that wrong shipped a room one byte short,
which is why `plat_test` now round-trips a crafted v2 buffer.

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
fixed test room, and asserts the arithmetic. 29 checks, 0 failures, wired into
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
| Room v2 | a crafted buffer round-trips the player track and a per-actor track |
| Room v1 | an older cart still decodes, reported with no track (0xFF) |
| Anim clock | counts inside a track, resets to 0 on every track change |
| Stride | `-2` resolves 6,4,6,4; `0` steps one frame; past frame 0 clamps |
| Frame events | a footstep fires per frame arrival (~7.5 ticks apart), never per tick |
| Held frame | an event on a one-frame track fires once on arrival, then never |
| Cancel window | opens and closes on the frames the cart names |
| Cancel dash | a dash inside the window ends a committed spin early |
| Window lifetime | a window dies with the track that opened it; the next spin starts shut |

## Reading a fight: the trace

`mosaic run --trace` now carries the platformer's numbers beside the VM's:

```json
{"f":60,...,"plat":{"hp":2,"og":1,"x":29.30,"y":208.00,
                    "a":[{"st":3,"t":29,"x":40.90,"up":1}]}}
```

`st` is the actor state (0 walk, 1 windup, 2 strike, 3 recover, 4 dead), `t` is
the frames left in it. Pixels lie about a 16 px sprite; state ids and frames of
warning do not.

## Animation tracks (UB-002 / FR-2)

Before this, `ms_game.c` picked a frame by index from C: `fi = 1 + ((frame/6)&1)`
and a `switch` over actor state. That works for one enemy and fails the moment
there are twelve, and it means every new walk cycle needs a code change.

Now the cart carries the tracks and the runtime only owns the clock:

- `tracks.txt` (referenced as `tracks=` in the manifest) lists `anim` records in
  order — `first`, `count`, `fps`, `loop` — then claims a base for the player and
  per actor kind. The build packs them as a normal `MS_A_ANIM` asset (kind 10).
- States are stored **consecutively in `MS_ACT_*` order**, so a track resolves as
  `base + state`. No name lookup on the device, no per-frame VM writes.
- The runtime keeps `anim_t` — frames spent in the current state — and resets it
  exactly when the state changes. The player's key is the same expression the
  drawing side used to compute its frame index, so a track change *is* a reset and
  the two can never disagree.
- `anim_base == 0xFF` means "no track", and drawing falls back to the old index.

| Track | Records | Frames |
|---|---|---|
| player idle / walk / air / slide / spin | 0–4 | 1 / 2 (8 fps) / 1 / 1 / 1 |
| husk walk / windup / strike / recover / dead | 5–9 | 2 (6 fps) / 2 (10 fps, strobe) / 1 / 1 / 1 |

A record also carries a **stride** (byte 6 of the 8, previously padding): the step
between frames, default 1, negative to strobe backwards. The husk's wind-up is
`first=6 count=2 stride=-2`, which flashes telegraph → **walk** → telegraph. It
was `first=6 count=2` at first, which strobed telegraph → *strike*: two amber
poses, so the "flash" was amber-to-amber and the warning replaced itself with the
lunge pose — the one thing a wind-up must never look like. Contiguous records
alone cannot express a flash back to an earlier frame, which is why the stride
exists.

Measured, body colour per frame during the 30-frame wind-up:

| frame | at | body |
|---|---|---|
| 9 | 0 | amber (99 px) |
| 15 | 6 | grey (115 px) |
| 21 | 12 | amber (99 px) |
| 27 | 18 | grey (115 px) |

These counts came out identical before and after `ms_rgb565` began rounding
instead of masking (PLAT-046), and a byte-level A/B of the same project built
with both packers shows why: the change moves palette VALUES and leaves cart
size (8,066 B) alone. The classifier is threshold-based, so a shift of a few
code points inside "amber" does not move the count. Do not read an unchanged
count as "nothing changed".

The sheet was re-ordered so a cycle's frames are adjacent (walk A and walk B are
1 and 2, not 1 and 3), because `first + count` cannot express a gap. That
re-order is the reason the sheet now reads idle, walk A, walk B, air.

A track that points past the end of the table **fails the build** rather than
silently drawing the wrong frame.

### Per-actor overrides (PLAT-027, 2026-12-24)

`tracks.txt` may also name one actor directly, by its spawn index in the room's
scan order (row by row, the nth `E`):

    actor 0 sheet=0 anim=12      # this one husk plays a different track
    actor 3 sheet=0 anim=none    # and this one plays no track at all

Both keys are required; `anim=none` opts the actor out of its kind's track;
`sheet=` picks another sprite sheet. Overrides are applied after the per-kind
defaults, so an override wins and every other actor of the kind inherits.
Refused at build time (code 6): an index no actor has, or a bad key/value.
At runtime nothing changed — `ms_actor_t` already carried `anim_base` and
`sheet` per actor, and room v2 already round-trips them (`plat_test` 18-20).

Verified on `unbalanced`'s demo cart: an override equal to the kind default
(husk, `anim=5`) builds a **byte-identical** cart to the baseline; `anim=1` and
`anim=none` each produce a different cart; `actor 9` (there is one actor) fails
the build with `6 a bad actor override`.

## Frame events (FR-2, second layer)

A track could animate, but it could not say what a frame *means*: which one is a
footstep, which one opens the window where a committed move may be cancelled.
That is now a cart-carried asset (`MS_A_EVENTS`, kind 14).

- Events are keyed on **(animation record, sheet frame)** — the frame number the
  drawing side shows, which is the number an animator can point at.
- An event fires when its frame **becomes** current, so it is a pulse: a footstep
  plays once per arrival, not once per tick. A one-frame track cannot carry an
  event at all, because no frame ever changes to hang one on.
- An event naming a frame its track does not show **fails the build**. The
  reachable set is the span from `first` to `first + (count-1)*stride`, so a
  backward-striding track validates from the other end.

Authoring, in `tracks.txt`:

```text
event anim=1 frame=1 ev=footstep    # walk A plants the left foot
event anim=1 frame=2 ev=footstep    # walk B plants the right
```

The runtime keeps `p.ev` (this frame's `MS_TEV_*` bits), `p.cancel_ok`, and
`p.anim_frame`. Measured on the built cart, walking right from spawn: `ev=1` on
frames 2 and 10 — 7.5 ticks apart, which is 8 fps over a 2-frame cycle.

### The cancel window

`MS_TEV_CANCEL_OPEN` / `MS_TEV_CANCEL_CLOSE` set and clear `cancel_ok`. A spin is
committed — a dash does not shorten it — **except** inside an open window, where
pressing B ends the spin early and raises `MS_PEV_CANCEL`. The window has to be
earned by a track event, so it cannot be a per-frame permission the player holds
for free.

### It is live in the game, not just in the test

The spin track has three poses — wind, blur, recover — appended to the sheet as
frames 10-12 so no existing index moves. At 12 fps all three land inside one
14-tick spin, and the window sits on the **recovery** pose, because that is the
frame where a player who spun too early wants out. The close event sits on the
wind pose, so the window shuts when the cycle restarts instead of staying open on
a technicality.

Measured on the built cart, holding right and pressing R at tick 60: the open
event fires on tick 10 as the recovery pose appears, `co=1` on ticks 10-13, and the
window shuts on tick 14 when the spin ends and the track changes. Pressing B inside
that window ends the spin on tick 11 — two ticks early — and `--trace` reports
`pe` carries `MS_PEV_CANCEL` (512) on the frame it happens — 516 that tick,
because the dash sets a bit of its own as well.

Two things that only showed up once the window was reachable in play:

- **A window has to die with the track that opened it.** A track whose open event
  fired and whose close event never came round left `cancel_ok` set, so the *next*
  spin was cancellable from its first tick — a permission the player never earned.
  Changing track now clears it (check 29).
- **The event scan ran before the clock update**, so a track's first frame fired its
  event one tick after the frame appeared. The clock now steps first, which makes
  "fires on the tick its frame becomes current" literally true.

## What this does not do yet

- **One enemy, one behaviour.** A second kind is new behaviour, not a new number.
- **Shots are an event, not an object.** L reports `MS_PEV_SHOOT` and the shell
  plays a sound; nothing is spawned or collided yet.
- **Tracks are per-kind by default, per-actor on request** (`actor N` lines,
  see above). Events are still per-track, not per-actor: two actors that share
  a track share its event list.
- **Events are per-track, not per-actor.** Two husks share one event list,
  for the same reason they share one track.
- **No moving platforms, ladders, or water.** Each is a new cell behaviour with
  its own test.
- **The constants are tuned against arithmetic, not against a hand on a pad.**
  The first playtest will move them, and the tests exist so that moving them is
  a decision rather than a regression.
