# TODO — master ledger

Every open item broken to its smallest actionable unit. An item is one thing a
person can finish and demonstrate. Items are referenced by id from the design
documents; `FEATURE-REQUESTS.md` files explain *why* a gap matters, this file is
*what to do about it*.

Rules for this list, from `QUALITY.md`:

- No item is "done" until it has a measurement or an artifact behind it.
- An item that is blocked names its blocker. A blocked item stays open.
- Nothing is deleted when it is superseded — it is marked `SUPERSEDED` with the
  id that replaced it, so the history stays legible.

**Corrected 2026-12-23.** Three things were wrong with this list and are fixed
here: PLAT-056 described a defect that had already been fixed, the entire 3D
ledger was filed under a section headed "Authored music", and the status table
below was a day stale on aiming, networking and ratings. Two buildable items had
no id at all until the demand audit below.

## Where things stand (2026-12-23)

| Area | State |
|---|---|
| Five game projects | Scaffolded; 5 carts build + validate. `unbalanced` is the only one with real play in it (movement, tracks, collision, one enemy) |
| Platform resolution | 320×240 confirmed as baseline; QFA is opt-in (`QUALITY.md` Rule 1) |
| 3D renderer | **Landed and measured** (`docs/51`): walls, floor/ceiling, billboards, per-column occlusion, object-count culling, fog, material palettes, per-object opacity. No cart uses it yet — see CC-001, shelved as a tech demo |
| Shooters | First and third person. Renderer exists; a cart, a camera switch and a viewmodel do not |
| Aiming | Stepped-encoder aim + gyro add: `AIMSTP`/`AIMADS`/`AIMRC` reachable from a cart, `aim=` tuning record, player sens folds in at bind (`ms_game_bind_prefs`), demo in `tools/aim_demo.c` (PLAT-062, docs/60) |
| Content rating | Three tiers defined; `rating=` manifest field done; launcher badge open (PLAT-032) |
| Saves | Format, CLI, torn-write tests and the cart runtime wiring done (PLAT-031, docs/59); hardware NVS home unmeasured |
| Networking | Netcore + authoritative host + 4-seat loopback soak done (PLAT-038); cable transport and a two-device test open |
| LoRa | Present in hardware, **assigned to no game** — PLAT-040 |

## Per-game lists

- [`games/current-conflict/TODO.md`](games/current-conflict/TODO.md)
- [`games/lambda-of-doom-tournament/TODO.md`](games/lambda-of-doom-tournament/TODO.md)
- [`games/full-send/TODO.md`](games/full-send/TODO.md)
- [`games/unbalanced/TODO.md`](games/unbalanced/TODO.md)
- [`games/open-house/TODO.md`](games/open-house/TODO.md)

## What the games are actually waiting on (audit, 2026-12-23)

Every engine gap named in the five `FEATURE-REQUESTS.md` files, against whether
it has a ledger id. Read across, the demand is much narrower than the ledger
suggests — and it names eight features this list had never opened.

| A game asks for | Games | Ledger id | State |
|---|---|---|---|
| Cartridge save actually wired into the runtime | CC, FS, OH, UB | PLAT-031 | **done (docs/59)** |
| 3D renderer at 320×240 | CC, LD | PLAT-006 | done |
| Depth-sorted billboards, occluded | CC, LD | PLAT-007/058 | done |
| Third-person camera with pull-in | CC, LD | PLAT-009 | open |
| Identical hit registration in 1P and 3P | CC, LD | PLAT-010/012 | open |
| Weapon viewmodel layer | CC, LD | PLAT-011 | open |
| Encoder + gyro aiming | CC | PLAT-021/022/054 | **done — PLAT-062, docs/60** |
| Sprite animation tracks | UB, LD, OH, CC | PLAT-027 | **done (per-actor overrides)** |
| Multi-layer parallax | UB, star-bunny | PLAT-028 | **done — docs/64** |
| Line-of-sight / vision cone | CC | PLAT-026 | done |
| Mutable tile cells | LD | PLAT-034 | done |
| Tile collision with slope/one-way | UB | PLAT-035 | done |
| Palette cycling / per-plane swap | UB, LD | PLAT-036 | done |
| Deterministic seeded RNG | UB | PLAT-033 | done |
| Pitch-tracked synth instrument | FS | PLAT-037 | done |
| `QFA-TEST.md` convention for test builds | platform | PLAT-002 | open |
| Topology A host + clients | CC, LD, FS, OH | PLAT-038 | **netcore + host done; transport open** |
| Encoder-driven radial UI | CC (squad), OH (phrases) | PLAT-063 | **done — docs/61 (labels wired)** |
| Bitmap text renderer (HUD, titles, labels) | all five games, radial labels | PLAT-085 | **done — docs/62** |
| Full-featured text: cart fonts, SVG import, sizes, effects, cost | all five games, radial labels | PLAT-086 | **done — docs/63** |
| Vehicle motion primitive | CC | — | **no id — PLAT-064** |
| Affine ground plane, per-scanline | FS | PLAT-065 | **done — docs/66** |
| Per-sprite depth scale | FS | PLAT-066 | **done — docs/66** |
| Split-screen, two viewports | FS (optional) | — | **no id — PLAT-067** |
| Avatar layers under the OAM cap | OH | — | **PLAT-068 — done, docs/68** |
| Room authoring (headless CLI + MCP) | OH | — | **PLAT-069 — done, docs/65** |

## Order of work

Not a schedule — the reasoning that picks the next thing, so a rabbit hole has
something to be measured against. Highest leverage first, where leverage is *how
many games stop waiting*, not how interesting the problem is.

1. **PLAT-062 — the aim chain reaches a cart.** In flight, blocks nothing else,
   and is the difference between "a game can aim" and "a game can read a rate and
   guess". Anything already written against `GYRO` should be checked once it lands.
2. **PLAT-031 — saves wired into the runtime.** Four of five games need it and
   the hard part (the format, the torn-write sweeps) is already done.
3. **PLAT-063 — the encoder radial — done, docs/61 (2026-12-24).** `radial=`
   record, `RADOPN`/`RADSTP`/`RADIDX`, four graph nodes, the ring drawn into the
   reserved OAM band. Two games, one widget, and the whole input story for
   Open House.
4. **PLAT-027 per-actor overrides, then PLAT-028 parallax.** Cheap, three games,
   and both are already established mechanisms that only lack the last mile.
5. **PLAT-009/010/011** — the two cameras and the viewmodel, in that order, and
   only once a cart exists to demand them (see CC-001).
6. Everything else by the demand table above.

Two standing cautions from the last six commits: `597a6c4..HEAD` is 19 files and
3 142 insertions with **zero** files under `games/`. Renderer work is real work
and it caught real defects, but it is also the shape a rabbit hole has when seen
from the inside. And the bottom of every "refining the rendering" list is a
feature no game has asked for — the demand table above is the check on that.

---

# PLAT — platform items

## P0 · Resolution and quality gates

- **PLAT-001** Confirm 320×240 as the documented baseline in every GDD; remove
  any "160×120 base" claim. *Done:* `grep -rn "160×120" games/*/GDD.md` returns
  only QFA-justified references. — **done in this pass**, kept as a standing check.
