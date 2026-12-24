# Current Conflict — TODO

Atomic items. `PLAT-###` items live in the root [`TODO.md`](../../TODO.md).

**Direction change (2026-12-22):** the shooters are **first and third person**.
The M1 top-down seed in this folder is `SUPERSEDED` — it stays as a movement
sandbox and as a source of ground texture, not as the game's camera.

## Superseded

- **CC-000** ~~Top-down camera~~ → `SUPERSEDED`. The 320×240 compound art and
  the operator sheet remain usable as ground texture and as a 3P character base.

## P0 · Prove the view exists

- **CC-001** ~~One corridor room, textured, 320×240, 60 fps.~~ — **SHELVED
  2026-12-23 as a tech demo.** The room exists: `tools/r3d_fly.c` walks the same
  corridor `tools/occlude_test.c` measures, 300 frames at 307 columns and 22
  objects, and `bench/3d-gate/` holds the frame. What is *not* built is a cart —
  the demo has no manifest, no assets of its own and no game attached. Building
  it as a cart now would mean authoring a level for a game whose camera, viewmodel
  and aiming are all still moving, and the last six commits showed how much
  renderer work a cart-less loop produces. The corridor stays as the harness it
  is; the cart is built when CC-002/CC-003 have a camera and a soldier to put in
  it, or when the engine has nothing left the games are waiting on.
- **CC-002** Camera switch in that room: 1P → 3P → 1P, no hitch. Depends on
  PLAT-008/009/010. *(Engine side done 2026-12-24: `ms_view_toggle` / `ms_view_cam`,
  gated by `shoot_gate_test` — the cart in the corridor is still to be built.)*
- **CC-003** Character in 3P that reads as a soldier at 16–24 px tall. This is the
  make-or-break art question: if the silhouette is a blob, the camera choice is wrong.
- **CC-004** Viewmodel: rifle at rest, hip pose, ADS pose, recoil, muzzle flash.
  *(Engine layer done 2026-12-24: `ms_weapon_*` in `ms_view`; the rifle art itself
  is the cart's to make.)*
- **CC-005** Measure hip vs ADS frame cost — ADS narrows FOV but adds a weapon
  pose change. Record both numbers. *(Harness numbers 2026-12-24, docs/67: hip
  150 962 fill px/f, 1.48 ms host vs ADS 192 359 px/f, 1.58 ms — ADS is more
  sprite fill, fewer columns (259 → 178). P4 confirmation pending.)*
  *(2026-12-24: a generated back-view card `art/shoot-gate/soldier_back.png`
  now stands in `shoot_gate_demo`; the proper character art call is the owner's.)*

## P1 · Make it a shooter

- **CC-006** One-shot lethality: torso lethal, limb bleed, medkit stops bleed.
  *Done:* a scripted firefight where one bad angle loses in < 2 s.
- **CC-007** Four hostiles with `patrol → alert → pinned → dead` states. Depends
  on PLAT-026.
- **CC-008** Suppression: 3 rounds inside 1.5 tiles in 0.5 s forces `pinned`.
- **CC-009** Ammo and resupply: magazine model, one cache per mission, no magic pool.
- **CC-010** Line-of-sight cone with per-tile cache, staggered re-query every 6
  frames. Depends on PLAT-026/030. *Done:* 12 hostiles inside 1.4 ms average.
- **CC-011** Aiming on the real pad: encoder fast-turn, gyro fine-aim, hip/ADS.
  Depends on PLAT-016…025. *Done:* a moving target tracked at 20 tiles without
  the view oscillating.
- **CC-012** Gyro disabled by default until PLAT-017 passes its 10-minute drift
  test — a drifting aim is worse than no gyro.

## P2 · Squad

- **CC-013** Encoder 2 radial: 8 orders, selectable in ≤ 1.5 s while moving.
- **CC-014** Three squadmates that obey: MOVE / HOLD / BREACH first, then the rest.
- **CC-015** Squad failure must be attributable — every death traceable to an
  order or terrain. *Done:* playtest asks "what did I do wrong" and the answer is
  nameable.
- **CC-016** Mission 1 "Cold Open" grey-box, six beats, one checkpoint.

## P2 · Campaign shell

- **CC-017** Briefing screen: map, objective, loadout, squad preview.
- **CC-018** Suspend-safe checkpoint that survives power-off. Depends on PLAT-031.
- **CC-019** Rating: **Yellow** in the manifest once PLAT-032 exists.
- **CC-020** Fictional geography and belligerents pass — no real conflict, no real
  army, no real weapon manufacturer names.

## P3 · Online (blocked)

- **CC-021** Topology A host + client. Blocked on PLAT-038.
- **CC-022** 10 Hz state / 30 Hz input, keyframe reconnect. Blocked on CC-021.
- **CC-023** Server-authoritative hit resolution. Blocked on CC-021.
- **CC-024** Bots via the player code path so 2v4 lobbies work. Blocked on PLAT-039.
- **CC-025** ~~Field Relay over LoRa~~ → `SUPERSEDED` by PLAT-040. No LoRa feature
  in this game.
