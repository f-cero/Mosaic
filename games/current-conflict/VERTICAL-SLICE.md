# Current Conflict — Vertical Slice Specification

**Scope:** milestone M1-M3 of `GDD.md`, at the level of detail needed to start
building. Numbers here are derived from `docs/01-platform-spec.md` and are
labelled **[derived]** where the arithmetic is mine and **[measured]** where a
tool produced them.

**Status:** specification only. The cart in `demo/` is a placeholder baseline,
not gameplay.

---

## 1 · Camera and geometry

| Quantity | Value | Basis |
|---|---|---|
| Tile | 16×16 px | 20×15 tiles fills 320×240 **[derived]** |
| Playfield | 320×240, `RICH` mode, 2 BG layers | spec §1 |
| Map, mission 1 | 80×60 tiles (4×3 screens) | large enough to hide a route, small enough to hand-author |
| Map record | 80×60 × 2 B = 9,600 B | SNES-packed entries, spec §2 **[derived]** |
| Tile sheet | ≤ 1024 tiles at 4bpp = 32 KB | spec §5 |
| Actor size | 16×16 standing, 16×10 prone | 4 bpp sprite slot |

Camera is tile-snapped in 16 px steps with a 2 px sub-tile offset for smooth
follow — the 8 px motion discipline from the platform's own rules applies to
camera steps, not to actors.

## 2 · Frame model **[derived]**

60 Hz frame = 16.67 ms. Budget:

| Slice | ms | Note |
|---|---|---|
| PPU scanout (P4, own chip) | — | not in the console chip's budget |
| VM: 4 operators + 12 hostiles | 6.0 | behaviour tables, ~40 nodes each, no search |
| LOS queries | 2.5 | ≤ 16 queries/frame at ≤ 150 cycles each |
| Collision (actors vs tiles) | 1.5 | 16 actors × 4 probes |
| Input + camera + HUD | 1.5 | |
| Radio (Wi-Fi associated) | 0 | pinned to core 1, never on the frame path (`docs/24` §3.1) |
| **Headroom** | **5.2** | |

The critical rule from `docs/24`: the radio runs on core 1 and must never be
preempted by, or preempt, a 60 Hz frame. Competitive play therefore budgets the
netcode on the *radio* core, and the game reads a mailbox.

## 3 · Lethality model

The design's whole claim to "realistic" is here, and it is deliberately not
about gore.

| Concept | Rule |
|---|---|
| Damage | Location-based multiplier on a fixed 100 HP pool: torso 100, limb 45, head 300 |
| One shot | A torso hit with a rifle (damage 100+) is lethal at any range; limbs wound |
| Wounds | Limb hits apply a bleed rate (2 HP/s) and degrade aim 30 %; a medkit stops bleed, does not restore HP |
| Suppression | 3 rounds within 1.5 tiles of an actor within 0.5 s forces a `pinned` state: no fire, reduced move |
| Ammo | Magazine-based, no magic pool; resupply only from fallen squadmates or one cache per mission |
| Death | Actor is dead. No revive in campaign. In competitive, one life per round |

This produces SOCOM's texture (a single bad angle ends a run) without needing
animation fidelity the hardware cannot give.

## 4 · Line of sight

**Algorithm:** Bresenham ray over the tile grid, with a per-cell `opacity`
flag, sampled at 4 px sub-steps; a ray terminates on opacity ≥ 2, is penalised
(sight shortened) by opacity 1 (smoke, foliage), and is capped by a per-actor
sight radius.

**Cone query:** a vision cone is ~24 rays at 2° spacing for a 48° cone. At 150
cycles/ray that is 3,600 cycles — 2.1 % of a 170,000-cycle frame at 240 MHz
**[derived]**. 12 hostiles re-querying every 6th frame keeps the average at
~1.4 ms.

**Cheap trick that must be designed in:** LOS results are *cached per actor and
invalidated by movement across a tile boundary*, not recomputed per frame.

## 5 · Squad command

Four operators. Three are AI. The encoder radial has 8 orders:

| Order | Behaviour | Failure mode (deliberate) |
|---|---|---|
| MOVE TO | Path to tile, hold | Paths through open ground; may be seen |
| HOLD | Defensive, uses cover | Will not reposition if flanked |
| BREACH | Stack on a door, flash, enter | Two die if the room is deeper than expected |
| REGROUP | Return to leader | Slow, loud |
| COVER ME | Suppress a named arc | Burns ammo |
| GO DARK | No fire, no radio | Cannot be recalled for 10 s |
| FLANK | Wide route around the objective | Takes 20-40 s, may not arrive |
| EXTRACT | Break contact to the LZ | Abandons the objective |

**Design rule CC-D1 — squadmates fail plausibly, never randomly.** Every
failure is a consequence of an order given or of terrain. A player who loses an
operator must be able to name the decision that cost them.

## 6 · Mission 1 beat sheet — "Cold Open"

Purpose: teach move, cover, LOS and one squad order in eight minutes, then kill
someone the player liked.

| Beat | Duration | Space | Teaches |
|---|---|---|---|
| 1. Insertion | 60 s | Wadi, 30×20 tiles | Movement, silent walk |
| 2. Patrol | 90 s | Two sight cones crossing a courtyard | LOS, cover, patience |
| 3. Contact | 45 s | 4 hostiles, one flank | One-shot lethality, suppression |
| 4. The order | 60 s | Door + 3 rooms | BREACH, and its cost |
| 5. Loss | 30 s | One operator dies by the book | Consequence, no reload |
| 6. Extract | 90 s | Open ground, 6 hostiles, LZ | EXTRACT, ammo scarcity |

Six beats, one checkpoint at beat 4 (per the GDD's one-checkpoint rule — the
save must be suspend-safe, see CC-4).

## 7 · Competitive netcode (Topology A)

Only the shape, because `docs/23` owns the protocol.

| Property | Value | Reason |
|---|---|---|
| Tick | 10 Hz server state, 30 Hz client input | adequate for 8 cm/s scale movement; cheap on Wi-Fi |
| Client prediction | input replay only, no rollback of others | one authority, no disagreement about hits |
| Hit authority | server | the entire point of Topology A |
| State delta | position (2×2 B), facing (1 B), state byte, per actor | 16 actors ≈ 80 B/tick ≈ 800 B/s **[derived]** |
| Loss handling | ordered reliable for input; unreliable for state with a keyframe every 5 s | |
| Bots | server-side, same code path as players | so a 2v4 lobby still works |

## 8 · Risk register

| Risk | Severity | Mitigation |
|---|---|---|
| Netcode (`docs/23`) never lands | **project-ending for MP** | ship campaign + skirmish first; MP is additive |
| LOS cost at 12 actors | high | per-tile cache + 6-frame stagger, measured at M2 |
| One checkpoint is hostile to a handheld | high | suspend-safe save (CC-4) or two checkpoints as a concession |
| Art: 16 px reads as "not realistic" | medium | lean on lighting (brightness FX), palette per biome, and audio |
| Scope: 12 missions × 8 min | medium | mission 1 is the vertical slice; do not author 2-12 until M3 is fun |

## 9 · What "done" looks like for M3

A player can launch the cart, read a briefing, walk a wadi, be seen, win or lose
a firefight by angle and cover, order a breach, lose an operator, and extract —
in eight minutes, at 60 fps, on hardware, with no network. That is the whole
game's argument in miniature.