- **PLAT-002** `QFA-TEST.md` convention for `--allow-qfa` test builds: what was
  measured, on what hardware, what the number bought. Test artifact, not a release.
  **Open** — and the only process item left in this section.
- **PLAT-003** Build refuses `qfa=1` without `--allow-qfa`. — **done 2026-12-22**
  (`ms_build.c`; `mosaic build` names the rule in its error). Kept as a standing
  check that no cart ships half-res.
- **PLAT-004** Frame-budget harness: run a cart N frames headless, report ms/frame
  per subsystem deterministically. — **done 2026-12-22**: `mosaic budget` with
  work counters in the leaves (VM instructions, PPU background pixels / sprite
  tests / sprite writes, synth voice-frames and ticks), a published
  cycles-per-unit cost table, and host wall clock kept separate and labelled
  advisory. Three passes: profiled twice (counters and hash must match) and then
  `ms_core_run_frame` itself, whose framebuffer hash must match the profiled
  path — so the tool cannot drift from the shipped frame. `docs/36`.
  **Counters done 2026-12-22:** `ms_plat.c` counts cells read, movement
  substeps and actor-frames; `ms_occ.c` counts rays and the cells each DDA walk
  crosses; five new cost rows, and a per-frame series that reports the **worst
  frame and p99** beside the mean. `unbalanced` no longer reports `0.000`
  update cost. **Known gap:** the cost table is unvalidated until a P4 run.
- **PLAT-005** Audit existing carts for unlabelled placeholder assets; open one
  item per offender. — **done 2026-12-22** (`docs/42`). Method: `md5sum` on
  every asset plus a unique-colour count, because a cart cannot currently
  declare a stand-in and the file listing cannot show one. Findings: `theme.mid`
  is **the same 154-byte file in all six carts**; full-send, lambda and
  open-house ship a **byte-identical** `level.png` and `player.png` (one starter
  cart, three games); current-conflict has its own stand-in set that only its
  `VERTICAL-SLICE.md` admits to. Two carts are authored: `unbalanced` (13-frame
  player sheet, hand-built room) and `star-bunny-32` (opening MVID, radio PCM) —
  though star-bunny's music is the same stub. Six items opened, below.

## P0 · 3D renderer and the two cameras

- **PLAT-006** Software 3D renderer: textured convex cells, per-column depth,
  320×240, no per-pixel divide in the inner loop. **Host harness done
  2026-12-22** — `tools/bench3d.c`, `bench/3d-gate/`: 82.9k writes/frame,
  0.099 ms host, 8 billboards with per-column occlusion, derived 4.1 ms at
  20 cycles/px on a 400 MHz core. **Gate removed 2026-12-22** (`docs/48`):
  both shooters proceed on the harness numbers. The P4 run stays on the list as
  a *tuning* checkpoint, not a go/no-go — what a slow measurement can change is
  draw distance, fog and actor count, never whether the game exists.
  **Runtime port landed 2026-12-22** (`docs/51`): `ms_r3d` — integer walls from
  a cell grid, textured floor and ceiling, billboards depth-tested per column,
  consuming `ms_cam`, `ms_cull` and `ms_mat`. Host cost 0.11 ms for a 307-column,
  22-object frame at 142 % fill; colour comes from the material bank (PLAT-057).
- **PLAT-007** Depth-sorted billboard sprites with per-column occlusion against
  geometry. *Done 2026-12-22 in `ms_r3d`*: the wall pass leaves a per-column depth
  buffer and a billboard column behind a wall is rejected and counted
  (`st.occluded`). Sorted among themselves since PLAT-058.
- **PLAT-008** First-person camera: view transform, pitch/yaw, near-plane clip.
  *Math landed 2026-12-22* — `ms_cam` (`docs/49`): world→view→screen in 16.16,
  one divide per point, near-plane clip, the unprojection a hitscan needs, and
  the third-person placement that keeps the aim. Thirteen checks in
  `tools/cam_test.c`. Absorbs the FOV narrowing PLAT-022 was waiting on: `fov` is
  a parameter of `ms_cam_init`, in turns. Remaining: head bob / viewmodel sway,
  which are art timing, not maths (PLAT-011).
- **PLAT-009** Third-person camera: orbit target, over-shoulder offset, pull-in
  on wall collision (shares PLAT-030). The placement maths is done in `ms_cam`
  (`ms_cam_third`); what is missing is a cart that orbits it.
  — **done 2026-12-24 (docs/67).** `ms_view_cam` places the 3P eye with
  `ms_cam_place` (orbit, shoulder) about the same aim point as 1P, and pulls
  in by bisecting the orbit (8 steps) until the eye's grid cell is free, never
  closer than `pull_min` (`v->pulled` says so). `shoot_gate_demo`: pull-in on
  31 of 60 3P frames walking away from a rear wall. A cart that orbits it is
  CC-001's remaining piece (runtime wiring).
- **PLAT-010** 1P↔3P switch with no frame hitch and identical hit registration.
  — **done 2026-12-24 (docs/67).** `ms_view_toggle` flips one byte; the toggle
  frame does exactly the renderer work of the steady frame after it (fill
  95703 / cols 148 both). `ms_view_shot` casts from the aim point along
  `ms_cam_ray_centre`; 1P and 3P returned identical hits (actor 0 at 40 px;
  wall at 64.01 px) and a bit-identical ray. `shoot_gate_test` 27 checks
  (ctest `mosaic_shoot_gate`).
- **PLAT-011** Weapon viewmodel layer: own sprite layer, sway, recoil, muzzle flash.
  — **done 2026-12-24 (docs/67).** `ms_weapon_sway / fire / tick / draw`: a
  mask+palette layer drawn last over the r3d frame with no depth test; sway
  lags the look and clamps at ±12 px, recoil adds a kick, decay 3/4 per tick,
  the muzzle flash is drawn for 2 frames. Gate demo: generated rifle viewmodel
  106×94 (6 121 opaque px), 5 shots with flash. Art (textures, two hostile
  cards, soldier back, rifle, flash) is generated and indexed by
  `tools/art_index.py` into `tools/shoot_gate_art.h` — 197-entry shared palette.
- **PLAT-012** Screen-centre reticle as authority; world ray originates at the
  weapon in 3P. *Done:* the same shot resolves identically in both cameras.
- **PLAT-013** Draw distance + depth fog to bound fill rate. *Done 2026-12-22 as
  PLAT-055* (`docs/50`): distance is no longer a length. The budget is in objects
  and pixels and the far plane is derived from it, with fog defined from the
  derived plane so nothing can pop at the cut.
- **PLAT-014** Per-scanline affine sprite matrix (`ROADMAP` §1 "sprite matrix").
  No game has asked for it — Full Send asks for the ground plane (PLAT-065) and
  independent sprite scale (PLAT-066), which are the two halves of the same
  machinery. Fold this into whichever of those is built first rather than
  building it on its own.
  — **closed 2026-12-24, folded into PLAT-065/066 (docs/66).** The
  per-scanline machinery is the ground plane's `aff_rows` (a BG layer); sprites
  scale per sprite (`zoom`), not per row. No game asked for a row-varying sprite
  matrix, so none is built.
