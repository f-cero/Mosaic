# Lambda of Doom: Tournament — TODO

Atomic items. `PLAT-###` items live in the root [`TODO.md`](../../TODO.md).

**Direction (2026-12-22):** this is a **tongue-in-cheek low-rent GoldenEye 64
clone** — first and third person, low-poly rooms, billboard actors — with a
storyline that reads like a fever dream. The previous raycaster-at-160×120 plan
is dead. Raycasters cannot do third person, and 160×120 was a quality regression
this project is not allowed to make (`QUALITY.md` Rule 0).

## Superseded

- **LD-000** ~~Column raycaster at 160×120 as the base renderer~~ → `SUPERSEDED`.
  Reason: (a) no third-person camera is possible in a raycaster; (b) base
  resolution is 320×240. Replaced by LD-001.

## P0 · Prove the view exists (shared with Current Conflict)

- **LD-001** ~~Software 3D room at 320×240: textured walls/floor/ceiling,
  per-column depth.~~ — **SHELVED 2026-12-23 as a tech demo**, same decision as
  `CC-001`. The renderer half is done and measured (`docs/48`, `docs/51`,
  `bench/3d-gate/room-320x240.png`): walls, floor and ceiling from a cell grid,
  per-column depth, billboards occluded and depth-sorted, object-count culling
  with fog, material palettes, per-object opacity. There is no cart around it and
  authoring a level before the camera and the actors settle is the wrong order.
  The go/no-go this item used to represent was answered by `docs/48` — the
  renderer exists and is fast enough to build against; what remains is content.
- **LD-002** Billboard actor: one enemy, depth-sorted, occluded by geometry.
  Depends on PLAT-007.
- **LD-003** 1P ↔ 3P switch in the same room with identical hit registration.
  Depends on PLAT-008/009/010/012.
- **LD-004** Near-plane clip: stand against a wall in 1P, nothing smears.
- **LD-005** Measure: 320×240, 6 billboard actors, 1 viewmodel — ms/frame.

## P1 · Make it GoldenEye-shaped

- **LD-006** Eight weapons, each with hip and ADS states, distinct recoil and
  spread. Includes the crowbar as the only melee/tool.
- **LD-007** Aim-down-sights on the real pad: encoder fast turn + gyro fine aim.
  Depends on PLAT-016…025.
- **LD-008** Enemy state machine: idle → patrol → alerted → firing → dead, with a
  visible "spotted you" beat. *Done:* a player can tell they were seen.
- **LD-009** Two bots on one arena, no pathfinding search (pre-baked nav graph).
- **LD-010** Objective scripting: one mission with a lock, a key and a timer.
- **LD-011** Tone pass: the story is a hallucination, played straight by the
  characters. Document the canon so it stays coherent while being absurd.

## P2 · The planets

- **LD-012** Seven palettes over one texture atlas; swap at level load.
  Depends on PLAT-036.
- **LD-013** Planet rules as data, not code paths — one table, seven rows.
- **LD-014** Ferrum tour: 3 arenas, deathmatch to 10 vs. 2 bots. First playable.
- **LD-015** Mutable geometry for Grit's destructible scenery. Depends on PLAT-034.
- **LD-016** Boss arena per tour.

## P3 · Later

- **LD-017** Co-op Hive survival. Blocked on PLAT-038.
- **LD-018** 4v4 Bastion classes. Blocked on PLAT-038.
- **LD-019** Rating: **Yellow** once PLAT-032 lands.
- **LD-020** **Title clearance — mandatory before any public use.** The current
  title contains three live marks (Doom, Tournament, Lambda). Working title only.
