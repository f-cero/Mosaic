# Unbalanced — TODO

Atomic items. `PLAT-###` items live in the root [`TODO.md`](../../TODO.md).

This is the batch's **most tractable** project: no new renderer, no network, no
3D. It should be the one that proves the platform can ship a game.

## P0 · Movement and one room

- **UB-001** Six verbs in one room at 60 fps: double jump, dash, wall-cling,
  slide, spin-attack, shoot. **Done 2026-12-22** — `ms_plat.c` runs all six,
  input latency is the same frame (≤ 2 required), jump apex 36 px, dash 57 px,
  double jump 63 px; `tools/plat_test.c` asserts every number. Remaining: a hand
  on a pad to tune the constants.
- **UB-002** Character animation via sprite tracks. Depends on PLAT-027.
  **Done 2026-12-22** — the cart carries the tracks. `tracks.txt` lists anim
  records (first/count/fps/loop) and claims a base for the player and per actor
  kind; the build packs them as `MS_A_ANIM` and resolves each spawn's track, so
  the device resolves `base + state` with no lookup and no per-frame VM writes.
  The runtime owns the clock and resets it on every track change. The sheet was
  re-ordered so a cycle's frames are adjacent (walk A/B are 1 and 2).
- **UB-003** Tile collision: solid, one-way, slope, hazard. Depends on PLAT-035.
  **Done 2026-12-22** — all four kinds implemented and tested; the room is
  authored once in `art/make_room.py` and emitted as both `room.txt` (collision)
  and `level.png` (art) so they cannot drift.
- **UB-004** One enemy that telegraphs and can be dodged — the readability test.
  **Done 2026-12-22** — the husk: 56 px sight behind a clear line, 30-frame
  amber wind-up on an unchanged silhouette, 47 px lunge, 36-frame exposed
  window with its eyes dark. Only the lunge deals damage; a body that did not
  flash cannot hurt you. Spin (40-frame cooldown) and stomp are the two answers.
  Six checks in `tools/plat_test.c`; the contract is in `docs/34`.

## P1 · The inversion (the actual game)

- **UB-005** Director v0: reads a loadout, emits an enemy allocation from a
  seeded table. Deterministic. Depends on PLAT-033.
- **UB-006** Counter table: every damage type, verb and defence has a published
  counter; the compendium reads from the same table the Director does.
- **UB-007** Legibility test: a player reads the compendium, plans, and the plan
  works. *Done:* a playtester wins a level they were told was unfair, by reading.
- **UB-008** 12 modules (3 slots × 4 families) with real trade-offs, no
  strictly-better tier.
- **UB-009** Checkpoint re-equip: swap loadout mid-level, with a cost decided
  (score? time? nothing?) and recorded.
- **UB-010** Four Build Trials — fixed loadouts, clear conditions. The tutorial
  for the strategy layer.
- **UB-011** Daily Contract: one seed, same for everyone, no server.

## P2 · Content and shipping

- **UB-012** Act 1 complete: 4 levels, 1 boss, 12 modules.
- **UB-013** Parallax layers for Act 3 onward. Depends on PLAT-028.
- **UB-014** Save: unlocks, best ranks. Depends on PLAT-031.
- **UB-015** Rating: **Green** once PLAT-032 lands.
- **UB-016** 24 levels, 6 acts, Endless Ascent.

## Open design questions to close (not code)

- **UB-Q1** May the Director ever produce an unwinnable allocation? (Current
  answer: no — one route must always exist.)
- **UB-Q2** Does re-equip cost anything? Decide before UB-009 is built.
- **UB-Q3** Does the character still die to pits and crushers? (Current answer:
  yes — the world stays lethal, only the enemies escalate.)
