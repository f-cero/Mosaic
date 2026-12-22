# Current Conflict — Game Design Document v0.1

**Logline:** A squad of four, a rifle that kills in one hit, and no respawn.

**Status:** design draft. No code, no art, no cart. Working title from the brief.

---

## 0 · Original brief (verbatim)

> We need two shooter games, a realistic military campaign single player with
> online multiplayer called Current Conflict which is every socom, call of duty,
> battlefield, and counter-strike mixed together

---

## 1 · What this is

A **top-down tactical squad shooter** — not a first-person one. That is a
platform decision, not a taste decision, and it is stated first because it
determines everything below.

Mosaic renders 320×240 RGB565 with two tile layers, 128 OAM entries, 64
entities and no heap on the frame path. A 3D first-person view at that budget
produces something that reads as a 1996 shareware demo, and the "realistic"
premise dies on contact. A top-down view at the same budget produces something
that reads as *intentional*: SOCOM's tactical clarity, Counter-Strike's
round economy, Battlefield's map scale as a scrolling tile field, Call of Duty's
set-piece pacing — all of which are camera-agnostic.

The four influences are taken as systems, one each:

| Source | System taken | Where it lives |
|---|---|---|
| **SOCOM** | Squad command, one life, mission planning before contact | Command wheel, no respawn, briefing screen |
| **Counter-Strike** | Round economy, buy phase, bomb/defuse objective, weapon feel | Competitive mode only |
| **Battlefield** | Vehicles, large maps, class roles, capture points | Op mode, 4 map regions |
| **Call of Duty** | Scripted set-pieces, checkpoint pacing, cinematic breach | Campaign missions |

## 2 · Platform reality

| Constraint | Value | Consequence for this game |
|---|---|---|
| Display | 320×240, 2 BG layers, 128 sprites | Viewport ≈ 20×15 tiles at 16 px; a "large map" is 4×4 screens |
| Entities | 64 | 4 operators + 12 hostiles + 8 vehicles + effects = the ceiling |
| Audio | MIDI only, no PCM | Gunfire is synthesised; no recorded report, no voice acting |
| Cart | ≤ 4 MB | 12 campaign maps + 8 multi maps + tiles fits, with discipline |
| Radios | **Wi-Fi + BLE (ESP32-S3); LoRa SX1262 22 dBm 868/915 MHz** | Wi-Fi = match server. LoRa = off-grid, long-range, low-rate |
| Program | 256 KB bytecode | AI is behaviour tables, not pathfinding search |

**Radios are two different features and must not be conflated.** Wi-Fi carries
Topology A (authoritative hub) matches. LoRa carries ~kilometre-range,
low-bitrate, infrastructure-free traffic: squad text orders, mission state,
and "field relay" play between two handhelds with no router in sight. A shooter
cannot run its tick over LoRa; a shooter *can* run its **orders** over LoRa. That
distinction is the most interesting thing this platform offers the genre, and §7
keeps it as a research mode rather than shipping it unproven.

## 3 · Core loop

**Campaign (single player).** Briefing → loadout (weapon, 2 attachments,
sidearm, 2 squad orders) → infiltration (silent, patrol routes, sight cones) →
contact (one-shot lethality both ways) → objective (breach, extract, or hold) →
debrief (squad wounds persist, ammo resupply is limited).

Death is a mission restart from the last checkpoint, and checkpoints are **one
per mission**. This is the SOCOM inheritance and it is the whole tension
structure: the game is not hard because enemies are bullet sponges, it is hard
because a mistake costs eight minutes.

**Competitive (online, 4v4).** Round-based, one life, buy phase with a round
economy. Two objective families at ship: **device** (plant/defuse — the CS
inheritance) and **push** (sequential capture — the BF inheritance). Best of 9.

## 4 · Controls, mapped to the real pad

The console has a d-pad, four face buttons, two shoulders, start/select, and
**two rotary encoders**. Encoders are the design opportunity: they give analog
selection without an analog stick.

| Input | Campaign | Competitive |
|---|---|---|
| D-pad | Move (8-way; hold to walk silently) | Move |
| A | Fire | Fire |
| B | Crouch / go prone (hold) | Crouch |
| X | Reload | Reload |
| Y | Interact / plant / pick up | Interact |
| L shoulder | Aim mode (slower move, longer sight cone) | Same |
| R shoulder | Grenade (tap) / cycle type (hold) | Same |
| **Encoder 1** | **Squad command wheel** — move, hold, breach, regroup | *(disabled)* |
| **Encoder 2** | **Stance/lean + fire mode** | Weapon selector in buy phase |
| Start | Map / objectives | Scoreboard |
| Select | Pause | Buy phase |

