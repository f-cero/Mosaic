# Star Bunny 32 — Master Plan (2026-12-12)

Director's reset brief, verbatim intent preserved. This plan supersedes
`CYD-ACTION-PLAN-2026-12-12.md` for look-and-feel work; hardware bring-up items
in that file remain valid and are not duplicated here.

## 0. Governing decisions (director, 2026-12-12)

1. **No doubled pixels.** Mosaic is natively a pixel engine; QFA 160×120 + 2×
   upscale emulates a pixel look and is "just awful" at half resolution.
   Everything renders at **native 320×240** on the CYD.
2. **Gameplay is a third-person 3D-feel space shooter:**
   - BG layer: **affine** transforms (Mode-7-style perspective floor/space).
   - Player + friendly sprites: **SVG-authored, foreshortened** per bank/pitch
     frame (pseudo-3D through precomputed perspective scaling).
   - Enemies: **2D billboards** — always face camera, scaled by depth.
3. **UI layer at native resolution**, authored for 320×240, crisp — no filter,
   no upscale, no blur.
4. **New color pipeline** (kills the washed-out flat RGB565 look):
   - `pal256` — 256-color palette, source RGBA32.
   - `hi510` — two 256-entry palettes (one slot reserved for full alpha =
     510 usable colors) for "high color" assets.
   - `true32` — 32-bit RGBA truecolor.
   - **Build time:** the asset build tool classifies each asset and encodes it
     in the cheapest mode that survives review. **Runtime:** the console
     translates to RGB565 once, at load/scanout — never authored in 565.
5. **Video composition tool rebuilt as a real editor:** timeline, shot/chapter
   clips, transitions, audio tracks, image/video source tracks. Not a flat
   .mvj script — a project document the tool compiles to MVID/MVJ output.
6. **Intro recomposed shot-by-shot per `storyboard/SCREENPLAY.md`** with
   cinematic timing: slow peaceful wedding shots ≈ 7 s each; the wipe ≤ 0.5 s;
   the unwrap earns its length; every duration justified by the beat.

## 1. Backups and safety

- Full backup: `X:\mosaic\games\star-bunny-32-backup-20261212\` (~276 MB,
  taken before any edit, incl. all art/scratch/compose outputs).
- Dirty-tree rules from `HANDOFF-CYD-2026-12-11.md` still apply: no clean /
  reset / `git add .`; commit in small explicit steps; never push without
  director approval.
- Original flash backup SHA-256 `5BA469E4…` remains untouched.

## 2. Phases

### Phase A — Native-resolution switch (game + UI)
- A1. ✅ DONE 2026-12-12: doubling is authored, not engine-forced. mpj had
  `qfa=1`; compose mvj had `w=160 h=120`; port already renders native bands
  (`qfa=0`). mpj switched to `qfa=0`; title/flight rebuilt 1:1 at 320×240
  (`demo/tools/build_assets_native.py`); ship sheet 2× (32×32 frames).
  Verified: cart builds/validates, 2,401 frames headless no VM errors,
  title + attract screenshots confirmed crisp 1:1, no doubling
  (`demo/output_native/`). Commit `e9077ef`.
  KNOWN GAP: `opening_30s.mvid` is still a QFA clip — the video BG layer
  disables itself on a native PPU (ms_video.c), so the intro plays as black
  until Phase D recomposes it at 320×240. Host-only evidence; hardware flash
  of the native cart still pending.
- A1. Audit display-mode plumbing: `docs/07-compatibility.md` lists 320×240
- A2. Add a `native` (320×240) render mode to the .mpj/project format; port
  `ms_port_esp32.c` and `mosaic_play` to honor it; UI drawn 1:1.
- A3. Gameplay canvas: full 320×240 affine BG layer + sprite layers at native
  res. Measure LCD scanout cost at 40 MHz SPI (docs/10: ~30.7 ms/frame ceiling
  → budget render cadence; game logic stays 60 Hz).
- A4. Evidence: emulator screenshots at 320×240 + hardware flash/observe.

### Phase B — Color pipeline (build-time, runtime 565)
- B1. Define cart asset encodings `pal256` / `hi510` / `true32` in the cart
  format + TOC (extend `docs/02-cart-format.md`).
- B2. Build tool (`art/build_assets.py` replacement): quantize RGBA32 →
  pal256 (median-cut), hi510 (two palettes, slot 0 of each reserved = full
  alpha flag), or keep true32; emits a per-asset report (mode, colors, error
  dB) so the director can audit.
- B3. Runtime converters in core/ + port: decode → RGB565 with dither
  (ordered 4×4) at load; palette cycles still work per-palette.
- B4. Regression: conformance tests for each encoder + golden-image tests.

### Phase C — Composition tool "Cutroom" (editor model)
- C1. New project JSON (`cutroom.json`): tracks (video sources, image
  sources, audio), clips with in/out, per-track layering, transitions
  (cut / fade / wipe / custom sprite-wipe), chapter markers.
- C2. Compiler: cutroom.json → per-shot MVID segments + MVJ glue
  (existing engine formats stay; the editor is authoring sugar).
- C3. CLI: `cutroom build project.json -o intro.mvid --contact sheet.png`;
  deterministic, no paid APIs.

### Phase D — Intro recomposition (per screenplay)
Durations first-cut (director: "slow peaceful wedding shots ~7 s"):

| Shot | Beat | Dur |
|---|---|---|
| 01 | Seven Arms ident | 4 s |
| 02 | Burning World ident | 5 s |
| 03 | Black | 0.5 s |
| 04–05 | Dove wipe (BL→TR, real flap loop, ≤ 0.5 s reveal) | 2.5 s |
| 06 | Sky reveal | 3 s |
| 07 | Colony vista, slow zoom-out/pan down | 7 s |
| 08 | Ceremonial flyover (white/gold, jet-as-wipe out) | 7 s |
| 09 | Wedding crowd | 7 s |
| 10 | Emelia forced smile (eyes track, hope→twinge) | 7 s |
| 11 | WRONG colors — military strike formation, music turns | 7 s |
| 12 | Hamilton cracks | 5 s |
| 13 | The run / the pod | 6 s |
| 14 | The kiss | 5 s |
| 15 | Separation (window view of John, zoom-out to colony) | 7 s |
| 15B | Emelia at the pod window, hopeful+worried | 6 s |
| 15C | Fighter bay whiplash (heroic theme kicks) | 5 s |
| 16A | Emelia sobbing inside pod, shockwave | 6 s |
| 16B | The unwrap — nightmare fuel, money shot | 8 s |
| 17 | The lone fighter (tragic BGM continues) | 5 s |
| 18 | Title — Star Fox homage, Emelia in wedding dress, save-aware crew slots | 8 s+ |

≈ 2 min total. Adjust per pass with the director; timings recorded in
cutroom.json as the single source of truth.

### Phase E — Gameplay look (affine + billboards + UI)
- E1. Mode-7-style affine BG (space corridor / planet surface) at native res.
- E2. Player ship: SVG → per-bank foreshortened frames (existing
  `ships.svg`→`.ppv` pipeline extended); palette-based recolor per rule.
- E3. Enemy billboards with depth scale + fog; contrail particles.
- E4. Crisp 320×240 HUD: score, radar, radio line portrait.

## 3. Working rules

- Numbers before pixels: every visual change gets `ms_run` + trace + frame
  stats; quote them.
- No heap in core/, 16.16 fixed only, C99 (per `X:\mosaic\AGENTS.md`).
- Never claim visual/audio verification without observation (host screenshot
  is host-only evidence; hardware needs hardware).
- Batch CRLF; git identity `f-cero`; ask before pushing.
