# 33 — Input: encoder for fast turn, gyro for fine aim

**Status:** scheme decided. No driver, no engine binding, no game uses it.
The hardware exists — this document is the contract the software has to meet.

## Implemented: one integrator (PLAT-021/022/023/025)

`core/src/ms_aim.c` is the merged integrator, and it is hardware-free on purpose:
a driver's only job is to fill one struct per frame. That is the division of
labour the board forces — the *driver* cannot be written without one, and nothing
else should be waiting on it.

Units are milli-degrees, so the host and the device agree to the milli-degree and
a test can hold a number rather than an impression. `tools/aim_test.c` asserts ten
properties; the three that matter most:

- **The view does not crawl.** Ten minutes of gyro noise at 250 mdeg/s (below the
  0.3 deg/s floor) integrates to exactly 0 mdeg of yaw.
- **Encoder and gyro never fight.** 240 frames of a one-detent pan with wrist
  jitter on top produce zero direction reversals. This is the crossover
  oscillation with a graded handover instead of a sum: while the gyro is working,
  the encoder's share falls to about a quarter, and returns as the wrist settles.
- **A garbage rate cannot spin the view.** 200 deg/s of nonsense is clamped to the
  per-frame ceiling before it is integrated.

The deadband is **soft** — the floor is subtracted rather than muting to zero. A
hard mute loses the slow part of a slow correction and then jumps; subtracting is
linear through the origin, so noise below the floor integrates to zero while a
rate just above it moves the view just a little.

ADS re-weights both sources in opposite directions, as designed: measured on a
3-detent turn, 18 000 mdeg hip against 8 085 mdeg aimed, and at 20 deg/s the gyro
contributes 328 mdeg hip against 525 mdeg aimed.

The motion-sickness floor applies to a turn the player is **driving**, not to a
correction the gyro reports — otherwise the view keeps travelling after the wrist
has stopped, which is its own kind of nausea.

### The sensor layer under it (PLAT-017/018/019, docs/45)

`ms_gyro.c` does the three things that turn a rate into something a game can
trust: bias from an **explicit** calibration (never re-zeroed off a measurement,
which is the rule that stops the crawl), temperature-tracked bias, and averaging
of the samples that arrive between frames. `ms_tilt.c` turns that rate into an
absolute angle with a complementary filter, for the axes that need an angle
rather than a view. Measured, in `tools/gyro_test.c`: ten minutes of an 800
mdeg/s offset after calibration still reads 800, and twenty minutes of 0.2 deg/s
residual bias moves a filtered angle by 151 mdeg instead of 7200.