- **PLAT-015** Measure: 320×240 with 8 animated actors + 1 viewmodel, ms/frame.
  — **host-measured 2026-12-24 (docs/67), harness only:** 8 hostiles +
  viewmodel in the corridor: 1P hip 150 962 fill px/f, 1.48 ms/f; 3P 113 539,
  1.37 ms/f; 1P ADS 192 359, 1.58 ms/f (host advisory). The P4 number stays
  on the board list.
  The renderer half exists (`tools/r3d_fly.c` walks 300 frames and reports
  counters); the actors are not animated and there is no viewmodel to add.
- **PLAT-055** Draw distance as a count, not a length: the far plane is an
  output. — **done 2026-12-22** (`docs/50`, `core/src/ms_cull.c`). Budget is
  `max_items` + `max_px`, candidates are accepted in depth order, and `far` is the
  depth of the last accepted object quantized down to a cell. `ms_cull_fog`
  returns 255 exactly at that plane, and the renderer clears to the fog colour, so
  "culled" and "fogged" are the same pixels and no object can leave while visible.
  Measured: 23.14 of 24 objects drawn (mean) across 43 camera positions, 0 holes
  over 134 frames, 63 far-plane departures with the dimmest at 255/255 opacity,
  against 187 visible departures for a fixed cut with fog capped at 220. A sparse
  scene is drawn at 19.0 objects per frame instead of 7.4.
- **PLAT-056** Culling is not occlusion: a billboard behind a wall still costs
  budget and can extend the far plane. — **done 2026-12-23** (`77604bc`,
  `docs/53`, five checks in `tools/occlude_test.c`). Three defects, not one.
  **(1)** Candidates were admitted before the wall test, so the far plane was set
  by things nobody could see: 48..1312 px in a 768 px corridor and 792 px in a
  128 px room. Now 48..680 px, deepest drawn wall 664 px, 5 billboards/frame
  culled. **(2)** The ray was never normalised — `ms_cam` hands `fwd + right*tx`,
  |dir| 1→1.41 across a 90° fov — so column 0 read 104 px for a wall 64 px away
  and column 280 hit z=245 in a 192 px grid. Integer `isqrt` now. **(3)** A strike
  was attributed to the wrong plane; it is taken from the plane the ray crossed.
  Two of the five checks were written wrong first — a bounding-box area compared
  against pixels actually written, and a hard-coded `168` where a value derived
  from `cam.z` was needed.
- **PLAT-057** Multiple palettes: a material bank, so an object cannot blend into
  the surface behind it. — **done 2026-12-22** (`docs/52`, `core/src/ms_mat.c`).
  Eight 256-entry RGB565 palettes (4 KiB), a surface names one, and the same 8bpp
  mask through three palettes is three differently coloured characters for one
  texture. Measured on the same frame: mean chroma 6.62 -> 11.66 of 31, peak 8 -> 26,
  stone at chroma <= 4 against a figure at >= 13, closest figure/wall fill pair 60
  apart. Note this is the 3D layer's module; `ms_pal` (PLAT-036) remains the PPU's
  16-colour bank cycling, and the two are separate on purpose.
- **PLAT-058** Two figures at the same distance must not swap which is in front. —
  **done 2026-12-22** (`docs/51`). Billboards drew in caller-array order with a
  wall-only depth test, so passing actors flickered through each other. Now
  sorted farthest-first (insertion sort, <=64 entries) and painted in that order;
  `-DMS_R3D_LIST_ORDER` reproduces the old pass so `occlude_test` check 6 can
  prove it fails without the sort (3969 px differ). ctest 24/24.
- **PLAT-059** A figure walking into the camera must not vanish before it reaches
  it. — **done 2026-12-23** (`docs/51`). Two things ended a billboard within half
  a pixel of each other: it inherited the camera's 8 px near plane (a projection
  guard, not a visibility rule) and its cost was billed as the whole projected
  box including the off-screen part (469 225 px against a 400 000 px budget at
  7 px). Billboards now use `SPR_NEAR` = 2 px and are offered clipped to the
  screen; the far plane is floored at one cell so a lone close figure cannot
  quantize it to zero. Drawn 60..3 px with no gap; was 9 px.
  `-DMS_R3D_STALE_NEAR` reproduces the pop for `occlude_test` check 7.
- **PLAT-061** Per-object opacity, and a dissolve as a figure comes at the eye. —
  **done 2026-12-23** (`docs/51`). No per-texel alpha; one opacity in 32nds per
  billboard, source-over against the already-composited pixel, which painter's
  order makes correct for free. Driven by the caller's `alpha` and by an
  automatic 8 px -> 2 px dissolve that reaches zero exactly where drawing stops.
  Written wrong first with a whole-pixel floor, which put the pop back one pixel
  early; the ramp is continuous in 16.16 now. `occlude_test` checks 8 and 9.
- **PLAT-060** Translucency per texel. — **open, and it needs a decision that is
  **Disposition 2026-12-24 (user): not a problem until we antialias a
  240p video signal — that is the first thing that would need per-texel alpha.
  Not scheduled, not a blocker.**
  not mine to make alone.** Alpha today is a 1-bit cutout (texel index 0
  transparent, everything else opaque) plus the per-object opacity above; no soft
  edges, no smoke, no glass. Options and costs in `docs/51`: dithered levels
  (free, era-correct), a per-texel alpha byte (4 -> 8 KiB per texture at 64×64),
  or reserved palette blend levels. It changes the texture format, so it stays
  open until a game asks for a soft edge — and no game currently does.

## P0 · Aiming and input

- **PLAT-062** **Gyro aim cannot reach a cart.** — **done 2026-12-24 (`docs/60`).**
  The chain is built and tested end to end *as a library*: `ms_gyro` (bias,
  temperature, averaging, clamp, stillness) → `ms_tilt` (complementary filter)
  → `ms_motion` (conditioned rate and tilt, three presets: aim, steer, fly), and
  `mosaic run` fills `ms_input_t.gyro_dps` / `tilt_deg` from it every frame.
  `GYRO` and `TILT` opcodes read those into VM registers.
  But **`ms_aim_step` has no caller outside `tools/aim_test.c`.** The merged
  integrator, the hip/ADS turn-rate and gyro-gain multipliers, the hard clamp,
  re-centre and the motion-sickness floor are all verified against a simulated
  feed (0 direction reversals over 240 crossover frames) and reachable by nothing
  a game can write. So today a shooter reads a conditioned *rate* and re-invents
  the integrator in bytecode — which is exactly the oscillation PLAT-021 exists
  to prevent, in the one place nobody can test it.
  *Done:* a cart can set turn rate, gyro gain and hip/ADS, and read back a yaw it
  hands straight to `ms_cam`; `aim_test`'s strafing-target case runs through the
  same seam a cart does. Whether the seam is an opcode or an `AIM` asset record
  is part of the item — the record fits the existing pattern (`tracks=`,
  `cycle=`, `bg_pal=`) and the opcode fits per-frame changes. Probably both.
  **Done 2026-12-24 (`docs/60`):** the model changed with the designer's call
  — a click is a *target*, not a rate: each detent adds to a debt the view pays
  with a bounded integer ramp (accel `enc_accel_md`, exact discrete braking
  limit so it lands on the debt, cap `enc_max_md` for stacked clicks), and the
  gyro's per-frame delta is added to that step. `ms_aim_step` implements it;
  `AIMSTP dst, axis` / `AIMADS` / `AIMRC` expose it (encoder detents in the new
  `ms_input_t.enc_delta`, `mosaic run --script enc=N`); `tools/aim_demo.c` draws
  the knob, a spirit level for the wrist, the compass and the ramp trace; 18
  checks in `aim_test`. Graph nodes `aimstp axis=N` (value or statement),
  `aimads on=0|1`, `aimrc facing=X` wired 2026-12-24 (probe: 98304 then 196608
  in 16.16 deg). `aim=detent=.. accel=.. cap=..` manifest record tunes the
  ramp, validated at build time (2026-12-24). Engine side of PLAT-062 closed;
  the hardware feed remains PLAT-016/020.
