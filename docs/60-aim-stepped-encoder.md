# 60 — Aim: a stepped encoder and a gyro (PLAT-062)

*2026-12-24.* The shooter aim model `docs/33` describes, with the encoder's
click changed and the chain made reachable from a cart.

## The model

| input | what the player does | what the engine does |
|---|---|---|
| encoder | clicks, discrete detents | a click adds `detent_md` (6°) to a **debt** — the angle the view still owes — and the view *pays* the debt with a bounded ramp |
| gyro | moves the wrist | `ms_motion` conditions the rate; the per-frame delta (300 mdeg/s deadband) is **added** to the step the ramp produced |

A click is a target, not a jump. The view accelerates toward it at
`enc_accel_md` (1500 md per frame per frame), is capped at `enc_max_md`
(12 000 md/frame = two clicks a frame), and decelerates so that it lands on the
debt exactly. The fastest step it may take this frame is the largest `v` whose
discrete stopping distance, `v + (v−a) + (v−2a) + …`, fits inside the debt:

    desired = brake_limit(|debt|, accel, cap)       /* binary search, integer */
    step   += clamp(desired − step, ±accel)
    done    = min(step, debt);  debt −= done

The ramp is integer end to end, so the host and the device agree to the md.

One click, defaults, 60 Hz: **1500 → 3000 → 1500 md, then 0** — 6° in three
frames. Never one 6000 md frame: the encoder part of the turn changes by at most
`enc_accel_md` from one frame to the next (the gyro part can add its own small
delta on top).

Clicks stack. One click a frame for six frames peaks at 6000 md/frame and pays
36 000 md exactly; the cap (12 000) is what a faster crank heads for. A reversal
cancels the debt: two detents, three frames, two detents back = 0 md where it
started.

The gyro's delta is added, not blended: 120 frames of a click a frame with a
15°/s wrist on top differ from `encoder + gyro` on **0 of 120** frames.

ADS re-weights both, in opposite directions: three detents pay 18 000 md hip
against 8 085 md aimed; at 20°/s the gyro contributes 328 md hip against 525 md
aimed, per frame.

`turn_floor_md` (PLAT-025) stays in the cfg as the floor the ramp aims for; the
braking limit is what wins, so a move too small to reach the floor is simply paid
in one frame rather than overshot.

## The cart seam

    AIMSTP dst, axis     dst ← turn this frame, 16.16 degrees (+ = right)
    AIMADS on            1 while aim-down-sights is held
    AIMRC reg            recentre on the body's facing in register a (16.16°)

`axis` is the gyro axis the cart calls yaw (0 X, 1 Y, 2 Z — the mapping is the
cart's, as with `GYRO`). The encoder detents arrive in a new `ms_input_t` field,
`enc_delta` (the driver reads the quadrature counter into `ms_enc` and copies
the frame delta). `ms_game_t` carries `aim`, `aim_cfg` (defaults) and
`aim_ready`; a cart that never issues `AIMSTP` pays nothing.
`mosaic run --script` takes `enc=N` for the detents and `gyro=x,y,z` as before.

## The demo: `tools/aim_demo.c`

    ./aim_demo out/ [frames]      -- 480 frames, 320×240

Four panels on one screen:

| panel | what it shows |
|---|---|
| A (top left) | the knob: amber pointer = where the knob clicked to, cyan = where the view is. The gap is the debt being paid |
| B (top right) | a circular spirit level: the bubble is the wrist angle integrated from the gyro rate — fine aim, staying near centre while the knob turns |
| C (bottom left) | the compass: white needle = view direction, amber = knob's commanded direction |
| D (bottom right) | last 154 frames of the turn in md/frame: encoder step (amber), total (white), gyro delta (green) |

Script: 45 frames of sub-deadband stillness; a 90-frame wrist sweep; one click
at f=120; a four-click flick at f=180–186; three back at f=250–254; an
eight-click crank f=310–317; a second wrist sweep f=380–440. 480 frames: 10 net
clicks, final yaw 77 318 md, debt 0, peak encoder step 6000 md/frame, no frame
whose encoder step changes by more than 1500 md.

## Verified

`aim_test` 19 checks: exact landing, no snap, accel bound (clicks, flick,
reversal), stacking, no crawl (10 min sub-deadband noise), rate integration
(9 660 md for a second at 10°/s), the additivity check above, reversal, ADS
both ways, clamp, floor, recentre (drops the debt in flight), determinism, wrap,
and the opcode seam: an `AIMSTP` program returns 1695 md on frame 1 and 3195 md
on frame 2 (16.16°) and moves the game's own `ms_aim_t`. ctest 24/24.

## Graph nodes

A `.mpj` graph reaches all three opcodes:

| node | form | emits |
|---|---|---|
| `aimstp axis=N` | expression **or** statement | `AIMSTP dst, axis` — the value is the turn this frame in 16.16 deg (+ = right); as a statement the turn is discarded |
| `aimads on=0|1` | statement | `AIMADS on` — 1 while aim-down-sights is held, 0 on release |
| `aimrc facing=X` | statement | `AIMRC reg` — recentre on the body's facing in degrees; link a value pin instead of `facing=` for a computed facing |

`axis` picks the gyro axis the cart calls yaw (0 X, 1 Y, 2 Z), default 1.

Probe (`save=1024 4 console`, one frame, `--script "0-0 enc=1 gyro=0,0,0"`):
`aimstp` (leaf, value → `setglobal index=0`) = **98304** (1500 md, first ramp
step of one click), then `aimads on=1` and a second `aimstp` → `setglobal
index=1` = **196608** (3000 md: debt 4500 + ADS detent 2695 = 7195, brake limit
3898, step 1500 → 3000). `aimrc facing=90` clears the debt; a statement `aimstp`
after it runs clean; `savewr slot=0 count=4` writes `98304, 196608, 0, 0`.
With `gyro=0,720000,0` (Y) the first value grows past 98304; with the rate on X
it stays 98304.

## What is not done

- Tuning is `ms_aim_defaults`; an `aim=` manifest record (detent, accel, cap,
  ADS scales) is the intended home for a cart's numbers.
- No hardware feed: the encoder is scripted (`enc=N`), the gyro is the
  `--script gyro=` path through `ms_motion`.
- The aim is one yaw; camera roll stays PLAT-081, pitch is the cart's.
