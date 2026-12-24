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

## Where things stand (2026-12-22)

| Area | State |
|---|---|
| Five game projects | Scaffolded; 5 carts build + validate; one M1 movement seed exists |
| Platform resolution | 320×240 confirmed as baseline; QFA is opt-in (`QUALITY.md` Rule 1) |
| Shooters | Re-scoped to **first and third person** — the top-down M1 seed is superseded |
| Aiming | Encoder = fast turn, gyro = fine aim (`docs/33`); nothing implemented |
| Content rating | Three tiers defined, names TBD (`docs/32`); no manifest field |
| Networking | Unstarted (`docs/23`); blocks three games' online halves |
| LoRa | Present in hardware, **assigned to no game** — see PLAT-040 |

## Per-game lists

- [`games/current-conflict/TODO.md`](games/current-conflict/TODO.md)
- [`games/lambda-of-doom-tournament/TODO.md`](games/lambda-of-doom-tournament/TODO.md)
- [`games/full-send/TODO.md`](games/full-send/TODO.md)
- [`games/unbalanced/TODO.md`](games/unbalanced/TODO.md)
- [`games/open-house/TODO.md`](games/open-house/TODO.md)

---

# PLAT — platform items

## P0 · Resolution and quality gates

- **PLAT-001** Confirm 320×240 as the documented baseline in every GDD; remove
  any "160×120 base" claim. *Done:* `grep -rn "160×120" games/*/GDD.md` returns
  only QFA-justified references. — **done in this pass**, kept as a standing check.
- **PLAT-002** `QFA-TEST.md` convention for `--allow-qfa` test builds: what was
  measured, on what hardware, what the number bought. Test artifact, not a release.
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

## P0 · 3D for the shooters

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
  `tools/cam_test.c`. Remaining: the renderer consuming it (PLAT-006 runtime) and
  head bob / viewmodel sway, which are art-timing, not maths.
- **PLAT-009** Third-person camera: orbit target, over-shoulder offset, pull-in
  on wall collision (shares PLAT-030).
- **PLAT-010** 1P↔3P switch with no frame hitch and identical hit registration.
- **PLAT-011** Weapon viewmodel layer: own sprite layer, sway, recoil, muzzle flash.
- **PLAT-012** Screen-centre reticle as authority; world ray originates at the
  weapon in 3P. *Done:* the same shot resolves identically in both cameras.
- **PLAT-013** Draw distance + depth fog to bound fill rate. *Done 2026-12-22 as
  PLAT-055* (`docs/50`): distance is no longer a length. The budget is in objects
  and pixels and the far plane is derived from it, with fog defined from the
  derived plane so nothing can pop at the cut.
- **PLAT-014** Per-scanline affine sprite matrix (`ROADMAP` §1 "sprite matrix").
- **PLAT-015** Measure: 320×240 with 8 animated actors + 1 viewmodel, ms/frame.

## P0 · Aiming and input

- **PLAT-016** ICM-42688-P driver: ODR ≥ 1 kHz, ±250 °/s, FIFO, INT, I²C bus 0.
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
- **PLAT-022** Aim state machine: hip / ADS with turn-rate ×, gyro-gain ×, FOV.
  — **done 2026-12-22** for turn rate and gyro gain (18 000 vs 8 085 mdeg per
  3 detents; 328 vs 525 mdeg per frame at 20 deg/s). FOV narrowing belongs to the
  renderer and lands with PLAT-008.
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
- **PLAT-054** **The gyro is a platform control, not a shooter's feature.**
  — **done 2026-12-22** (`docs/45`): `ms_gyro.c` (bias, temperature, sample
  averaging, clamp, stillness) → `ms_tilt.c` (complementary filter: the gyro
  carries the angle, gravity pins it, both guarded against linear acceleration)
  → `ms_motion.c` (three uses and their tuning: aim, steer, fly) →
  `GYRO`/`TILT` opcodes and `ms_input_t`. Steering is absolute tilt with 4° of
  wrist slop and full lock at 32°; flight is a wrist rate with half-cubic expo; a
  shooter still uses `ms_aim`'s merged integrator, now fed the *conditioned*
  rate. `mosaic run --script` takes `gyro=X,Y,Z` and `acc=X,Y,Z` (raw sensor, so
  a script exercises the whole pipeline) and prints what the device did. Nothing
  forces a cart to use it, and a console with no IMU answers zero.
