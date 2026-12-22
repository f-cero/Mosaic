# Lambda of Doom: Tournament — Game Design Document v0.2

**Logline:** Seven legendary shooters walk into a solar system; each planet is a
rule set, and the whole thing is a low-rent GoldenEye 64 clone with a storyline
that reads like a fever dream.

**Status:** design draft v0.2, revised 2026-12-22. No art, no cart beyond a
placeholder stub. Working title only — see §9.

> **What changed in v0.2.** v0.1 specified a column raycaster at 160×120 and
> called that a design choice. Both halves were wrong: a raycaster cannot do the
> third-person camera the game now requires, and 160×120 was a 4× quality
> regression presented as a virtue (`QUALITY.md` Rule 0). The renderer is now a
> **low-poly software 3D pipeline at 320×240** with billboard actors, and both
> first- and third-person cameras are first-class.

---

## 0 · Original brief (verbatim)

> then the fantasy sci-fi shooter Lambda of Doom: Tournament where we mash up all
> the classics, half life, doom, unreal, quake, duke nukem, left for dead, team
> fortress, and use an interplanetary system for the game modes, the many game
> types being different campaigns of battle

**Tone, in the author's words:** a "tongue in cheek low quality GoldenEye 64
clone with a storyline straight out of a hallucinogenic substance trip."

That tone is a target, not an excuse. The jokes land only if the shooting is
crisp and the framerate holds — a parody of a janky game still has to be a good
game, or it is just the thing it is mocking.

## 1 · What this is

A **first- and third-person arena shooter** in the GoldenEye 64 lineage:
corridor-and-courtyard levels, objectives you can fail, weapons you can hear
coming, and enemies that announce themselves before they shoot.

The mashup is structural, not cosmetic. Each source contributes **one rule that
actually changes how a match plays**, and each rule lives on its own planet.

| Source | Rule contributed | Planet |
|---|---|---|
| **Doom** | Pure speed, no reload, monster infighting | Ferrum (industrial) |
| **Quake** | Vertical arena, rocket jumping, rail hitscan | Cinder (volcanic) |
| **Unreal** | Dodge, double jump, alt-fire on everything | Verdant (overgrown) |
| **Half-Life** | Physics props, scripted set-pieces inside the arena | Relay (orbital) |
| **Duke Nukem** | Interactive scenery, taunts, shrink/freeze | Grit (strip-mine) |
| **Left 4 Dead** | Co-op horde pressure with a Director | Hive (infested) |
| **Team Fortress** | Class loadouts with hard counters | Bastion (fortified) |

The interplanetary frame is the mode selector: you pick a **planet**, and the
planet's rule plus its objective define the campaign of battle. Modes become
places, and a place can be learned.

## 2 · Platform reality

| Constraint | Value | Consequence |
|---|---|---|
| Base resolution | **320×240 native** | 76,800 px/frame; QFA only by measured justification |
| Renderer | Low-poly textured cells + billboards | GoldenEye-era geometry, not id-era column casting |
| Colour | 4bpp, 2×256 palettes | One texture atlas, seven palette moods per planet |
| Sprites | 128 OAM, 16 shared affine matrices | Billboard actors; matrix budget is a real limit |
| Entities | 64 | 8 players + 24 monsters + projectiles + props |
| Audio | MIDI only, 16 voices | Weapon SFX synthesised; the score is the genre's own idiom |
| Cart | ≤ 4 MB | 7 planets × 5–6 arenas fits comfortably |

**Why the renderer changed.** A raycaster is a 2D grid walk: every pixel column
is one wall cell. There is no way to place a camera behind the player and look
at the player, because the player is *the camera*. Third person requires actual
geometry with a camera that is not the actor — so the engine needs a small
software pipeline: transform verts, clip, raster textured spans, depth per
column. That is a bigger build than a raycaster and it is the honest one.

## 3 · Cameras — both, always

