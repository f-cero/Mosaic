# Star Bunny 32 — Game Design Document v0.1

Seven Arms Animation Studio · Burning World Productions presents
Target platform: Mosaic (240×180 → 320×240, 60 fps, cart ≤ 4 MB)

> Parody in the form of a blatant StarFox ripoff — fully unique story, cast,
> universe, navigation, and "enhanced yet even less impressive" gameplay.
> Year 2513. Space is colonized. Furries. Most planetary Lagrange points have
> colonies; most earned independence, not all have it yet (Gundam-flavored
> politics).

## 1. Intro movie (the pitch)

1. **Seven Arms Animation Studio** — seven folded arms unfurl and flex in a
   flower/triskelion formation (seven arms, not three). Text fades in below.
2. **Burning World Productions** — night view of Earth's city lights against
   stars; the lights resolve into fires, smoke covers most of the world,
   crystallizing into a stylized RED (not green) silhouette of Earth's
   landmasses as a globe. Below: "Burning World Productions presents:".
3. **Calliopea** — the black is swept away by a flock of doves revealing blue
   sky inside the drum of the Martian L2 colony Calliopea. A tight jet
   formation performs a ceremonial flyover; traditional wedding music plays.
4. **Emelia** — action lines; camera reveals our lead: Emelia (bunny/Earhart
   pun, fully intended), white bunny girl, layered pink hair just past her
   shoulders, ears poking over a veil, clutching a bouquet. Stunning yet
   elegant wedding dress. She surveys the crowd with a forced smile and a
   tiny hint of disappointment on the happiest day of her life: she is 19,
   marrying an O-6 space fighter pilot in a peacetime colony, two good
   families, incredible turnout.
5. **The wrong colors** — another squadron flies over. Wrong colors. Wrong
   velocities. Wrong trajectories. Lt. Col. John Derrick Hamilton's chiseled
   face cracks. Cut: he rushes Emelia into an escape pod. He can't come — he
   has a duty. A kiss. She watches the wedding, her future, and the colony
   itself shrink through teary eyes.
6. **The unwrapping** — a shockwave rocks the pod; she wipes her eyes to see
   a colony housing tens of millions slowly UNWRAP itself from critical
   structural damage. A blood-curdling scream in the no-longer-vacuum of
   space. A lone fighter — the wrong color — flies off into space.
7. **Title: STAR BUNNY 32** — the game begins with Emelia alone in the
   entire world, holding a divinely ordained purchase of revenge she needs
   to sate.

## 2. Story & cast

- **Emelia** — 19, white bunny girl, pink layered hair, spoiled/bratty,
  naive, grieving. Her personality is a gameplay mechanic (see §5).
- **Lt. Col. John Derrick Hamilton** — O-6 space fighter pilot, the groom.
  Presumed dead / MIA after Calliopea. Duty over love.
- **The sister** — Emelia's only living relative: the family's black sheep,
  an all-black bunny girl, punk rock / heavy metal free spirit, always stuck
  her neck out for Emelia. **Mid-game reveal that triggers the third act.**
- **The false flag** — the attacker's colors point somewhere convenient.
  They don't make themselves obvious. Emelia has no affiliations and no
  knowledge of the political landscape: just a rough heading and a set of
  ship colors to follow.

## 3. World

- Colonies at most planetary Lagrange points; independence is earned, not
  given; some never made it.
- Emelia starts in a very basic fighter that can barely put up a fight.
- Navigation: multi-route map (StarFox style) but **the objective is not
  clear** — where she goes, who she talks to, who she befriends or angers
  determines her upgrades, maps, arsenals, support, and intel.

## 4. Endings (multiple)

| Ending | Trigger shape |
|---|---|
| **Justice** | Find and punish the *real* responsible party |
| **Patsy** | Find and slaughter the *apparently* responsible party |
| **"Peaceful"** | Go berserk until everyone who challenges you surrenders and joins in a treaty |
| **Warlord** | Become a tyrant and conquer the entirety of space |

## 5. Character-as-progress system

- Early-game alliances are **impossible** because of her attitude and flawed
  personality; some intel won't land because of her naiveté.
- Arc: face her bratty/spoiled behavior, her inner demons — accepting the
  tragedy and survivor guilt, letting go of the life she thought was promised.
- Progression gates are conversational/behavioral, not just firepower.

## 6. Mosaic technical mapping

Platform limits (ms_limits.h): 320×240 (QFA 160×120), 2 BG layers + 2 affine
layers, 128 sprites (8–64 px), 1024 tiles, 256 palette entries, 64 entities,
16 MIDI voices, cart ≤ 4 MB (128 KB banks, program ≤ 256 KB).

| Need | Mosaic answer |
|---|---|
| Intro cinematics | FMV envelope (docs/10-fmv.md) + audio ingest (docs/11) — pre-rendered frames + music, or in-engine cutscene entities |
| Wedding music / score | midicore SMF, 16 voices — ceremony piece, action themes per route |
| Dogfights | entity system + sprites; 64-entity cap budgets squadrons (keep formations ≤ ~20 live actors) |
| Star-Map routing | map screen as game state + BG tiles; routes as graph edges |
| Colony unwrap shot | FMV pre-render (too big for in-engine) |
| Doves sweep / studio idents | FMV or in-engine pans on affine layers |
| Dialogue / attitude flags | VM globals (256) — reputation, naiveté, knowledge flags gate scenes & intel |
| 4 endings | VM globals + final-route branch on the map graph |

Cart budget: 4 MB total. FMV is the budget hog — decide early how many
seconds of pre-rendered intro we can afford vs. in-engine cutscene.

## 7. Resolved decisions (2026-12-07)

1. **No FMV.** All cinematics are tile-based MVID (docs/10-fmv.md): still
   shots with movement expressed as PPU features — layered BGs, parallax
   scrolls, affine transforms, palette shifts. Art authored as layered SVG,
   one clip at a time. Composer gaps are catalogued in
   `FEATURE-REQUESTS.md` (FR-1…FR-8).
2. **Free flight, no rails.** Clear objective heading/distance HUD. 2D SVG +
   sprite rendering, Metal Slug / Contra visual class — "more active
   fighters than SNES, ~N64 action density, but 2D". Target 60 fps with
   particles and chunky explosions. We are our own category. Combat-pitfall
   designs owned by the director (user). Engine asks: FR-9, FR-10.
3. **Map scale: the whole well.** Colonies for the inner planets + their
   Lagrange points, plus Jupiter and Saturn Lagrange points (nobody
   colonizes a gas giant). The map screen will need its own UI budget.
4. **Hamilton dies.** Sequel fuel: a long-lost half-brother bastard nobody
   in game one knows about.
5. **16×16 sprites** as the working target; push the hardware and find the
   clever tricks (rotation atlases, shared frames, palette cycling) —
   benchmark before committing (FR-10).

> Launch title. Flagship. Punch the player in the gut, rip out the heart,
> then pull them so deep into the world they look up five hours later and
> realize this entire game would fit in another game's save file.
