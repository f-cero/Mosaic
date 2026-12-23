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
- **The cost table is unvalidated.** (2026-12-22: the table gained rows for the
  platformer runtime and the occlusion ray; it lost none of its uncertainty.) Every number in it is an estimate until a
  P4 run calibrates it. It is written down precisely so that calibration is a
  one-line change.
- **Seeding a cart does not necessarily change its frames.** `--seed` sets the
  VM's stream, and the platformer carts draw nothing from it yet, so two seeds
  produce identical output — visible in this tool, and a correct result rather
  than a bug. When the Director starts drawing from `RAND`, the hash moves.

## Work the platformer runtime reports (2026-12-22)

`mosaic budget` used to print `0.000` update cost for every platformer cart,
because the model's update line counted VM instructions and those carts run their
logic in C. The fix is counters, not a bigger estimate: `ms_plat.c` counts cells
read (one reader, `cell_at`, so collision, hazards and ground probes are all in
it), one-pixel movement substeps, and actor-frames; `ms_occ.c` counts sight rays
and the cells each DDA walk crosses. `mosaic budget` charges them through five
new rows:

| unit | cycles | what it is |
|---|---|---|
| `CYC_CELL` | 12 | bounds check, byte load, compare — one cell read |
| `CYC_SWEEP` | 38 | one 1-px movement substep, excluding its own cell reads |
| `CYC_ACTOR` | 700 | one actor-frame: state machine, timers, its sight ray |
| `CYC_RAY` | 95 | entering a ray: setup plus one divide per axis |
| `CYC_PLAT_FIXED` | 420 | per frame: input, camera lerp, animation clock |

These are counters, not measurements, and the split matters: a cell read is
counted once wherever it happens, so a sweep's probes are *not* folded into
`CYC_SWEEP` — otherwise the same work would be paid for twice.

`unbalanced` now reports 27.7 cells read and 1.2 substeps per frame standing
still, 0.004 ms of update, and 1.762 ms total at 400 MHz. The numbers are small
because the level is small; the point is that they are numbers derived from work
rather than a zero.

### Peak and p99

A per-frame average hides the frame that drops. The model now keeps a per-frame
series and reports the worst frame and the 99th percentile beside the mean:

```
    total             1.762 ms   10.6% of budget
      worst frame     1.786 ms   (frame 224)
      p99 frame       1.786 ms   10.7% of budget
```

`unbalanced`'s worst frame is 24 µs above its mean, which is the landing-into-
death-frame case; a cart with a waterfall and eight actors will show a real
spread, and that spread is what the P4 run has to survive.
