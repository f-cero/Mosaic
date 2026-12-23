# 36 — The frame budget

*`mosaic budget <cart> --frames N` (PLAT-004). What a frame costs, split by
subsystem, in a way two runs can be compared.*

## The problem it solves

"ms/frame" measured on a developer machine answers the wrong question. It moves
with the host's cache, its scheduler and what else is running. A cart that got
ten percent slower and a laptop that got ten percent busier look identical.

So the tool reports three different things and never conflates them:

| | what it is | reproducible |
|---|---|---|
| **work counters** | what the code actually did: VM instructions, background pixels scanned, sprite pixels tested and written, audio voice-frames | **yes** — identical on every run, and the tool fails if two passes disagree |
| **cost model** | those counters × a published cycles-per-unit table, at a stated clock | yes, given the table |
| **host wall clock** | `clock_gettime` around each phase | no — labelled *advisory* in the output and never load-bearing |

The measurement that gates the hardware is still the P4 run (PLAT-015). This
tool exists so that a regression shows up in a diff on a laptop, months before a
board is on the desk.

## The cost table

Cycles per unit of work, integers, and the *whole* of the model — anything not
listed is assumed free rather than guessed at:

| unit | cycles | what it covers |
|---|---|---|
| VM instruction | 28 | dispatch, a register-register op |
| background pixel | 9 | tile fetch, palette lookup, rank compare |
| sprite pixel tested | 13 | coverage test — the common case, most tests miss |
| sprite pixel written | +11 | on top of the test |
| voice-sample | 22 | one stereo frame of one live voice |
| sequencer tick | 1200 | per SMF event |
| frame fixed | 900 | row copy, OAM rebuild, per-frame setup |

These are estimates from the code's shape, not measurements from silicon. When
the P4 exists, the same counters plus one wall-clock run on hardware give the
correction factor, and the table gets one number changed instead of every number
re-measured.

## It measures the frame path the console has

A profiler that calls the subsystem functions itself can drift from the real
frame: someone adds a step to `ms_core_run_frame` and the tool keeps measuring
the old sequence, reporting a frame that no longer exists.

`mosaic budget` therefore runs three passes:

1. the profiled sequence, timed in three parts;
2. the profiled sequence again — counters and hash must be identical;
3. **`ms_core_run_frame` itself** — the framebuffer hash must equal pass 1.

If pass 1 and pass 3 disagree the tool exits non-zero and says which. That check
caught its own first bug: pass 3 accumulated no counters at all, so it was
comparing zeros to zeros and reporting a difference.

## Today's numbers

300 frames, no input, model at 400 MHz, 16.67 ms budget:

| cart | VM ins | bg px | sprite tests | sprite writes | model ms | host ms | headroom |
|---|---|---|---|---|---|---|---|
| `unbalanced` | 4 | 76800 | 457 | 236 | 2.11 | 0.331 | 87% |
| `star-bunny-32` | 0 | 76800 | 0 | 0 | 2.08 | 0.314 | 88% |
| `current-conflict` | 4 | 76800 | 256 | 95 | 2.09 | 0.335 | 87% |
| `full-send` | 4 | 76800 | 256 | 135 | 2.09 | 0.317 | 87% |
| `lambda-of-doom-tournament` | 4 | 76800 | 256 | 135 | 2.09 | 0.318 | 87% |
| `open-house` | 4 | 76800 | 256 | 135 | 2.09 | 0.318 | 87% |

Read the model column as *shape*, not truth. Two things it says clearly:

* **Render dominates** — about 1.7 ms of a platformer cart's 2.1 ms is the PPU
  scanning 76 800 background pixels. That is the item to watch.
* **The `update` line is VM instructions only** (~0 for the platformer carts,
  whose logic runs in `ms_plat` instead). Their real update cost appears in the
  host wall clock, and the tool prints a note saying so rather than leaving a
  confident 0.000 in the table. Instrumenting the plat runtime is the obvious
  next refinement and is recorded in the ledger.

## What it does not do

- **No plat-runtime counters.** A platformer's update work is invisible to the
  model (see above). Its host time is real but not reproducible.
- **No per-frame peak.** Only the mean over N frames. A cart that stalls once
  every fourth frame reports a comfortable average; a p99 column is the fix.
- **The cost table is unvalidated.** Every number in it is an estimate until a
  P4 run calibrates it. It is written down precisely so that calibration is a
  one-line change.
- **Seeding a cart does not necessarily change its frames.** `--seed` sets the
  VM's stream, and the platformer carts draw nothing from it yet, so two seeds
  produce identical output — visible in this tool, and a correct result rather
  than a bug. When the Director starts drawing from `RAND`, the hash moves.