- **PLAT-016** ICM-42688-P driver: ODR ≥ 1 kHz, ±250 °/s, FIFO, INT, I²C bus 0.
  **Blocker: no board.**
- **PLAT-017** Deadband mute + never re-zero-off-measurement bias.
  — **done 2026-12-22** (`ms_gyro.c`): `ms_gyro_cal_end` is the only writer of
  `bias[]`, so nothing can quietly adopt "the last second looked quiet" as
  zero. Measured: 10 min of noise at 250 mdeg/s integrates to 0 yaw, and 10 min
  of an 800 mdeg/s offset *after* calibration still reads 800 — the negative
  test is the one that matters. The deadband shape stays with the consumer:
  soft (subtract) for a view, hard (mute) for a steering axis.
- **PLAT-018** Temperature-tracked bias compensation. — **done
  2026-12-22** for the mechanism (`tco_mdps_c[]`, applied where the bias is
  subtracted, still gated on a real calibration). The *coefficient* ships as 0
  because it has not been measured on an ICM-42688-P — a made-up number moves
  the view in a way nobody can debug, so the field exists and the data is a
  bench task. Verified with a synthetic +10 °C at 60 mdeg/s/°C: exactly −600
  mdeg/s removed.
- **PLAT-019** User calibration routine (≤ 2 s, stored per device).
  — **done 2026-12-22** for the routine (`cal_begin`/`cal_sample`/`cal_end`).
  It refuses a console that moved (spread > 4 deg/s) and one that is still
  moving (mean > 30 deg/s), and says which, because "failed" is not something
  a player can act on. Storing it across power cycles is device NVS and stays
  hardware; the shell's 2 s countdown is PLAT-019's remaining UI.
