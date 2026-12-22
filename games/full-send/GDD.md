# Full Send — Game Design Document v0.1

**Logline:** Everything with a throttle, from a shopping trolley with an engine to
a jet that skims a gas giant, and two ways to the top: earn it, or steal it.

**Status:** design draft. No code, no art, no cart. **`Full Send` is a
placeholder working title** — no clearance pass has been done.

---

## 0 · Original brief (verbatim)

> We need a racing game that's everything from go karts to formula A (formula 1
> is probably legally distinct) and even planes and boats and space jet things,
> tracks based on real places with two single player campaigns: zero to hero
> where you start out a scrappy nobody and rise through the ranks, then live fast
> and do coke where you're some kind of criminal and you upgrade your car to do
> better crimes, maybe stealing cars, too.

---

## 1 · What this is

An arcade racing game with **one physics model and five vehicle families**, so
that a kart, a Formula-class single-seater, a powerboat, a prop plane and a
space jet all feel like the same world at different speeds — and a single
campaign structure that runs twice, from opposite ends of the law.

The "everything" is not a mode list. It is a **discipline ladder**: each vehicle
family has its own grip, mass, downforce and failure mode, and the tracks are
built to teach the transition. Karts teach drift. Formula-class teaches braking
points. Boats teach surface read. Planes teach energy management. Space jets
teach that none of the above matter once there is no ground.

## 2 · Platform reality

| Constraint | Value | Consequence |
|---|---|---|
| Affine BG | `AFFINE` / `AFFINE2` modes | The ground is a perspective-warped tile plane — the SNES Mode 7 trick, and the engine has it |
| Resolution | **320×240 native**, `qfa=0` like every cart; half-res is a player option | Horizon at 1/3 height; chunky pixels come from art, and the budget goes to draw distance |
| Sprites | 128 OAM, up to 16 affine matrices | 7 opponents + scenery + HUD fits; **shared affine matrices are the constraint** |
| Entities | 64 | 8 racers, 40 trackside props, 8 effects |
| Audio | MIDI only, no PCM | Engine note is a synth instrument with pitch/rate tied to RPM — this is the good version of no-PCM |
| Cart | ≤ 4 MB | 32 tracks × ~80 KB tiles/layout = tight but feasible |

**This is the game the pseudo-3D stack was built for** — not the game QFA was
meant for, which was the earlier framing and the wrong one: no cart ships
`qfa=1` (`QUALITY.md` Rule 1). The chunky look is *art direction* at 320×240 —
big tiles, few colours, hard contrast — and the frame budget goes to draw
distance and opponents rather than per-pixel detail. A player on a slower clone
may switch half-res on in the options menu; that is their device, their call.

**The pseudo-3D stack, and where the polygons go:**

1. **Affine ground plane.** Per-scanline affine tile rows — the SNES Mode 7
   trick — carry the road, verges and terrain. This is the engine's real
   primitive and the reason the game is possible at all.
2. **Billboard sprites for everything that moves.** Cars, boats, planes, signs
   and spectators are billboards pre-rendered at a small set of angles
   (8–16), scaled by depth, sorted back-to-front.
3. **SVG as the art source.** A car body is drawn once as SVG, rasterised to
   every needed angle and palette. A new livery is a file, not a redraw
   (`FR-3` / PLAT-029).
4. **Polygons are reserved** for things billboards cannot fake — the road's own
   geometry, tunnels, and the space-jet sections where the horizon is a ring.

The risk here is not rendering; it is physics feel, content volume, and whether
16 affine matrices survive seven opponents.

## 3 · The two campaigns

Both campaigns share the vehicle ladder and the track set. They differ in
**what the player owns and what winning means.**

### Campaign A — Zero to Hero

You are nobody. A borrowed kart, a rented garage, a championship you are not
qualified for.

- Progression: licence tiers (Kart → Touring → Formula-class → Aerial → Orbital).
- Economy: prize money minus repair and entry fees. You can go **bankrupt**,
  which is a soft fail — you drop a tier and race your way back.
- Upgrades: bought, conservative, reversible. Tyres, gearing, downforce.
- Tone: earnest sports story. Rival who is better than you and knows it.

### Campaign B — Live Fast and Do Coke

*(Campaign title kept verbatim from the brief. See §7 — it is a working title and
carries a real brand-collision problem.)*

You are a criminal with a fast car and worse friends. The racing is the cover.

- Progression: **heat**, not licences. Every crime raises it; heat changes which
  routes are open and who is chasing.
