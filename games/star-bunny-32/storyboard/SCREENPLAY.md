# Screenplay — Star Bunny 32 intro movie

Source: the director's original pitch, verbatim beats expanded to shots.
Format: MVID, native 320×240, **60 fps**, 4bpp target.
For each shot: ELEMENTS, then STATIC BG vs MOVING. The static BG is authored
once as flat-palette SVG layers and becomes the shot's source map; only the
MOVING column ever touches the patch/pan/sprite budget (BUG-3 discipline:
8 px motion steps, sprite tracks for actors, PAN for camera, palette cycles
for shimmer).

SFX note: all flap/roar/scream cues are SMF (midicore) events — noise-burst
percussion and timbral instruments. No PCM exists on the platform.

---

## SHOT 01 — SEVEN ARMS IDENT (done)
Elements: 7 instanced arms (one arm SVG, 7× at 51.43°), black void, studio
text below.
- STATIC BG: starless black + text block.
- MOVING: arm sweep (folded → bicep flex), eased; instances via SVG <use>.
Status: built (`X:\tmp\arms`), 61 KB @12fps. Re-encode at 60 fps on the
tile-art pass.

## SHOT 02 — BURNING WORLD IDENT (done)
Elements: night Earth, city lights, fires bloom, smoke blanket, land
crystallizes RED, production text.
- STATIC BG: starfield, ocean disc, limb ring.
- MOVING: light drift (8 px steps), fire flare (palette shift), smoke
  ellipses (stepped), land color swap (palette diff), text fade.
Status: built (`X:\tmp\burn`), 280 KB. Same re-encode caveat.

## SHOT 03 — FADE TO BLACK
Elements: nothing. 12 frames of black at 60 fps (hold). Free (PAN).
- STATIC BG: black. MOVING: none.

## SHOT 04 — DOVE WIPE START
Elements: ONE dove, ~40% of screen height, roughly square footprint, flying
in the wipe direction (L→R). Black otherwise.
- STATIC BG: black.
- MOVING: one dove sprite, 60 fps flap cycle (4–6 sprite frames cycled),
  translating across. **The dove sheet is authored ONCE and reused for
  every shot in the wipe.**

## SHOT 05 — DOVE WALL (the wipe)
Elements: doves stacked from the top edge downward, each instance offset in
X, Y and animation-phase until no black remains; sliver of blue sky appears
bottom-right at the very end.
- STATIC BG: black → sky sliver.
- MOVING: N dove instances (phases offset so the wave reads as a wave), a
  few new instances per frame following the top-down fill order. All sprites
  from the one sheet. No tiles re-rendered.
- Sound: dense layered flapping (SMF noise percussion, phase-offset).

## SHOT 06 — SKY REVEAL
Elements: doves exit to frame edges; wide blue sky; green curve of the drum
habitat hinted at both edges.
- STATIC BG: full sky + drum curve layers (authored once; this is the
  master BG for shots 06–08).
- MOVING: dove instances exiting outward (sprites); nothing else.

## SHOT 07 — COLONY VISTA
Elements: wide axis view down the Calliopea drum — terraced city districts,
parkland ribbon, sun strip down the axis, haze.
- STATIC BG: the vista itself (large map, authored at 512+ px wide).
- MOVING: camera PAN down-axis only (16 B/frame); a few clouds as sprites
  at parallax. Music fades in.

## SHOT 08 — CEREMONIAL FLYOVER
Elements: four-ship diamond of white/gold jets, low and close, contrail
ribbons, banking gently toward the camera.
- STATIC BG: reuse shot 07's vista, panned to the flyover altitude.
- MOVING: jet sprites (one jet sheet, 4 instances, phase offsets), contrail
  particles. Jet roar (SMF). **Jets must read WHITE/GOLD — these are the
  RIGHT colors; the wrong-color reprise is shot 09.**

## SHOT 09 — THE WEDDING CROWD
Elements: low angle from behind seated guests, flower arch, banners,
distant jets tiny in the blue drum sky.
- STATIC BG: crowd + arch + bunting (authored once).
- MOVING: banner flutter (palette cycle), distant jet crawl (sprites),
  head turns (2-frame guest sprites). Music only.

## SHOT 10 — EMELIA, FORCED SMILE
Elements: Emelia close-up — white bunny girl, layered pink hair past her
shoulders, ears over a veil, bouquet clutched, wedding dress. A tiny hint of
disappointment behind the smile.
- STATIC BG: blurred crowd bokeh layers (2 BG layers, MS_MODE_RICH).
- MOVING: micro-animation only — ear twitch (2 frames), blink (2 frames),
  the smile NOT changing. **Emelia art must come from the canonical prompt
  (EMELIA.md). This is her establishing shot; every later Emelia render
  references it.**