| | First person | Third person |
|---|---|---|
| Default use | Tight corridors, aiming | Open arenas, seeing your own body, platforming |
| Weapon | Viewmodel layer with sway, recoil, muzzle flash | Held weapon on the character |
| Aim authority | Screen centre | Screen centre — the ray starts at the weapon, not the camera |
| Camera | At the eye | Behind and above, pulls in when a wall is behind |

Switch is instant and always available. **Hit registration is identical in both
modes** — if switching camera changes whether a shot lands, the camera is
broken. See `docs/33` for the aiming scheme (encoder = fast turn, gyro = fine
aim, hip and aimed modes).

## 4 · Planets and modes

| Planet | Objective | Rule twist |
|---|---|---|
| **Ferrum** | Deathmatch, 10 frags | Fastest movement; no reload |
| **Cinder** | Duel, best of 5 | Small, vertical; rail and rockets |
| **Verdant** | Capture the flag, 3 caps | Dodge and double jump; alt-fire on everything |
| **Relay** | Payload push | Physics props block and open routes |
| **Grit** | Freeze tag | Shrinker/freezer; scenery is destructible |
| **Hive** | 4-player co-op survival | Director spawns pressure in waves |
| **Bastion** | Class vs. class, 4v4 | 9 classes, hard counters, no pickups |

A "campaign of battle" is a planet's tour: 5 arenas, escalating objectives, a
boss arena. Single-player is those tours against bots.

## 5 · Arsenal

| Origin idiom | Weapon | Behaviour |
|---|---|---|
| Doom | Double-barrel | No reload, huge spread, locks movement |
| Quake | Rail | Hitscan, 1 s cooldown, tracer visible to all |
| Unreal | Flak | Bouncing shards; alt-fire tightens spread |
| Half-Life | Gauss | Charged penetration, pierces one target |
| Duke | Shrinker | Shrinks hitbox and damage for 4 s |
| L4D | Melee shove | Staggers, no damage, creates space |
| TF2 | Class primaries | One per class, counter-designed |
| **The lambda itself** | Crowbar | Melee, opens crates, the only tool |

## 6 · Story, such as it is

Played entirely straight by characters who do not notice. A research facility
answers a signal from a planet that should not be transmitting; the signal is a
job offer. Each planet's boss is a previous applicant. Nobody explains the
lamps. The plot is a hallucination with objectives — coherent enough to follow,
absurd enough that following it is the joke. Canon lives in `STORY.md` so the
absurdity stays consistent instead of merely random.

## 7 · What is blocked

- **The 3D renderer itself** — nothing in the repo has drawn a 3D frame. This is
  the project's go/no-go (LD-001, PLAT-006).
- **Networking** — `docs/23`: unstarted. Co-op Hive and 4v4 Bastion are gated.
- **Mutable geometry** (Grit) — PLAT-034.
- **Sprite animation tracks** — FR-2 / PLAT-027.

## 8 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, docs, T0DO, mountable stub — **done** |
| M1 | Renderer gate | One textured room, 320×240, 60 fps measured |
| M2 | Actors | Billboard enemy depth-sorted and occluded; walks and dies |
| M3 | Cameras | 1P↔3P in one room, identical hit registration |
| M4 | Combat | 4 weapons, hip/ADS, frag counter, one bot |
| M5 | Vertical slice | Ferrum tour, 3 arenas, deathmatch to 10 vs. 2 bots |
| M6 | Planets | 7 palettes, 7 rules, 5 arenas each |
| M7 | Online | Blocked on networking |

## 9 · Naming & legal flags

- The title contains **three live marks**: `Doom` (id Software), `Tournament`
  (Epic's Unreal Tournament) and `Lambda` (Valve's Half-Life symbol). It is a
  working title for this document; **the shipping title must be cleared and will
  very likely be different** (LD-020).
- Weapons, monsters and characters from the seven referenced games may not be
  reproduced or named. Rules are ideas and are free; expressions — sprites,
  sounds, names, layouts lifted whole — are not.
- Parody is a narrower and more expensive defence than it looks. Design as if it
  will not be available.
- Content tier: **Yellow** (`docs/32`).