Still open: PLAT-016 (the ICM-42688-P driver — a board), PLAT-019's shell UI for
the calibration button, PLAT-020 (the real encoder event source), PLAT-024
(persisting the player's sensitivity per cart). The maths those feed is done.

## The scheme

Two devices, two jobs, deliberately not overlapping:

| Device | Role | Character |
|---|---|---|
| **Encoder (ENC0)** | **Fast turning** — coarse yaw, sustained pan | Rate-based. Velocity proportional to rotation speed, clamp at the top end |
| **Gyroscope (ICM-42688-P)** | **Fine aim** — small corrections, tracking a target | Delta-based. Accumulated per frame, deadbanded near zero |
| Face buttons | Fire / aim toggle / reload / interact | Discrete |

The split exists because the two inputs have opposite failure modes. An encoder
cannot make a 0.5° correction — one detent is a step. A gyro cannot sustain a
180° turn without the player's wrists leaving the device. Put the coarse work on
the encoder and the fine work on the gyro and neither has to do the other's job.

**This is the whole reason the encoders replaced analog sticks** (`docs/22` A1,
A2) and the reason the gyro is allowed at all: *"I will NOT ship a drifting
device."* A drifting view is the failure that kills the feature, so the
anti-drift scheme is part of the contract, not an optimisation.

### Hardware targets already written down

From `docs/24` §7, and they are requirements rather than wishes:

| Requirement | Value | Why |
|---|---|---|
| Zero-rate noise density | ≤ 0.01 °/s/√Hz | a 0.3 °/s deadband must sit above the noise floor |
| Output data rate | ≥ 1 kHz | several samples per 60 Hz frame |
| Range | ±250 °/s | resolution where aiming happens |
| Extras | FIFO, INT, on-die temperature | temperature is a second drift lever |

Part: **ICM-42688-P** (U5, $3.10, I²C bus 0, with INT). Bench substitute is a
GY-521/MPU6050 at 0.05 °/s/√Hz — which is **worse than the target**, so bench
tuning of the deadband does not transfer to hardware and must be redone.

### Anti-drift rules (from the existing decision)

1. **Deadband mute.** Below a threshold, output exactly zero. The view must be
   still when the device is still.
2. **Never re-zero off a measurement.** Bias is established by explicit
   calibration and by temperature tracking, never by "the last second looked
   quiet" — that is how drift becomes a slow crawl the player cannot see.
3. **Temperature is a lever that does not touch the deadband.** Bias tracks die
   temperature; compensate there instead of widening the deadband.

## Aiming states

Every shooter in the batch has both, and both are reachable without a menu:

| State | Turn rate | Gyro gain | FOV | Move speed |
|---|---|---|---|---|
| **Hip** | Full | Low (×1.0) | Wide | Full |
| **Aimed (ADS)** | Reduced (×0.45) | High (×1.6) | Narrow | Reduced |

ADS is not a zoom effect on this hardware — it is a **sensitivity change plus a
FOV narrowing**, and the gyro gain goes *up* while the encoder rate goes *down*.
That combination is what makes fine aim feel like fine aim instead of sluggish
turning.

## First person and third person

Both shooters ship **both cameras**, switchable at any time.

| Concern | First person | Third person |
|---|---|---|
| What the player sees | Weapon viewmodel + world | Own character + world, camera behind and above |
| Camera ownership | Rotates with aim directly | Orbits a target point; lags the aim | 
| Occlusion | Walls clip the near plane | Camera must pull in when a wall is behind the player |
| Aim truth | Screen centre | Screen centre, but the world ray starts at the *weapon*, not the camera |
| Cost | 1 world render + 1 viewmodel layer | 1 world render + own character + camera collision queries |

**The aim stays screen-centre in both.** A third-person shooter that aims from
the camera but fires from the body produces the classic "shot the wall beside
the guy" bug; the reticle must be the authority and the body must be made to
match it, not the other way round.

## Challenges — every one is a TODO item

Numbered here, tracked as PLAT-020…PLAT-029 in the root TODO.

1. **320×240 software 3D is unproven.** Both shooters now need a real 3D view at
   native resolution. That is 76,800 px/frame with textured geometry and depth,
   on a 400 MHz P4 with 768 KB. Nothing in the repo has rendered a single 3D
   frame. **This is the batch's single biggest technical risk** and the first
   thing to measure.
2. **Encoder velocity vs gyro delta fight each other.** Two integrators writing
   the same yaw produce oscillation at the crossover. Needs one merged
   integrator with a dominant-source rule, not two systems summed.
3. **Encoder resolution limits fine control.** One detent ≈ several degrees at
   full turn rate. Hip-fire tracking of a strafing target is impossible on the
   encoder alone, which is precisely why the gyro exists — but it means the gyro
   is not optional for a playable shooter, only for a walk-around.
4. **Gyro drift over a 20-minute session.** Deadband plus calibration covers the
   short term; a long session needs either re-centre on demand or temperature
   tracking. Both are PLAT items.
5. **Third-person camera collision.** Pulling the camera in when a wall is behind
   requires an occlusion query per frame — the same primitive as line-of-sight,
   so it should share the implementation (PLAT-030).
6. **Near-plane clipping in first person.** A wall closer than the near plane
   must clip, not smear. A software renderer has to do this explicitly.
7. **Weapon viewmodel animation budget.** A 1P weapon that sways, recoils and
   muzzle-flashes is a sprite layer with its own animation track — it competes
   with actors for the sprite table.
8. **Third-person character animation.** Seeing your own character means a full
   animation set in eight directions, which is FR-2 plus an 8× art multiplier.
9. **Hit registration must agree between cameras.** The same shot must resolve
   identically in 1P and 3P, or switching camera changes the game.
10. **Motion sickness.** Gyro aiming plus a third-person camera that lags is a
    known nausea combination. This needs a sensitivity floor and probably an
    option to disable gyro per cart — a comfort setting, not a difficulty one.

## Out of scope for now

- Analog-stick emulation from encoders is **explicitly excluded** by `docs/24`:
  it discards the fidelity the hardware was chosen for.
- Touch aiming: GT911 exists but a 2.8″ panel under a thumb is not an aim device.

## Update 2026-12-24 — the encoder is stepped (PLAT-062, docs/60)

The integrator above treated an encoder detent as a *rate* and handed authority
between it and the gyro. The designer's call changed both halves: a detent is a
**target** — each click adds its angle to a debt the view pays with a bounded
ramp (accelerate at `enc_accel_md`, brake so it lands exactly, never step by
more than the accel in one frame) — and the gyro's **per-frame delta is added**
to that step rather than blended. Clicks stack, so a fast flick turns at up to
`enc_max_md` per frame. `AIMSTP`/`AIMADS`/`AIMRC` expose it to a cart; the
implementation and the measurements are in docs/60. Driving and flying do not
use this path (a held direction ramps from the D-pad; the gyro goes through
`ms_motion`).