## SHOT 11 — WRONG COLORS
Elements: second squadron crosses the frame — SAME formation geometry as
shot 08, but the jets are the WRONG colors (dull crimson/charcoal), wrong
velocities, wrong trajectories.
- STATIC BG: crowd + arch (reuse shot 09 exactly — same camera).
- MOVING: wrong-color jet sprites crossing too fast for ceremony; crowd
  heads turning (sprites). Music stutters/stops. **The wrongness sells the
  false flag: identical flight lines, hostile palette.**

## SHOT 12 — HAMILTON'S FACE CRACKS
Elements: Lt. Col. John Derrick Hamilton close-up — chiseled, O-6 dress
uniform, eyes tracking the squadron, the exact moment he knows.
- STATIC BG: ceremony bokeh (reuse shot 10's BG).
- MOVING: eye dart (2 frames), jaw set (2 frames). No music; a single low
  SMF drone.

## SHOT 13 — THE RUN / THE POD
Elements: Hamilton rushing Emelia through the colonnade into an escape pod;
her dress hem in frame, bouquet dropping.
- STATIC BG: colonnade corridor (authored once).
- MOVING: two running figure sprites (multi-frame run cycle), bouquet
  falling (rotating sprite, palette cycle), camera PAN following.
- Sound: music gone; footsteps + breath (SMF percussion + noise).

## SHOT 14 — THE KISS
Elements: pod hatch; the kiss; hatch closing between them.
- STATIC BG: pod interior frame around the hatch window.
- MOVING: hatch closing (2–3 frames), two-figure silhouette (held), her
  hands on the glass (2-frame press).
- Sound: one sustained SMF string swell, cut with the seal.

## SHOT 15 — SEPARATION
Elements: exterior — escape pod tumbling away; through her viewport the
wedding site, the crowd, her future, shrinking; Calliopea receding.
- STATIC BG: starfield; Calliopea exterior rendered large (authored once at
  2× and panned for the shrink).
- MOVING: pod rotation (4-frame sprite cycle), Calliopea receding (PAN +
  brightness ramp down = cheap scale illusion), tears (2-frame overlay on
  the viewport glass).

## SHOT 16 — THE UNWRAPPING
Elements: shockwave rocks the pod; through her eyes the colony's habitat
drum STRUCTURALLY UNWRAPS — the drum seam splits, panels peel outward in
spiral, atmosphere venting as a scream of debris and light.
- STATIC BG: starfield (reuse); Calliopea at full frame.
- MOVING: THE money shot. The unwrap is a **pre-authored panel-peel
  sequence**: 8–12 peel keyframes of the drum shell as separate tile layers
  peeling along the seam (stepped 8 px, rotated via affine matrices), vent
  atmosphere as particles, brightness pumping. This is the shot the encoder
  budget exists for — expect INTRA churn; hold elsewhere to pay for here.
- Sound: the blood-curdling scream (SMF: high-register voice-like lead over
  white-noise bed) in what is no longer vacuum.

## SHOT 17 — THE LONE FIGHTER
Elements: she looks again — a single fighter, the WRONG color, peels away
and flies off into space. Small. Fast. Impersonal.
- STATIC BG: starfield; the unwrapped colony still ahead.
- MOVING: one fighter sprite on an exit vector (contrail optional), 12–16
  frames then gone.
- Sound: engine whine rising, then nothing.

## SHOT 18 — TITLE
Elements: black; "STAR BUNNY 32" fades in; hold; (game begins).
- STATIC BG: black.
- MOVING: text fade + star drift (PAN). Music: main theme, first phrase.

---

## Production order (dependency-driven)

1. **DOVE SHEET** (shots 04–06): one dove, 4–6 flap frames, 60 fps cycle.
2. **SKY/DRUM master BG** (shots 06–09): one layered SVG, reused.
3. **EMELIA canonical sheet** (shots 10, 13–15): EMELIA.md prompt.
4. Shots 04–06 (wipe) — cheapest wow, proves the sprite-track pipeline.
5. Shots 07–09 (vista/flyover/crowd) — reuses the master BG.
6. Shots 10–14 (Emelia/Hamilton/pod) — character beats.
7. Shots 15–17 (separation/unwrap/lone fighter) — the gut punch.
8. Shot 18 (title) — trivial once SMF theme exists.
