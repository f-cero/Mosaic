# Storyboard v2 — Intro movie, all 18 shots

Drafts by image model. All vision-verified against intent; flaws flagged
inline. **Known quirk:** `gsk img` sometimes emits JPEG bytes regardless of
extension — every file here is normalized to a true PNG via
`magick identify` + re-encode. Verify with `magick identify` before use.

Shot numbering matches `SCREENPLAY.md`.

| # | shot | draft | status / flags |
|---|---|---|---|
| 01 | Seven Arms ident | `../calliopea/../arms` (MVID built) | done |
| 02 | Burning World ident | `../burn` (MVID built) | done |
| 03 | fade to black | — | trivial |
| 04 | dove wipe start | `intro/shot04_dove.png` | ✅ single dove on black — this is the DOVE SHEET master; final asset needs 4–6 flap phases at ~40% screen height, ~square, flying L→R |
| 05 | dove wall | `../calliopea/sb2_flock_wall.png` | ✅ fill reference — final is INSTANCED from the shot-04 sheet: first instance at the top, then instances added underneath at X/Y/frame-phase offsets until black is gone; split-second, sprite track only |
| 06 | sky reveal | `../calliopea/sb3_sky_reveal.png` | ✅ |
| 07 | colony vista | `../calliopea/sb4_colony_vista.png` | ✅ |
| 08 | flyover (RIGHT colors) | `../calliopea/sb5_flyover.png` | ✅ 3/4 view not straight-from-below; acceptable draft |
| 09 | wedding crowd | `../calliopea/sb6_wedding_below.png` | ✅ distant jets 6-7 not 4; cosmetic |
| 10 | Emelia, forced smile | `intro/shot10_emelia_smile.png` | ✅ **passes the EMELIA.md checklist 6/6** (fur/hair/bent-ear/hazel/veil/no-text) |
| 11 | wrong colors | `intro/shot11_wrong_colors.png` | ✅ 3 jets not 4; the hostile palette + low pass read correctly |
| 12 | Hamilton cracks | `intro/shot12_hamilton.png` | ✅ |
| 13 | the run | `intro/shot13_the_run.png` | ✅ |
| 14 | the kiss | `intro/shot14_the_kiss.png` | ⚠ regenerated: now reads as the SEPARATION (hands on glass, hatch between them, his stern look) rather than the kiss itself — arguably truer to the pitch ("a kiss, and then…"); DIRECTOR CALL: keep separation or re-shoot the kiss |
| 15 | separation / receding colony | `intro/shot15_separation.png` | ✅ regenerated: cylindrical colony + adult bunny reflection in the glass |
| 16 | the unwrap | `intro/shot16_the_unwrap.png` | ✅ panels peel, red emergency light — the money shot |
| 17 | lone fighter | `intro/shot17_lone_fighter.png` | ✅ |
| 18 | title | `intro/shot18_title.png` | ✅ title text INTENTIONAL here |

## Dove-wipe spec (shots 04–06, the director's solution)

One dove. One 60 fps flap animation (4–6 sprite frames), flying in the wipe
direction, ~40% of screen height, roughly square footprint. Instances stack
from the TOP edge downward, each offset in X, Y and animation phase, added
until the background is gone. Split-second transition — the midicore flap
SFX sells it. The entire wipe is the ONE dove sheet instanced; zero tile
atlas traffic.

## Sound (deferred per director)

All cues (flaps, roar, scream, music) are midicore/SMF events, built later.
Noise-burst percussion = flaps; the scream is a high-register lead over a
white-noise bed. See SCREENPLAY.md per-shot sound column.