- **PLAT-020** Encoder event API per the `docs/24` contract: `POS`, `DELTA`,
  `PUSH`; absolute survives sleep; no coalescing; instant reversal.
  — **done 2026-12-22** (`ms_enc.c`). Ten checks in `tools/enc_test.c`. The
  coalescing case is the one that justifies the API shape: a flick that swings
  out and returns inside one frame reports `delta 0, swing 2, reversals 1`, so a
  turn is not silently cancelled by its own return. 16-bit counter wrap is exact
  in both directions; a flick straddling a frame boundary is still one reversal;
  1000 frames at 4 reads x 7 detents accumulates exactly 28 000. Remaining: the
  PCNT read loop on the device (PLAT-016's sibling, hardware).
- **PLAT-021** Merged aim integrator: encoder velocity + gyro delta, one
  dominant-source rule, hard clamp. *Done 2026-12-22* — `ms_aim.c`, against a
  simulated feed. Measured: 0 direction reversals over 240 crossover frames.
  Runs on integer milli-degrees so host and device agree exactly.
  **Reachable by no cart — see PLAT-062.**
- **PLAT-022** Aim state machine: hip / ADS with turn-rate ×, gyro-gain ×, FOV.
  — **done 2026-12-22** for turn rate and gyro gain (18 000 vs 8 085 mdeg per
  3 detents; 328 vs 525 mdeg per frame at 20 deg/s). The FOV half landed with
  `ms_cam` (`fov` is a parameter of `ms_cam_init`); what is still missing is
  anything that ties the state to that parameter, which is PLAT-062's seam.
- **PLAT-023** Re-centre action bound to a button. — **done 2026-12-22**
  (`ms_aim_recentre`): snaps to the body's facing and puts the reticle on centre.
- **PLAT-024** Persist the player's sensitivity and gyro-off choice per cart.
  — **done 2026-12-22** (`docs/46`). The rule it settles: something that survives
  a power cycle lives in the **save** or the **firmware configuration**, and there
  is no third home. Feel (per-use sensitivity, per-use invert, "motion off in this
  game") is a 16-byte record in the save image's v3 header, double-buffered with
  its commit word written last. Comfort is `motion=off` in `device.conf`, and it
  is a **veto**: either side can turn motion off, only both can turn it on.
  `mosaic save prefs FILE [--motion off] [--sens steer=384] [--invert fly]` edits
  it, and `mosaic run CART --save FILE` reads it before the first frame and prints
  what it found. Sensitivity scales range, not output, so twice as sensitive
  reaches full lock in half the travel instead of making the rim dead.
- **PLAT-025** Motion-sickness floor: minimum turn rate under any setting.
  — **done 2026-12-22**, applied to player-driven turns only: forcing a floor on
  gyro corrections would keep the view moving after the wrist stopped.
- **PLAT-054** **The gyro is a platform control, not a shooter's feature.**
  — **done 2026-12-22** (`docs/45`): `ms_gyro.c` (bias, temperature, sample
  averaging, clamp, stillness) → `ms_tilt.c` (complementary filter: the gyro
  carries the angle, gravity pins it, both guarded against linear acceleration)
  → `ms_motion.c` (three uses and their tuning: aim, steer, fly) → `GYRO`/`TILT`
  opcodes and `ms_input_t`. Steering is absolute tilt with 4° of wrist slop and
  full lock at 32°; flight is a wrist rate with half-cubic expo; a shooter still
  uses `ms_aim`'s merged integrator, now fed the *conditioned* rate. `mosaic run
  --script` takes `gyro=X,Y,Z` and `acc=X,Y,Z` (raw sensor, so a script exercises
  the whole pipeline) and prints what the device did. Nothing forces a cart to
  use it, and a console with no IMU answers zero.

## P1 · Engine features the games wait on

- **PLAT-026** Line-of-sight / vision-cone query (also serves 3P camera pull-in).
  — **done 2026-12-22**: `ms_occ.c` / `ms_occ.h` — one raycast over three
  shapes of world (tile grid by DDA, box by Liang-Barsky, convex polygon by
  edge clip), integer end to end, plus `ms_occ_cone` (range + half-angle + the
  same ray). The husk asks it now instead of sampling its own 3px line, so the
  husk and the wire cannot disagree about a wall. 24 checks in
  `tools/occ_test.c`. `docs/37`.
- **PLAT-027** Sprite animation tracks (FR-2, Star Bunny 32).
  — **done 2026-12-22** for the platformer path (`tracks=` in the manifest →
  `MS_A_ANIM`; room v2 carries a track base per spawn and for the player;
  `plat_track` resolves `base + state`). VM entities already animated from the
  same table. **Frame events done 2026-12-22**: `MS_A_EVENTS` (kind 14) keys an
  event on (record, sheet frame); an event fires when its frame becomes current,
  so a footstep is a pulse and a held frame fires once. Cancel windows use the
  same mechanism (`cancel_ok`, and a dash inside the window ends a spin early).
  **Live in play 2026-12-22**: the spin carries three poses (sheet 10-12) and
  the cancel window is the recovery frame, so a dash can cut a mis-timed spin.
  A window now dies with the track that opened it. Per-actor overrides done
  2026-12-24: `actor <n> sheet= anim=` lines in `tracks.txt` (`<n>` = spawn
  index in scan order, `anim=none` = no track), applied after the kind
  defaults, refused at build time (code 6) for an index no actor has. Verified
  by building `unbalanced`: override equal to the default is byte-identical to
  the baseline cart, `anim=1` / `anim=none` each change it, `actor 9` fails.
- **PLAT-028** Multi-layer parallax (FR-1, Star Bunny 32; UB-2 Act 3 onward).
  — **done 2026-12-24 (`docs/64`).** `ms_bg_t` gains `par_x/par_y` (8.8 scroll
  scale, 256 = 1.0, 0 = fixed) + `par_on`: the cart scrolls the camera once,
  the PPU scales each layer in `bg_scanline` (one multiply per layer per
  scanline; a zeroed `ms_bg_t` is `par_on 0` = the old behaviour). Record
  `parallax=1.0,0.5` (`x` or `x:y`, 0..4.0, one per BG layer, at most
  MS_MAX_BG), parsed by `ms_parallax_parse` in both the manifest and the
  builder; project keys `back=<png>` + `parallax=` convert a far layer to
  `back_tiles`/`back_map` → `bg[1]` priority 3. `parallax_test` 11 checks,
  ctest 28/28, `parallax_demo` (two layers, one camera); docs/64. Still open:
  2 layers is what the PPU has (MS_MAX_BG), the far layer shares pal_bg, no
  cart uses it yet.
- **PLAT-029** SVG rasterisation path in the asset pipeline (FR-3, star-bunny).
- **PLAT-030** Occlusion query shared by LOS and 3P camera. — **done
  2026-12-22**: the same `ms_occ_ray` answers four callers — the husk's sight,
  `ms_occ_pull_in` for the third-person camera (PLAT-009 consumes it), the
  host's per-seat view filter, and, when the renderer lands, per-column depth
  (PLAT-007). The host now builds **one state packet per seat** and has no
  broadcast path at all: a body out of sight is served frozen where it was last
  seen with `MS_NET_EF_UNSEEN`, or with no position if it was never seen, so a
  client cannot learn a position it has not earned. `docs/37`.
- **PLAT-031** Cartridge save memory (≤ 8 KB, CRC, survives power-off).
  — **format + tests done 2026-12-22**: `ms_save.c` (which had never been
  compiled — it was missing SipHash, `ms_mac_key`, `ms_id32` and cart kind 15),
  now built, with `MS_A_SAVE` kind 15 as the declaration. Two copies per slot,
  commit word written last, newest-valid-copy wins. `tools/save_test.c` runs 19
  checks including three **torn-write sweeps**: every byte offset of a write's
  footprint is replayed as "the power died here" (1086 / 70 / 38 offsets) and each
  must read as old, new, or empty. Plus `mosaic save
  init/info/list/read/write/erase/dump/export/import/verify` (ROADMAP §host
  claim now true) and `docs/35`. **Runtime wired 2026-12-24 (`docs/59`):**
  `save=bytes slots home` becomes the kind-15 asset plus `dev=`/`save_id=`
  identity in the manifest; VM `SAVEWR`/`SAVELD` (RRR: dst, slot, count; the
  payload is the globals block as LE words; dst = words moved or the ms_save
  error, `MS_SAVE_E_NOSTORE` when no store is bound); `ms_game_bind_save`;
  `mosaic save init FILE --cart CART`; `mosaic run --save FILE` opens the image
  by the cart's identity and flushes after the last frame; graph nodes
  `savewr`/`saveld`/`global`/`setglobal`; the four waiting demos (CC, FS, OH,
  UB) declare `save=8192 4 console`. Fallout fixed: RET with an empty stack
  (the compiler's handler terminator) used to set alive=0 and keep executing
  past it, walking off the end of a program ("pc out of range"). Still open:
  the hardware home (PLAT-016 NVS) is unmeasured.
- **PLAT-032** Content rating: `rating=` manifest field (**default `red`**, no
  build failure) — **field done 2026-12-22**; launcher badge still to build
  (`docs/32`). Advisory only: the platform enforces nothing.
- **PLAT-033** Deterministic seeded RNG as a VM opcode with a documented generator.
  — **done 2026-12-22**. Both opcodes existed and both were wrong: `SEED` only
  wrote when the state was already zero, so it was a no-op, and `RAND` reduced
  with `%` (biased) over an undocumented xorshift, returning 0 forever for a
  bound of 0. Now `ms_rng.c` is PCG32 (XSH-RR) with the reference vectors as a
  test, `SEED` is a 6-byte full-32-bit opcode, `RAND` is unbiased
  (multiply-and-reject), the default seed is the documented `0x00C0FFEE`, and
  `mosaic run --seed N` sets it from the shell. `tools/rng_test.c` 13 checks.
  Unblocks UB-4 (same seed → same level, every unit).
- **PLAT-034** Mutable tile cells rewritten by the VM mid-level. — **done
  2026-12-22**: `ms_plat_cell_set` / `ms_plat_cell_get` / `ms_plat_cell_set_px`
  write the room shadow the runtime already owned (`pl->room.cell`), which is
  what makes a door possible on a read-only cartridge. One mutation point, so
  collision, the husk's sight and the host's per-seat filter cannot disagree:
  `ms_host_world` builds its occluders from that same array, so shutting a door
  hides the body behind it with no network code involved. Out-of-bounds and
  unknown cell kinds are refused with `-1` rather than written. Closing a cell
  on a body ejects it along its shallowest axis, four candidates and no solver,
  and only for `MS_CELL_SOLID`. New opcodes `CELLSET` / `CELLGET` (4-byte RRR,
  cell coords as fixed point). `docs/38`; the visual repaint stays the cart's
  job (`BGTILE`) and is written down as such.
- **PLAT-035** Tile collision query with slope / one-way / solid flags. —
  **done 2026-12-22** (`ms_plat.c`, `ms_room_solid`; four cell kinds, packed
  `room` asset, 11-check acceptance test in `tools/plat_test.c`).
- **PLAT-036** Runtime palette cycling and per-plane palette swap. — **done
  2026-12-22**: `ms_pal.c` / `ms_pal.h`. A *shift* (`bg_pal=plane,shift`, plus
  `ms_bg_t.pal_slot` and `ms_bg_pal_index`) moves a whole plane to another
  16-colour bank, one add per pixel; a *cycle* (`cycle=bank,first,last,period`)
  rotates a range inside a bank, frame-counted so it is deterministic. Together:
  give the water its own bank, cycle that bank, leave the walls alone. Neither is
  an opcode — both are cart data. Thirteen checks in `tools/pal_test.c`, which is
  registered as `mosaic_pal`. `docs/40`.
- **PLAT-037** Pitch-tracked synth instrument for engine/ambience. — **done
  2026-12-22**: `ms_synth_track_open/pitch/level/glide/close` plus `TRKOPEN`,
  `TRKSET`, `TRKGLIDE`, `TRKCLOSE`. A tracked voice is sustained and owned by
  handle, so pitch is retuned without retriggering the attack — the click an
  engine cannot have. Glide is exponential (time to *double*, not Hz per second),
  level ramps per sample, and both are per-sample so block size cannot change the
  audio. Lives in the SFX pool and is stolen last; a steal clears the handle.
  Frequencies are milli-Hz, and `ms_note_mhz` exposes equal temperament for pads.
  Twenty checks in `tools/track_test.c` (`mosaic_track`). `docs/41`.
  **Also fixed on the way:** `note_inc` multiplied a C-relative ratio table by
  440 (A), so every MIDI note played a major sixth sharp; the tuner now derives
  from C4 = 261.6256 Hz and A4 measures 440.000.
- **PLAT-038** Topology A: authoritative host, 4 clients, 10 Hz state, 30 Hz
  input, keyframe reconnect (`docs/23`). **The largest single item here.**
  — **netcore done 2026-12-22** (`ms_net.c`): 8-byte header + trailing CRC, five
  packet kinds, four-client session, 10 Hz state with a keyframe every sixth
  state, held input on loss, and a desync/keyframe repair path. Thirteen checks
  in `tools/net_test.c` over a link that drops, duplicates and corrupts.
  — **host done 2026-12-22**: `ms_host.c` (a cart, one sim, remote pads → local
  pads, snapshot as entities), `tools/net_udp.c` (UDP with a seat→address table),
  and `mosaic host` (`tools/host_main.c`) with `--selftest` running host + N
  clients in one process over real loopback UDP. `tools/host_test.c` adds six
  checks: four seats and a fifth refused, unissued seat refused, silent seat
  expiry, a 3600-frame hostile soak (5 % loss, 1 % corrupt, reorder + duplicate)
  where all four clients converge byte-identically, twofold repeat determinism,
  and a 7200-frame soak with no counter overflow. Forced keyframe on KEYREQ is
  answered on the next frame, not the next 10 Hz slot.
  Remaining: a cable transport (`ms_link`) and a two-device field test.
- **PLAT-039** Bots run through the same code path as remote players.
- **PLAT-043** Runtime half-res toggle (QFA as a player setting, default off) in
  the options menu, persisted per device. The only sanctioned path to a 160×120
  framebuffer.

## P1 · Engine features opened by the demand audit (2026-12-23)

Eight features the games asked for in their `FEATURE-REQUESTS.md` files that this
ledger had no item for. Nothing here is speculative: each names the game that is
blocked without it.

- **PLAT-063** **Encoder-driven radial UI** (CC-8 squad orders, OH-4 phrase chat).
  A ring of ≤ 24 entries, rotated by encoder `DELTA`, committed on a press, in
  ≤ 1.5 s with no menu pause. Both games need the same widget with a different
  payload, so it is one platform layer: a radial declares its entries as cart
  data, draws into a reserved sprite layer, and reports the committed index. The
  numbers already exist — PLAT-020 gives the delta with no coalescing and PLAT-025
  gives the floor a menu turn needs to stay usable.
  — **Done (2026-12-24, docs/61):** `radial=` manifest record (`frames= sheet=
  radius= hipal= detents= idle= cx= cy=`), opcodes `RADOPN`/`RADSTP`/`RADIDX`,
  graph nodes `radopen`/`radstep`/`radstp`/`radidx`, `ms_radial.c` (turn, wrap,
  press commit, 45-frame still commit, resume-last), ring drawn into the top of
  the OAM table (cart sprites capped at `MS_MAX_SPRITES - n`), lit entry in
  `hipal`. `radial_test` (30 checks) + `radial_demo`; probe: commit 2, next
  frame -2. Still open: touch selection.
  — **Labels wired (2026-12-24):** `labels=A,B,…` + `lslot=` keys on the
  `radial=` record; `ms_radial_labels` centres each label under its icon
  (nearest face to 8 px in the cart font, shadow, clamped, never wraps; lit
  entry in `lslot+1`, written last), drawn on the PPU's second text plane
  `ppu->text_top` (`ms_text_bind_overlay`/`ms_text_sync_overlay`, composited
  after the sprites so labels win ties; the cart's own plane is untouched),
  rebuilt each frame the ring is up and cleared when it closes. `radial_test`
  37 checks, `radial_demo` shows the eight order names; record buffer
  192 -> 512 B.

- **PLAT-085 — the bitmap text renderer — done, docs/62 (2026-12-24).** The
  engine had no way to put a glyph on screen; every HUD, title, prompt and the
  radial's labels waited on this. `ms_text.c`: a 40x30 cell plane that IS the
  PPU map, the 8x8 font from the Studio's public-domain table baked as 2bpp
  tiles by `tools/gen_font.py` (plain + 1-px drop shadow, 192 tiles), eight
  4-colour palette slots in `pal_bg` (`slot*4 + 1` ink, `+2` shadow), drawn by
  the PPU as a third tile layer ranked with the sprites (over every tile
  layer, under a sprite of the same priority), off until the first glyph.
  Opcodes `TXTCLR`, `TXTCUR`, `TXTCOL`, `TXTSHD`, `TXTPUT` (inline string,
  variable length — the ISA's first), `TXTNUM`; graph nodes `txtclr`, `txtcur`,
  `txtcol`, `txtshadow`, `txtstr text="..."` (quoted node values now parse),
  `txtnum`. `text_test` (22 checks) + `text_demo` (300 frames); probe
  cart (graph only, 435 B) draws `SCORE 001234` and `PRESS START` via
  `mosaic run --shot`. Done ahead of PLAT-027 because it unblocks every game's
  HUD/menus at once. Still open: scaling, cart-supplied font, proportional
  widths, radial `labels=` wiring.

- **PLAT-086 — full-featured text: fonts, sizes, effects, cost — done, docs/63
  (2026-12-24).** PLAT-085's four open items (8x8 only, no cart font, no
  effects, fixed widths) plus the cost ask. A font is now an FNT1 asset
  (`ms_font.h/.c`, kind `MS_A_FONT`): faces of 8..32 px inside one blob,
  shadow baked, width = advance (proportional for free), 13-bit tile indices
  (tile | slot << 13), validated by `ms_check_font`. The engine font is one
  too — `gen_font.py` bakes 8/16/24/32 px faces plain+shadow, 5760 tiles
  (92 584 B flash, 0 RAM), trimmable with `--sizes`. Cart font:
  `font=<path>` in the .mpj, `font=font` in the manifest, `ms_text_set_font`.
  `tools/font_import.py` turns an SVG 1.1 `<font>` into FNT1 (paths
  M/L/H/V/C/S/Q/T/Z, arcs refused; nonzero fill, 4x4 supersampled, 50%
  threshold; rasterized per size; proportional or `--mono`; 14 selftest
  checks). Effects: shadow, runtime outline (8-neighbour ring, slot colour 3),
  bold (double strike), wave (per-scanline sine, ticked once a frame), scroll
  (marquee). The text plane got its own scanline pass that skips empty cells;
  measured: a full 40x30 screen of shadowed text adds +155 us/frame (0.93% of
  a 60 fps frame), outline+bold +467 us (2.8%), an empty plane 0. VM:
  `TXTSCL/TXTSTM/TXTWAV/TXTSCR`; nodes `txtsize/txtstyle/txtwave/txtscroll`.
  `text_test` 36 checks (incl. bold/outline/wave/scroll pixel-for-pixel, a
  hand-built proportional font, VM seam and the cost assertion), ctest 27/27
  incl. the importer selftest; probe cart from `tests/fonts/probe.svg`
  (52 552 B font, 53 253 B cart) draws the vector font at four sizes. Still
  open: kerning, Unicode beyond ASCII 96 glyphs, italic, per-cell effects,
  word wrap, SVG arcs.
- **PLAT-064** **Vehicle motion primitive** (CC-11: jeep, APC, heli, boat). Mass,
  turn rate and grip integrated in the engine rather than in bytecode, because a
  VM loop cannot afford the substepping and two carts would implement it
  differently. Natural home is `ms_plat`'s actor layer with the player attached;
  grip constants are per-surface data (FS-3 asks for the same fields).
- **PLAT-065** **Affine ground plane, per-scanline** (FS-1, and Full Send's gate).
  `AFFINE`/`AFFINE2` exist in spec and no shipped content exercises them. *Done:*
  a 320×240 frame with a perspective tile plane at 60 fps, fill rate measured —
  or Full Send becomes a top-down racer, which is a design change the owner makes.
  — **done 2026-12-24 (docs/66).** `ms_bg_t.aff_rows` is a pointer to one
  ms_affine_row_t per scanline (`u = u0 + du*cx`, `v = v0 + dv*cx`; zero
  slopes = sky), used instead of `ppu->mat[layer]` in the affine modes and
  ignored elsewhere / when NULL (old behaviour exact). `ms_ground_rows`
  derives the rows from a camera (eye, focal, horizon, cam_u/v, yaw):
  z = eye*focal/dy so the floor converges by geometry. `fs_gate_test`
  17 checks (`mosaic_fs_gate`), `fs_gate_demo` 240 frames at 320x240:
  76800 bg px/frame, 1792 sprite tests, 1.344 ms/frame on the host
  (advisory). Still open: no horizon haze; nearest-sampled.
- **PLAT-066** **Per-sprite depth scale** (FS-2). Seven opponents shrinking into
  the distance against a 16-entry shared affine matrix table. Either the cap is
  raised or a depth-scaled sprite is a distinct primitive; the item is deciding
  which and measuring it. PLAT-014's per-scanline matrix is the machinery under
  both.
  — **done 2026-12-24 (docs/66): a distinct primitive, not a raised cap.**
  `ms_oam_t.zoom` is the 16.16 sampling step through the sprite (0 = off,
  0x10000 = 1:1, 0x20000 = half size), one multiply per pixel, the row's
  source y once per scanline, no matrix slot; `ms_oam_depth_zoom(o,
  depth, focal)` sets depth/focal with clamping; a matrix wins if both are
  set. Seven opponents at seven depths in `fs_gate_demo`, 0 matrix slots.
- **PLAT-067** **Split-screen, two viewports** (FS-4, optional). Two 160×120
  views at 60 fps, or the feature is **formally declined** — declined is a
  perfectly good outcome and cheaper than a half-built mode.
- **PLAT-068** **Avatar layer compositing under the OAM cap** (OH-2). **Done
  2026-12-24, docs/68:** `ms_avatar` — eight paper-doll layers composited into
  one cached 64×64 8bpp cell (1 OAM entry per avatar; key = view/lod/tags, so a
  steady frame composites nothing, a turn or outfit swap recomposites one
  avatar; 70 composites over 240 frames), 4-layer distance LOD, `MS_OAM_FLIP_H`
  shares the left cell for the right facing, y-sort carries the cache. Gate
  demo: 8 avatars = 32 OAM entries/frame (8 avatars + 8 shadows + 16 furniture)
  vs 72 naive, 5.0× fewer sprite tests, frames byte-identical to one entry per
  layer, stops at the 128-entry cap. `mosaic_avatar` 19 checks.
- **PLAT-069** **Room authoring in Studio** (OH-5). A room scene plus a furniture
  set exports as a loadable cart scene. **Done 2026-12-24 as a headless tool instead of a Studio tab** (the sandbox has
  no SDL2 and Studio is the only target that wants it): `mosaic room` —
  `new / show / info / set / fill / check / render` over the room text, parsing
  through `ms_room_parse` at every step, plus the `ms_room` MCP tool over the
  same verbs. A Studio room tab, if ever wanted, is a shell over these verbs.
  docs/65.
- **PLAT-070** **Per-surface grip/terrain constants read from the level record**
  (FS-3, and PLAT-064 wants the same fields). Road, water and air are one model
  with different constants; the item is that those constants live in cart data
  rather than in VM arithmetic that every cart rewrites.

## P2 · Explicitly deferred

- **PLAT-040** **LoRa (SX1262/E22) driver — assigned to no game.** It is a niche
  **Disposition 2026-12-24 (user): the user will handle LoRa later; it does
  not prevent the device from working and blocks no game.**
  transport: ~kilometre range, tiny payloads, no infrastructure. It is in the
  hardware because the hardware is general, not because a game asked for it. No
  game in this batch gets a LoRa feature until one can state a mode that *needs*
  it. Previously mis-scoped as "Field Relay" in Current Conflict; that mode is
  withdrawn.
- **PLAT-041** Ad-hoc topology B mesh (`docs/23`). No game needs it yet.
- **PLAT-042** Analog-stick emulation from encoders — **excluded** by `docs/24`.
- **PLAT-044** Platformer actor layer: a spawn table in the room asset, a
  state machine per actor, and contact judged by the state a move began in.
  — **done 2026-12-22** (`ms_plat.c`; one behaviour, the husk, with the
  telegraph numbers published in `ms_plat.h` so a HUD reads the same source).
  Six checks in `tools/plat_test.c`; `mosaic run --trace` carries actor state.
- **PLAT-045** MVID encode: per-frame palette ownership and a keyframe on
  every new source map. — **done 2026-12-22** (`codec/mvid_encode.c`). The
  container has one palette block written from the last shot's palette, so the
  first frame now ships every entry; `mvid_enc_source_map` forces INTRA like
  `mvid_enc_palette` already did. Two colour-asserting cases in
  `core/tests/test_video.c` (palette swap mid-clip, padded map repacked to a
  logical stride). Closes `games/star-bunny-32/BUG-compose-pan.md`.
- **PLAT-046** One packer for 8-bit RGB to RGB565.
  — **done 2026-12-22**: there were five hand-rolled packers (`ms_rgb565`, the
  atlas palette builder, `tools/video_main.c`, `tools/bench3d.c`,
  `codec/mvid_encode.c`), four of them masking the low bits. Masking takes the
  FLOOR of a 5-bit cell, and the inverse is 255/31 (8.226) rather than 8, so the
  round trip lands up to 7 too bright in red and blue - a systematic bias applied
  to every authored colour before it was drawn. One rounding helper now;
  `bench3d` duplicates the four lines because it builds standalone. Verified
  size-neutral: the same project rebuilt with the masking packer is also 8,066 B.
  Palette words change; cart size does not.

## Asset stand-ins (opened by the PLAT-005 audit, closed 2026-12-22 — `docs/42`, `docs/43`)

- **PLAT-047** **A cart cannot say "this asset is temporary".** — **done**
  (`docs/43`): the `.placeholder.` filename convention, a `stand_in=` manifest
  line, `[stand-in]` marks in `inspect`, exit 4 from `validate --shipping`.
- **PLAT-048** **current-conflict** — **declared** (`level.placeholder.png`,
  `player.placeholder.png`, `theme.placeholder.mid`). The cart now says five of
  its seven assets are stand-ins instead of only `VERTICAL-SLICE.md` saying so.
  Replacing the art is still a game-design decision.
- **PLAT-049** **full-send** — **declared**. Its cart admits the shared starter
  art and the stub music; a racing game still needs a kart, a chase camera and
  more than one screen.
- **PLAT-050** **lambda-of-doom-tournament** — **declared**. A first-person
  shooter has no billboard art at all yet, so this cart's art cannot survive the
  3D work; the declaration is now in the file, not in a reviewer's memory.
- **PLAT-051** **open-house** — **declared**. Same shared files, same honesty
  problem, now visible in `mosaic inspect`.

## Authored music

- **PLAT-052** **one 154-byte loop in all six carts** — **done for
  star-bunny-32**: `tools/mktheme.py` (a text notation → SMF compiler) authored
  an 8-bar 5-track theme (`art/theme.notes`, 1321 B) and the cart carries it, so
  star-bunny-32 now ships **zero** stand-ins. The other five declare the stub.
  See PLAT-053 for what happened when it was played.
- **PLAT-053** A cart's music is silent.
  — **done 2026-12-22** (`docs/47`). Three defects, not one. (1) `ms_game_load`
  parsed the manifest and then replaced it with a `title=Untitled` placeholder,
  because the "no manifest" fallback was nested in the `else` of the palette
  call — so `boot_song` was always empty and the player never started.
  (2) The tick clock compared a free-running microsecond counter against a
  block-local frame index, so the song stalled at tick 2 and each tick replayed
  every earlier event. The player is now cursor-based (one `ms_trk_cur_t` per
  track, Q16 frame position, tempo applied at its own tick) and the block is
  split at event boundaries. (3) `ms_synth_note_on` recovered the channel's
  program by scanning sounding voices, so every program change sent at tick 0
  was lost; `ms_synth_t` now carries `prog[16]`. (4) The mix divided by
  128 × 127 twice: one voice at full everything was 261/32767. Signed now, with
  a quarter-scale per-voice headroom. Measured: budget voice-frames 0 -> 2291 on
  star-bunny-32, theme peak 4128 under a real 8-second play-through, audio
  0.127 ms of a 1.858 ms frame. `tools/music_test.c` is nine checks. Tracks went
  from four to eight because a real theme uses five.

## Opened from the Mode 7 study (docs/54)

- **PLAT-071** — sky backdrop. An elevation panorama sampled by the per-row ray,
  so pitch moves the horizon by geometry and any sky works without a fog constant.
  Done in dca2cb5; haze is now per column, taken from the panorama's own bottom
  row (see docs/51).
- **PLAT-072** — walls that are not grid cells. `ms_r3d_seg_t` is a floor segment
  at any angle, rasterised per column with nearest-wins against the grid, which
  removes the 8 px staircase a curve produces in a cell wall. The grid stays the
  simulation model. Done.
- **PLAT-073** — mosaic. A 2x2 / 4x4 block mode driven by the same depth the fog
  uses: it hides distance crawl and buys fill back. The SNES had it as a register
  (`$2106`); two games in the tree have asked for the look by name.
- **PLAT-074** — sprite frame sets and depth LOD. One texture per billboard is a
  stick figure in a turning game. Needs a frame index per object and a distance
  table, which is also where a face gets its angles.

## Opened by the circuit (docs/55)

- **PLAT-075** — the road surface. A ribbon of chords solved per screen row, with
  the texture sampled u-across / v-along so the markings turn with the track.
  Done. The palette ceiling (`MS_MAT_MAX` 8) had to move to 16 with it: a surface
  id was clamped silently to palette 0, which is a grey road with no kerb.
- **PLAT-076** — perspective-correct v along the road. v is interpolated
  linearly per row from a chord frame, so at grazing angles the centre dashes
  shift by a pixel between rows. One divide per span, not per pixel.
- **PLAT-077 (done, docs/58)** — a contact shadow for a billboard. A kart on the far side of a
  bend has no ground contact and reads as hovering; a darkened ellipse under it
  is the whole fix and it is also the first thing a face needs.

## Opened by the hills pass (docs/56)

- **PLAT-078** — hills and valleys. A world y at each end of every chord, the
  floor solve run twice per row (flat plane to find where, height to solve again),
  rails on their own base height, the eye riding the profile. Done: `--hills`.
  The elevation is visual only -- the physics is still flat-track.
- **PLAT-079** — crest occlusion. A rise should hide the road behind it; the floor
  is solved per row and drawn far to near, so it does not. The strip pass (PLAT-080)
  gets this free with the reference's "screen y lower than the last drawn" clip.
  A depth-based version was written and withdrawn unverified.
- **PLAT-080 (done, docs/57)** — the strip pass. Project each chord's four corners, rasterise the
  rows between its edges, u across / v along. This is the pass that makes a BANKED
  (rolled) cross-section possible at all -- a tilted plane is not a constant-y row,
  so the current ladder cannot express it -- and it replaces three special cases
  (crest clip, rail occlusion, contact shadow) with one general one.

- **PLAT-081** — banking as a design number and a camera that can look down a
  banked corner. `BANK_K` at 7 degrees is real geometry but reads subtle; 20
  needs the follow camera to stop being a level eye.
- **PLAT-082** — feed the elevation into the physics: `lat`, `psi` and the speed
  profile are still flat-track values, invisible at 5.8 % grade and not at 12 %.
\n
- **PLAT-083 (done, docs/58)** — the driver reads the road: pure pursuit over the
  centre line (preview 0.40 s of road), bank angle and bank-assisted curvature,
  grade into speed and bank into yaw, camera pitch from the grade. Fixed with it:
  the bank roll was inside-high, the lateral drift sign was mirrored against the
  world, the barrier response parked a gentle kart on the rail, and curvature()
  read 0.30 rad/px at every turn wrap. Measured: heading p95 142 deg/s (was 2053),
  0 barrier taps (was 32), lap 11.88 s (was 13.50, the speed profile had been
  braking for the phantom hairpin). An NPC calls the same drive_bank().
- **PLAT-081** — camera ROLL is the part still open: the sky row and the wall
  columns both assume a level horizon. Pitch and bank-aware eye height are done.

- **PLAT-084** — the graph compiler's `playsfx` node emits prog and note with `LDI` (a raw integer in this VM) into registers `PLAYSFX` reads as 16.16 (`>> 16`), so a graph-triggered effect asks for program 0 note 0. Same emission the save nodes had before they were fixed to `eldi32(n << 16)`. Left alone here because it changes what every demo cart sounds like.
  — **done 2026-12-24.** `ms_build.c` emits `eldi32(e, 9, prog << 16)` and
  `eldi32(e, 10, note << 16)` for the `playsfx` node, so the node's `prog=` and
  `note=` reach `ms_game_sfx` as the cart intended. Verified by optrace (LDI32
  into regs 9/10 before PLAYSFX; before it was LDI) and by audio energy: two
  carts differing only in `note=` (72 vs 48) were identical before and differ
  after. `tests/playsfx_node.py` (ctest `mosaic_playsfx_node`). Every demo cart
  with a playsfx node now sounds what it says: rebuild them to pick it up.