- Economy: the car is the business. Upgrades are improvised — a stolen gearbox, a
  welded roll cage, nitrous that is definitely not safe.
- **Crime events** as race variants: a delivery run where the clock is the
  police, a theft where you must reach the car and leave in it, a chase where
  finishing second is still surviving.
- Tone: neon, night, no redemption arc. The brief's own register.

**Why two campaigns and not one with a morality slider:** they invert the same
systems. Campaign A spends money to go faster; Campaign B spends safety to go
faster. Same tracks, opposite pressures. That is a real reason to play both.

## 4 · Vehicles

| Family | Grip model | Failure mode | Campaign A tier | Campaign B tier |
|---|---|---|---|---|
| Kart | High, twitchy, forgiving | Spin-out | 1 | 1 |
| Touring car | Medium, weight transfer | Understeer into barrier | 2 | 2 |
| Formula-class | Very high downforce, low at low speed | Lift-off oversteer | 3 | 3 (stolen) |
| Powerboat | Surface-dependent, planing | Porpoising, hull slap | 4 | 3 |
| Prop plane | Energy, not grip | Stall | 4 | 4 |
| Space jet | Thrust vectoring, no ground | Overheat, no brakes | 5 | 5 |

## 5 · Tracks and the "real places" problem

Tracks are **built from real geography**, not licensed circuits: a coastal road
that is recognisably the Amalfi coast, a night loop through a rebuilt Shinjuku,
a salt flat, a fjord, a canyon, a ring station. Real *places* are not owned;
real *circuits* and their names are — and championship series are the most
aggressively protected marks in sport.

| Approach | Status |
|---|---|
| Real city/landscape as inspiration, fictional track name | **Chosen** |
| Real circuit layout, fictional name | Avoid — layout is a licensable asset |
| Real circuit name and layout | Not without a licence |

32 tracks at ship, 4 of them multi-surface (a lap that runs road → water →
air in one vehicle swap, the campaign's set-piece).

## 6 · What is blocked

- **Affine ground layer** exists in spec; no game has used it. Verify fill rate
  and per-line scroll precision before authoring 32 tracks.
- **Shared affine matrices** — 16 total for all sprites. Opponent cars scaled by
  depth will exhaust this. Needs either a per-sprite scale path or a group-scale
  approximation (new feature).
- **Save memory** — campaign progress, garage, heat level (unimplemented).
- **Networking** for online races; lower risk than the shooters (10 Hz state,
  no hit adjudication), but still gated on `docs/23`.
- **Vehicle physics** — no physics beyond the VM's arithmetic. The model is
  authored in bytecode; frame budget must be measured early.

## 7 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, this doc, FEATURE-REQUESTS, mountable empty cart |
| M1 | Mode 7 road | Affine plane, horizon, one car sprite, 60 fps, measured fill rate |
| M2 | Feel | Drift, grip, collision, engine note tied to RPM — one kart, one track |
| M3 | Ladder | Kart + Formula-class on the same track, distinct feel |
| M4 | Vertical slice | 4 tracks, 3 vehicles, Campaign A act 1 |
| M5 | Campaign B | Heat system, 3 crime variants, car theft event |
| M6 | Content | 32 tracks, 6 families, both campaigns |

## 8 · Open questions

1. **Split-screen?** Two viewports at 160×120 each is possible; two affine planes
   is not obviously affordable. Probably no split-screen — link or online instead.
2. **How criminal is Campaign B allowed to be?** The brief's register is explicit.
   Platform storefronts have content policies; a ratings pass (M) is likely.
3. **Does the vehicle swap mid-race work?** It is the best idea in the doc and
   the most expensive to build. Prototype at M3 or cut it.

## 9 · Naming & legal flags

- **`Full Send`** is a placeholder; it is slang, widely used, and weak as a mark.
- **`Live Fast and Do Coke`** — the campaign title is retained from the brief but
  flagged: "coke" is one of the most actively enforced brands in the world and a
  title pairing it with "do" invites a trade-dress complaint. Recommend a
  different campaign title at ship, keeping the brief's meaning. This is a
  naming question, not a design question — the campaign itself is unaffected.
- **Formula 1** is a licensed mark of Formula One Licensing BV, and the FIA
  championship is among the most protected properties in sport. The brief's own
  instinct is right: use **"Formula-class"** or **"Formula A"** as a generic
  descriptor, never "F1", never the logo, never a real team or driver.
- Real vehicle manufacturers: cars must be fictionalised. A recognisable real car
  is both a trademark and a design-rights problem, and "stealing" one in a
  Campaign B event sharpens it.
