# SPRITES.md — sprite inventory for the intro movie

One dove, one jet (two palettes), two characters. Everything else is
particles or palette cycles. Sizes are MVID-authoring pixels (native
320×240); in-game equivalents at 16×16 noted where they apply.

| # | sprite | size | frames | shots | status |
|---|---|---|---|---|---|
| 1 | **dove_sheet** — the wipe dove: 60 fps flap cycle, side view L→R, ~96×96 (≈40% of screen height, square) | 96×96 | 4–6 loop | 04, 05, 06 | TODO — keystone asset |
| 2 | **jet_right** — white/gold fighter, final in-game sprite (16×16 in-game; 48×48 for MVID closeups), flight + gentle bank | 48×48 | 6 (flame flicker × bank L/R) | 08, 11 (geometry ref) | TODO |
| 3 | **jet_wrong** — same frames, dull crimson/charcoal palette (palette swap, not new art) | 48×48 | 6 + fast-pass frames | 11, 16b wipe, 17 | TODO (palette swap of #2) |
| 4 | **emelia_face** — closeup: eye-track (3 poses: hope → twinge → forced-happy), blink 2f, ear-twitch 2f | 120×120 | 7 | 10 | TODO — canon: EMELIA.md, must pass checklist |
| 5 | **emelia_run** — run cycle, dress hem + veil physics as fixed 2-frame alternates | 48×64 | 6 | 13 | TODO |
| 6 | **emelia_sob** — hunched against pod door, shoulders lurch | 96×96 | 4 | 16a | TODO |
| 7 | **emelia_window** — face at pod glass, hand slides down | 80×80 | 3 | 15, 15B | TODO |
| 8 | **hamilton_face** — eye dart 2f, jaw set 2f, best-smile 1 | 120×120 | 5 | 12, 14, 15 | TODO — canon: CAST.md (Norrbottenspets) |
| 9 | **hamilton_run** — run cycle matching emelia_run timing | 48×64 | 6 | 13 | TODO |
| 10 | **hamilton_walk** — walk to a jet, unhurried, hero shot | 48×64 | 4 | 15C | TODO |
| 11 | **bouquet** — tumbling drop + petal burst | 16×16 | 4 + particles | 13 | TODO |
| 12 | **crowd_head** — head-turn turn 2f (guest rows) | 16×16 | 2 | 09, 11 | TODO |
| 13 | **pod_ext** — escape pod rear: hull static (BG), thruster fire 3f, tumbling rotation 4f | 96×96 | 7 | 15, 15B | TODO |
| 14 | **jets_bay** — parked jets: 2 pull-out frames + crew scramble silhouettes 3f | 48×48 / 16×32 | 5 | 15C | TODO |
| 15 | **tears_overlay** — viewport glass tears, 2f | 80×80 | 2 | 15 | TODO |
| 16 | **title_rabbit** — Emelia silhouette flying (wedding dress), title screen | 48×48 | 2 (subtle) | 18 | TODO |
| — | contrail / smoke / vent-atmosphere | 8×8 | 3 + palette cycle | 08, 15C, 16 | particles, engine-side (FR-9) |
| — | banner flutter, fire shimmer | — | palette cycle | 09, 16 | no sprite — FR-5 frame type |

## Rules

1. **Every Emelia render starts from EMELIA.md canon + checklist.** Every
   Hamilton render from CAST.md. The bent ear-tip (Emelia) and the
   golden-brown eye-patch spot (Hamilton) are the identity tells.
2. Jets are ONE geometry, TWO palettes (white/gold vs crimson/charcoal) —
   the player must recognise the shape when the wrong one flies off (shot 17).
3. Sprite art is flat-palette pixel art (32-colour global), authored as SVG
   → Edge → PNG, same pipeline as BGs, then reduced to true tile sheets via
   `mosaic convert` for the engine path.
4. Animation timing: doves at real dove flap rate (~6–10 Hz wingbeat → one
   loop ≈ 0.15 s at 60 fps ≈ 9 frames; shoot 4–6 keys + tweens). Runs at
   ~3 steps/s. Everything loops unless the shot dies with it.
