# 48 — The 3D gate is removed

*2026-12-22. Decision record. PLAT-006's hardware run stops being a go/no-go and
becomes a tuning checkpoint; both shooters proceed.*

## What the gate was

PLAT-006 (software 3D renderer) ended with one open item: run the bench on the
P4 itself. Its number was declared "the go/no-go for both shooters", so
PLAT-007…015 and every First/Third-person item in Current Conflict and Lambda of
Doom sat behind it. The board does not exist yet. A measurement that cannot be
taken was deciding whether ten items could be started.

## Why that was wrong

Not because the number does not matter — because of *what the number can change*.

The gate was written as though the measurement had two outcomes, "3D is
affordable" and "3D is not, cancel the shooters". Neither is how this platform
fails. If the P4 is slower than modelled, the renderer does not become
impossible; it draws less. Draw distance, fog start, actor count, texture size
and the viewmodel layer are all tunable per cart, and two of them are already
ledger items (PLAT-013 draw distance and fog, PLAT-014 the sprite matrix). The
one thing a slow measurement would never justify is deleting the game, because
the game is the reason the renderer exists.

There is a second, sharper reason. The gate was on the *harness*, and the harness
uses doubles on a host. Whatever the P4 says, the code that ships is an integer
engine module that does not exist yet. That port is the real risk, and it is
measurable on the host, frame by frame, with the same counters every other
module is held to. Gating on the far measurement while the near one was
unmeasured was backwards.

## What replaces it

Three checkpoints, in the order they can actually be taken:

| # | Check | Where | What it can change |
|---|---|---|---|
| 1 | **Engine module budget** — the integer renderer, measured per frame with `mosaic budget` | this sandbox, every commit | everything, because it is the shipping code |
| 2 | **Cycle-model frame cost** — counters × the per-unit table in `tools/budget_main.c` | this sandbox, every commit | draw distance, fog, actors |
| 3 | **P4 confirmation** — the same scene on the board | when a board exists | tuning only: fewer cells of fog, fewer actors. Never "no game" |

Checkpoint 1 is the one that matters and it is not blocked on anything. The
harness numbers it inherits:

| Scene | Writes/frame | Host ms | Derived at 20 cycles/px, 400 MHz |
|---|---|---|---|
| corridor (24×24 cells, 5 textures) | 83,682 | 0.099 | 4.18 |
| arena (open, 8 actors) | 116,154 | 0.099 | 5.81 |

16.7 ms is the frame. A derived 5.81 ms with 8 animated billboards is a third of
it, which leaves room for gameplay and the PPU's own background work — and if it
does not, the ladder below is what gets spent, in that order.

## The quality ladder, in the order it is spent

When checkpoint 1 or 3 says the frame is too expensive, this is what gives way.
It is written down now so the decision is not made in a panic later:

1. **Actor count.** 8 animated actors → 6. Cheapest, and the one a player is
   least likely to notice in a corridor.
2. **Fog.** Fog start closer (24 → 18 cells), so the far cells are never drawn.
   Costs atmosphere, not readability, because fog is already the excuse.
3. **The object budget.** 96 → 72 → 48 objects (`PLAT-055`), which shortens the
   draw distance *by construction*: the plane is derived from what fits, and fog
   is defined from the plane, so there is never a wall of nothing to tune away.
4. **Texture size.** 64×64 → 32×32 per surface, halving the cache pressure. Needs
   an art pass, so it is a decision, not a switch.
5. **The viewmodel layer** drops to half resolution *in its own layer*. It is a
   3D-adjacent sprite, drawn over a finished scene, and the eye does not measure
   it against the world.

Not on the ladder: `qfa=1` in a cart. Half-resolution output is a **player**
setting (PLAT-043) and a cart never declares it (PLAT-002); a build refuses
`qfa=1` without `--allow-qfa`, and no cart in this repository asks for it. Full
Send's chunky look is art direction at 320×240 (FS-001), not a resolution cut.

## What this changes

- PLAT-006: gate removed, P4 run reclassified as checkpoint 3.
- PLAT-007…015: unblocked. PLAT-008's maths landed the same day (`docs/49`).
- Current Conflict `CC-001` (one textured corridor, measured) and Lambda's
  equivalent: unblocked, built against the harness numbers.
- Full Send is unaffected — it is a 2.5D road with billboards, not a cell
  renderer, and was never behind this gate.

## The risk being accepted, stated plainly

The engine module may come in above the derived 4–6 ms, and the first honest
number may arrive after a shooter already has a room, a camera and a shooting
prototype. That is acceptable because the ladder above exists and because the
shooters' design degrades: a corridor shooter with 24 cells of fog and six
actors is still the game in the GDD. The thing this decision refuses is the
alternative — a game that does not exist because a board did not arrive.
