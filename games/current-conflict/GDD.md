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

A **first- and third-person tactical squad shooter**. (v0.1 specified top-down;
that is superseded — both shooters in this batch are 1P and 3P, and the top-down
M1 seed is retained only as a movement sandbox. See `CC-000`.)

Both cameras, switchable at any time, with **identical hit registration**. See
`docs/33` for the aiming scheme: encoder = fast turn, gyro = fine aim, hip and
aimed modes.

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
| Display | **320×240 native**, 128 sprites | 76,800 px/frame in 3D; QFA only with a measured justification (`QUALITY.md`) |
| Camera | 1P and 3P | 3P needs camera pull-in on walls; 1P needs near-plane clip |
| Entities | 64 | 4 operators + 12 hostiles + 8 vehicles + effects = the ceiling |
| Audio | MIDI only, no PCM | Gunfire is synthesised; no recorded report, no voice acting |
| Cart | ≤ 4 MB | 12 campaign maps + 8 multi maps + tiles fits, with discipline |
| Radio | **Wi-Fi + BLE (ESP32-S3)** | The match transport. LoRa exists on the board but is **not used by this game** |
| Program | 256 KB bytecode | AI is behaviour tables, not pathfinding search |

**LoRa is not part of this game.** v0.1 proposed a "Field Relay" mode carrying
squad orders over the SX1262. That was shoehorning a niche transport into a
project that does not need it: the shooter runs over Wi-Fi, and a design should
not add a radio because the hardware has one. LoRa is assigned to no game in
this batch (PLAT-040) and comes back only if some game can name a mode that
genuinely requires long-range, low-rate, infrastructure-free traffic.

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
| **Encoder 1** | **Fast turning** — coarse yaw, rate-based | Fast turning |
| **Gyroscope** | **Fine aim** — small corrections, delta-based | Fine aim |
| **Encoder 2** | **Squad command wheel** — move, hold, breach, regroup | Weapon selector in buy phase |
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
- **No match transport exists.** `docs/23` records that neither topology has
  running code; Wi-Fi is a platform feature, not a shipped netcode.

## 7 · Modes

1. **Campaign** — 12 missions, linear, persistent squad wounds. Ships offline.
2. **Skirmish** — campaign maps vs. bots, no network. The test bed.
3. **Competitive 4v4** — requires Topology A. Gated on networking.
4. ~~Field Relay (LoRa)~~ — **withdrawn**, see §2.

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
