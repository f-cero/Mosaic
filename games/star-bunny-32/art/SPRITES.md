# SPRITES.md â€” sprite inventory for the intro movie

One dove, one jet (two palettes), two characters. Everything else is
particles or palette cycles. Sizes are MVID-authoring pixels (native
320Ã—240); in-game equivalents at 16Ã—16 noted where they apply.

| # | sprite | size | frames | shots | status |
|---|---|---|---|---|---|
| 1 | **dove_sheet** â€” the wipe dove: 60 fps flap cycle, side view Lâ†’R, ~96Ã—96 (â‰ˆ40% of screen height, square) | 96Ã—96 | 4â€“6 loop | 04, 05, 06 | TODO â€” keystone asset |
| 2 | **jet_right** â€” white/gold fighter, final in-game sprite (16Ã—16 in-game; 48Ã—48 for MVID closeups), flight + gentle bank | 48Ã—48 | 6 (flame flicker Ã— bank L/R) | 08, 11 (geometry ref) | TODO |
| 3 | **jet_wrong** â€” same frames, dull crimson/charcoal palette (palette swap, not new art) | 48Ã—48 | 6 + fast-pass frames | 11, 16b wipe, 17 | TODO (palette swap of #2) |
| 4 | **emelia_face** â€” closeup: eye-track (3 poses: hope â†’ twinge â†’ forced-happy), blink 2f, ear-twitch 2f | 120Ã—120 | 7 | 10 | TODO â€” canon: EMELIA.md, must pass checklist |
| 5 | **emelia_run** â€” run cycle, dress hem + veil physics as fixed 2-frame alternates | 48Ã—64 | 6 | 13 | TODO |
| 6 | **emelia_sob** â€” hunched against pod door, shoulders lurch | 96Ã—96 | 4 | 16a | TODO |
| 7 | **emelia_window** â€” face at pod glass, hand slides down | 80Ã—80 | 3 | 15, 15B | TODO |
| 8 | **hamilton_face** â€” eye dart 2f, jaw set 2f, best-smile 1 | 120Ã—120 | 5 | 12, 14, 15 | TODO â€” canon: CAST.md (Norrbottenspets) |
| 9 | **hamilton_run** â€” run cycle matching emelia_run timing | 48Ã—64 | 6 | 13 | TODO |
| 10 | **hamilton_walk** â€” walk to a jet, unhurried, hero shot | 48Ã—64 | 4 | 15C | TODO |
| 11 | **bouquet** â€” tumbling drop + petal burst | 16Ã—16 | 4 + particles | 13 | TODO |
| 12 | **crowd_head** â€” head-turn turn 2f (guest rows) | 16Ã—16 | 2 | 09, 11 | TODO |
| 13 | **pod_ext** â€” escape pod rear: hull static (BG), thruster fire 3f, tumbling rotation 4f | 96Ã—96 | 7 | 15, 15B | TODO |
| 14 | **jets_bay** â€” parked jets: 2 pull-out frames + crew scramble silhouettes 3f | 48Ã—48 / 16Ã—32 | 5 | 15C | TODO |
| 15 | **tears_overlay** â€” viewport glass tears, 2f | 80Ã—80 | 2 | 15 | TODO |
| 16 | **title_rabbit** â€” Emelia silhouette flying (wedding dress), title screen | 48Ã—48 | 2 (subtle) | 18 | TODO |
| â€” | contrail / smoke / vent-atmosphere | 8Ã—8 | 3 + palette cycle | 08, 15C, 16 | particles, engine-side (FR-9) |
| â€” | banner flutter, fire shimmer | â€” | palette cycle | 09, 16 | no sprite â€” FR-5 frame type |

## Rules

1. **Every Emelia render starts from EMELIA.md canon + checklist.** Every
   Hamilton render from CAST.md. The bent ear-tip (Emelia) and the
   golden-brown eye-patch spot (Hamilton) are the identity tells.
2. Jets are ONE geometry, TWO palettes (white/gold vs crimson/charcoal) â€”
   the player must recognise the shape when the wrong one flies off (shot 17).
3. Sprite art is flat-palette pixel art (32-colour global), authored as SVG
   â†’ Edge â†’ PNG, same pipeline as BGs, then reduced to true tile sheets via
   `mosaic convert` for the engine path.
4. Animation timing: doves at real dove flap rate (~6â€“10 Hz wingbeat â†’ one
   loop â‰ˆ 0.15 s at 60 fps â‰ˆ 9 frames; shoot 4â€“6 keys + tweens). Runs at
   ~3 steps/s. Everything loops unless the shot dies with it.

