# Unbalanced — Game Design Document v0.1

**Logline:** You are already strong enough to win. The game's job is to make that
irrelevant.

**Status:** design draft. No code, no art, no cart. Working title — the name
`Unbalanced` is the brief's own and is used as-is until a clearance pass says
otherwise (§9).

---

## 0 · Original brief (verbatim)

> "Unbalanced" is a 2D side scrolling platformer where you play an overpowered
> and way too capable character but the difficulty scales up to insane levels
> where loadouts and builds become more important than just being good, a
> strategy platformer for people who've seen it all, mixing Castelvania, Mario,
> Sonic, Metal Slug, etc.

---

## 1 · What this is

A 2D side-scrolling action platformer built on one deliberate inversion: **the
character never gets weaker, and the character's power is not the difficulty
dial.** By the end of level two the player can double jump, dash, wall-cling,
slide, spin-attack, shoot, and whip. Nothing is taken away. What escalates is the
*opposition's answer to the build*, until raw execution stops being sufficient
and the pre-level loadout becomes the actual game.

Three influences are structural, not decorative:

| Source | What is taken | What is deliberately refused |
|---|---|---|
| **Castlevania** | Sub-weapon economy, gothic verticality, item-dependent traversal | Drop rates. Nothing here is random. |
| **Mario** | Readable jump arcs, block language, tight 16 px grid | Momentum-free forgiveness. |
| **Sonic** | Slope/loop speed, layered parallax depth | Speed as a reward for nothing. |
| **Metal Slug** | Heavy weapon feel, destructible scenery, dying in one hit | Continues as a difficulty crutch. |

The result reads as a **strategy platformer**: a game you prepare for at the
loadout screen as much as you execute in.

## 2 · The inversion, stated precisely

Most action games scale enemy HP. This one scales **counter-coverage**.

Every damage type, movement verb and defence the player can equip has a
published counter. The Director (a deterministic, seeded encounter planner, not
a random spawner) reads the player's loadout at level start and allocates the
level's finite enemy budget to cover it. Stack fire and the level fields
fire-warded husks. Lean on dash-i-frames and the level adds contact-denial
floors. Take the whip and the level adds ceiling geometry the whip cannot reach.

The player's answer is not reflex. It is the second loadout screen — mid-run
re-equip at checkpoints — and the knowledge that the counters are *published*.
A player who reads the counter table can plan a route the Director cannot cover.

**Design rule D1 — the Director is honest.** Every counter it may deploy is
listed in the in-game compendium before the level starts, in the same order the
allocation uses. No hidden adaptation, no rubber-banding, no "the game cheats"
feeling. The difficulty is unfair-looking and completely legible.

**Design rule D2 — power is never the reward.** Unlocks are *options*, never
statistics. Tier 1 gear is not obsolete at tier 6; it is narrower.

## 3 · Core loop

```
LOADOUT (6 slots, 40 modules)
   ↓  published counter preview for the next level
LEVEL (4-7 minutes, checkpoint-gated, 3 re-equips at checkpoints)
   ↓  execution + mid-level re-equip
SCORE / RANK (execution + economy + route novelty)
   ↓
UNLOCK (modules, not power)
   ↓
LOADOUT …
```

Runs are level-based, not roguelite. A level is a puzzle with a body count.

## 4 · Structure

- **Campaign** — 24 levels across 6 "acts", each act introducing one new
  movement verb and one new counter family.
- **Endless Ascent** — the escalation mode. Director budget rises without a
  ceiling; leaderboard is depth reached. This is where builds break.
- **Build Trials** — 12 hand-authored puzzles that ship a fixed loadout and ask
  for a clear condition. The tutorial for the strategy layer.
- **Daily Contract** — one seeded level per day, same seed for every player on
  the same firmware build. Deterministic daily comparison without a server.

No online requirement anywhere. Daily Contract comparison is by seed string.

## 5 · Content budget (platform-honest)

| Item | Budget | Note |
|---|---|---|
| Playfield | 320×240 native, no QFA | Parallax costs frame time, not resolution (`QUALITY.md` Rule 1) |
| Tiles | 2 BG layers, 8×8, 4bpp | Parallax needs FR-1 (see FEATURE-REQUESTS) |
| Actors | 128 OAM entries, 64 entities | Actor animation needs FR-2 |
| Palette | 2 × 256; one BG bank, one sprite bank | Palette swaps = act identity, not new art |
| Audio | MIDI only, 16 voices, no PCM | Weapon SFX are synth one-shots |
| Cart | ≤ 4 MB | 24 levels at ~90 KB tiles+layout each fits |
| Program | ≤ 256 KB bytecode | Director logic is table-driven, not solver |

## 6 · What is blocked

- **FR-2 (sprite track)** — without per-actor animation tracks, the player
  cannot dash-blink, enemies cannot telegraph, and a platformer has no readable
  combat. This is the single hardest gate on the project.
- **FR-1 (parallax)** — Act 3 onward assumes layered depth; one BG layer makes
  it flat.
- **Save memory** — checkpoint state and module unlocks need cartridge save,
  listed as unimplemented in `docs/07`.

## 7 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, this doc, FEATURE-REQUESTS, mountable empty cart |
| M1 | Movement | One room, all six verbs, 60 fps, input latency ≤ 2 frames |
| M2 | Director | Seeded allocator producing a legible counter set from a loadout |
| M3 | Vertical slice | Act 1 level 4, 6 modules, one act boss, one checkpoint re-equip |
| M4 | Strategy layer | Full 40-module table, compendium, Build Trials 1-4 |
| M5 | Content | 24 levels, 6 acts, Endless Ascent, Daily Contract |

## 8 · Open questions

1. Is the Director allowed to *fail* — i.e. produce an unwinnable allocation and
   say so? (Current answer: no. It must always leave one route open, and the
   compendium must let a reader find it.)
2. Should mid-level re-equip cost score, time, or nothing? Nothing is cleanest
   but removes the pressure that makes builds matter.
3. Does the overpowered character ever die to something that is not a counter?
   (Current answer: yes — pits and crush hazards, unchanged from level 1. The
   world stays lethal; only the enemies escalate.)

## 9 · Naming & legal flags

- `Unbalanced` is a common English word. As a title it is usable but weak as a
  mark — the same conclusion reached for `Mosaic` in `docs/31-brand.md`. A
  clearance pass belongs with the rest of the batch before any logo work.
- The brief names Castlevania, Mario, Sonic and Metal Slug as influences. None
  of those names, characters or iconography may appear in the game, its store
  text, or its marketing. Influence is expressed mechanically only.

## 10 · Standing notes (added 2026-12-22)

- **Resolution:** 320×240 native. This game has no measured reason to use QFA,
  so it does not (`QUALITY.md` Rule 1).
- **No networking, no LoRa.** This is a single-player game; neither radio is
  used, and neither should be added later "because it's there".
- **Content tier:** Green (`docs/32`).
- **Task ledger:** `TODO.md` in this folder; platform items in `/TODO.md`.
