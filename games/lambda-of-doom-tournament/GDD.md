# Lambda of Doom: Tournament — Game Design Document v0.1

**Logline:** Seven classic shooters walk into an arena; the arena is a solar
system, and each planet is a rule set.

**Status:** design draft. No code, no art, no cart. Working title from the brief.

---

## 0 · Original brief (verbatim)

> then the fantasy sci-fi shooter Lambda of Doom: Tournament where we mash up all
> the classics, half life, doom, unreal, quake, duke nukem, left for dead, team
> fortress, and use an interplanetary system for the game modes, the many game
> types being different campaigns of battle

---

## 1 · What this is

A **first-person arena shooter that runs at 160×120 and upscales 2×** — a
raycaster, in the Wolfenstein/Doom lineage, which is the one 3D form this
hardware can honestly deliver at 60 fps.

That choice is also the joke and the thesis: the game is a mashup of the
classics, built the way the classics were built. The mashup is not cosmetic
skins on one ruleset — **each source contributes one rule that actually changes
how the match plays**, and each rule lives on its own planet.

| Source | Rule contributed | Planet |
|---|---|---|
| **Doom** | Pure speed, no reload, monster infighting | Ferrum (industrial) |
| **Quake** | Vertical arena, rocket jumping, rail hitscan | Cinder (volcanic) |
| **Unreal** | Dodge, double jump, alt-fire on everything | Verdant (overgrown) |
| **Half-Life** | Physics props, scripted set-pieces in the arena | Relay (orbital station) |
| **Duke Nukem** | Interactive scenery, taunts, shrink/Freeze | Grit (strip-mine) |
| **Left 4 Dead** | Co-op horde pressure with a Director | Hive (infested) |
| **Team Fortress** | Class loadouts with hard counters | Bastion (fortified) |

The interplanetary frame is the mode selector. You do not pick "CTF" from a
menu; you pick a planet, and the planet's rule plus its objective define the
campaign of battle. That is what the brief asks for and it is a genuinely good
UI idea: modes become places, and a place can be learned.

## 2 · Platform reality

| Constraint | Value | Consequence |
|---|---|---|
| Render | 160×120 QFA, 2× integer upscale | ~19,200 px/frame of raycast work; the budget that makes 60 fps possible |
| Colour | 4bpp, 2×256 palettes | Textures are 16-colour, palette-swapped per planet — one texture set, seven moods |
| Depth | No Z-buffer | Wall columns are per-column depth; sprites need sorted billboards (new feature, §6) |
| Entities | 64 | 8 players + 24 monsters + projectiles + props |
| Audio | MIDI only, 16 voices | Weapon SFX are synth one-shots; music is the genre's own idiom |
| Cart | ≤ 4 MB | 7 planets × ~6 arena maps at 64×64 cells = comfortable |

## 3 · The renderer, stated plainly

A column raycaster, DDA grid traversal, one wall texture per cell face, floor and
ceiling as flat colour (not textured — that is the Doom-style shortcut that buys
the frame time). Sprites are billboards scaled by depth, occluded per-column
against the wall depth buffer. At 160×120 this is roughly 240 column casts and a
few hundred sprite columns per frame; the P4 PPU has the headroom. This is the
single most credible "3D on this hardware" plan in the batch, and it should be
prototyped before any content is authored.

**Palette as level identity.** Seven planets, one texture atlas, seven 16-colour
palettes. A wall that is rust-brown on Ferrum is bone-white on Relay. Cheap,
legible, and exactly how 1993 did it.

## 4 · Planets and modes

| Planet | Objective | Rule twist |
|---|---|---|
| **Ferrum** | Deathmatch, 10 frags | Fastest movement in the game; no reload |
| **Cinder** | Duel, best of 5 | Small arena, vertical; rail and rockets only |
| **Verdant** | Capture the flag, 3 caps | Dodge and double jump; alt-fire on all weapons |
| **Relay** | Payload push | Physics props block and open routes |
| **Grit** | Freeze tag | Shrinker/freezer pickups; scenery is destructible |
| **Hive** | 4-player co-op survival | Director spawns pressure in waves |
| **Bastion** | Class vs. class, 4v4 | 9 classes, hard counters, no pickups |

A "campaign of battle" is a planet's tour: 5 arenas, escalating objectives,
a boss arena. Single-player is these tours against bots. Multiplayer is any
planet's tour as a lobby.

## 5 · Arsenal

One weapon per source, all fictionalised and renamed (see §8):

| Origin idiom | Weapon | Behaviour |
|---|---|---|
| Doom | Double-barrel | No reload, huge spread, movement-locking |
| Quake | Rail | Hitscan, 1 s cooldown, tracer visible to all |
| Unreal | Flak | Bouncing shards, alt-fire tightens spread |
| Half-Life | Gauss | Charged penetration, pierces one target |
| Duke | Shrinker | Reduces a target's hitbox and damage for 4 s |
| L4D | Melee shove | Staggers, no damage, creates space |
| TF2 | Class primaries | One per class, counter-designed |
| **The lambda itself** | Crowbar | Melee, opens crates, the game's only tool |

## 6 · What is blocked

- **Sorted billboard sprites with per-column occlusion** — the engine has affine
  sprites but no depth-sorted billboard path against a column depth buffer. This
  is the project's core new feature and its biggest risk.
- **Networking** — `docs/23`: unimplemented. Co-op Hive and 4v4 Bastion are
  gated. Single-player tours against bots are not.
- **Destructible geometry** — Grit's rule needs per-cell mutability, which the
  tile map supports in principle but no engine path exposes.
- **FR-2 (sprite track)** for monster animation cycles.

## 7 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, this doc, FEATURE-REQUESTS, mountable empty cart |
| M1 | Raycast core | One 32×32 arena, textured walls, 60 fps at 160×120, measured |
| M2 | Billboards | Sprites depth-sorted and occluded; one monster that walks and dies |
| M3 | Combat | 4 weapons, damage model, frag counter, one bot with a state machine |
| M4 | Vertical slice | Ferrum tour, 3 arenas, deathmatch to 10 vs. 2 bots |
| M5 | Planets | 7 palettes, 7 rules, 5 arenas each |
| M6 | Multiplayer | Blocked on networking |

## 8 · Naming & legal flags

- The title itself is the largest legal exposure in this batch. It contains
  **`Doom`** (id Software's mark), **`Tournament`** (Unreal Tournament, Epic's
  mark), and **`Lambda`** (Valve's Half-Life symbol, and a common symbol
  nonetheless). A shipped title combining live marks in the same class is a
  takedown waiting to happen. This is a working title for the design document
  only; **the shipping title must be cleared and is very likely to be entirely
  different.**
- Weapons, monsters and characters from the seven referenced games may not be
  reproduced or named. The rules (`dodge`, `rail`, `shrinker`) are ideas and are
  free; the *expressions* — sprites, sounds, names, level layouts lifted whole —
  are not.
- Parody is a defence that is narrower and more expensive than it looks. Design
  as if it will not be available.

## 9 · Open questions

1. Does a raycaster at 160×120 actually hold 60 fps with 24 monsters on the P4?
   **Measure before authoring.** This is milestone M1 and it can kill the project.
2. Floor/ceiling as flat colour — or is textured floor worth half the frame
   budget? (Current answer: no. Flat floors, textured walls, Doom-1993 compromise.)
3. Bots that are fun to fight without pathfinding search — behaviour tables with
   pre-baked navigation graphs per arena. Bake at author time, not runtime.