The squad wheel is the game's signature. It is a radial of 8 orders, selected by
rotating and confirmed by pressing the encoder — simultaneous with movement,
which is why it is on an encoder and not a menu.

## 5 · Content budget

| Item | Count | Note |
|---|---|---|
| Campaign missions | 12 | 6-10 min each, one checkpoint each |
| Multiplayer maps | 8 | 4 device, 4 push; 2 re-used campaign maps |
| Weapons | 10 primaries, 3 sidearms, 4 grenades | Distinct recoil/penetration profiles, not stat clones |
| Vehicles | 4 | Jeep, APC, helicopter (affine sprite), river boat |
| Classes | 4 | Rifleman, Breacher, Marksman, Support |
| Tiles | 2 sheets, 4 palettes | Desert, urban, forest, night — palette swap, not new art |
| Music | 6 MIDI cues | Menu, 4 map moods, debrief |

## 6 · What is blocked

- **Networking.** `docs/23` is explicit: no code implements Topology A or B, and
  networking is its own unscheduled project. Competitive multiplayer — the
  second half of the brief — cannot start before that. The campaign can.
- **FR-2 (sprite track).** Operators need prone/crouch/aim poses and hit
  reactions. Without animation tracks the game ships as sliding tokens.
- **Line-of-sight** needs per-tile occlusion queries against a vision cone; the
  engine has no such primitive. New engine feature (see FEATURE-REQUESTS).
- **Save memory** for campaign progress and squad state (unimplemented per
  `docs/07`).
- **LoRa firmware** does not exist. `docs/28` wires the SX1262 to the P4's SPI
  with its own chip select; nothing drives it.

## 7 · Modes

1. **Campaign** — 12 missions, linear, persistent squad wounds. Ships offline.
2. **Skirmish** — campaign maps vs. bots, no network. The test bed.
3. **Competitive 4v4** — requires Topology A. Gated on networking.
4. **Field Relay (research)** — two consoles, no router: LoRa carries squad
   orders and mission state at long range while Wi-Fi is off. Not a shooter
   tick; an off-grid command layer. Prototype only after the campaign ships.

## 8 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, this doc, FEATURE-REQUESTS, mountable empty cart |
| M1 | Movement & fire | One room, 8-way move, aim cone, one-shot hit resolution, 60 fps |
| M2 | Vision & AI | Tile occlusion, patrol/idle/alert states, 12 hostiles at 60 fps |
| M3 | Vertical slice | Campaign mission 1 end-to-end: briefing → infiltration → breach → extract |
| M4 | Squad | Command wheel, 3 AI squadmates that obey and fail plausibly |
| M5 | Campaign | 12 missions |
| M6 | Competitive | Blocked on networking; then 4v4 device mode |

## 9 · Open questions

1. **Is one checkpoint per mission actually shippable?** It is the correct
   tension and it is hostile to a handheld that sleeps. Proposal: suspend-safe
   checkpoint that survives a power-off, which requires save memory.
2. **Does "realistic" survive a 16 px tile?** Suppression, bleed-out and ammo
   scarcity are the realistic levers available. Gore and photoreal ballistics
   are not. Lean on the former.
3. **Rating.** Realistic military violence with human targets is an M-rated
   design under ESRB/PEGI conventions. That is a decision to take deliberately,
   not a detail — it affects storefronts and age gates.

## 10 · Naming & legal flags

- `Current Conflict` reads as a generic phrase; expect it to be weak as a mark.
  Clearance belongs with the batch (see `docs/31-brand.md` for the method).
- The brief names SOCOM, Call of Duty, Battlefield and Counter-Strike. All are
  others' marks; none may appear in the product, its cart name, or marketing.
  Weapon names that are real trademarks (e.g. manufacturer designations) must
  be replaced with fictional designations — a real gun's name is often a live
  mark and always a licensing question.
- Real militaries and real conflicts: the campaign must be fictional. Using a
  real ongoing conflict as setting is a reputational and, in some markets, a
  legal problem. Fictional belligerents, fictional geography.