- **PLAT-025** Motion-sickness floor: minimum turn rate under any setting.
  — **done 2026-12-22**, applied to player-driven turns only: forcing a floor on
  gyro corrections would keep the view moving after the wrist stopped.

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
  A window now dies with the track that opened it. Remaining: per-actor
  overrides instead of per-kind.
- **PLAT-028** Multi-layer parallax (FR-1, Star Bunny 32).
- **PLAT-029** SVG rasterisation path in the asset pipeline (FR-3).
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
  claim now true) and `docs/35`. Remaining: the **cart runtime wiring** — nothing
  in `ms_game.c` opens an image or flushes on frame boundaries yet, and where the
  image lives on hardware (PLAT-016 NVS) is unmeasured.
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

## P2 · Explicitly deferred

- **PLAT-040** **LoRa (SX1262/E22) driver — assigned to no game.** It is a niche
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
- **PLAT-052** **one 154-byte loop in all six carts** — **done for
  star-bunny-32**: `tools/mktheme.py` (a text notation → SMF compiler) authored
  an 8-bar 5-track theme (`art/theme.notes`, 1321 B) and the cart carries it, so
  star-bunny-32 now ships **zero** stand-ins. The other five declare the stub.
  See PLAT-053 for what happened when it was played.

## Authored music (opened 2026-12-22 — `docs/44`)

- **PLAT-057** Multiple palettes: a material bank, so an object cannot blend into
  the surface behind it. — **done 2026-12-22** (`docs/52`, `core/src/ms_mat.c`).
  Eight 256-entry RGB565 palettes (4 KiB), a surface names one, and the same 8bpp
  mask through three palettes is three differently coloured characters for one
  texture. Measured on the same frame: mean chroma 6.62 -> 11.66 of 31, peak 8 -> 26,
  stone at chroma <= 4 against a figure at >= 13, closest figure/wall fill pair 60
  apart. Note this is the 3D layer's module; `ms_pal` (PLAT-036) remains the PPU's
  16-colour bank cycling, and the two are separate on purpose.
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
- **PLAT-060** Translucency. — **open**. Alpha today is a 1-bit cutout (texel
  index 0 transparent, everything else opaque); no blend, no soft edges, no
  smoke, no glass. `fogmix` is already a 0..32 shift blend, so the arithmetic
  exists and only the alpha source is missing. Options and costs in `docs/51`:
  dithered levels (free, era-correct), a per-texel alpha byte (4 -> 8 KiB per
  texture), or reserved palette blend levels. Needs a call on which, because it
  changes the texture format.
- **PLAT-058** Two figures at the same distance must not swap which is in front. —
  **done 2026-12-22** (`docs/51`). Billboards drew in caller-array order with a
  wall-only depth test, so passing actors flickered through each other. Now
  sorted farthest-first (insertion sort, <=64 entries) and painted in that order;
  `-DMS_R3D_LIST_ORDER` reproduces the old pass so `occlude_test` check 6 can
  prove it fails without the sort (3969 px differ). ctest 24/24.
- **PLAT-056** Culling is not occlusion: a billboard behind a wall still costs
  budget and can extend the far plane. Also open with it: in the standing corridor
  the emitted plane reads 312 px against a deepest drawn wall of 227 px, so the
  fog ramp is scaled from an inflated number even though the picture is right.
  Both need the wall depth buffer fed back into the candidate list.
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
