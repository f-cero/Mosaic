# BUG-3 investigation results — for Mosaic issue #5 thread

## Summary

**The churn is not eviction — it is silent corruption on atlas saturation,
compounded by a cost model mismatch.** "No eviction logic turned up in codec/"
was almost right: there is no LRU. There is a **tail-trim** in
`codec/mvid_encode.c` `enc_frame()` pass 4, and its failure mode is the bug.

## Mechanism (codec/mvid_encode.c, enc_frame())

1. **Pass 4 (tail-trim, ~line "pass 4: make room by trimming the tail"):**
   when `(used + nrep > 1024)`, it shrinks `used` from the tail while the
   tail slot is unreferenced. There is no LRU stamp use — `e->use` is written
   but never read for eviction. Capacity beyond what a tail-trim frees is
   simply not available.
2. **Pass 5 (append):** new tiles that do not fit are **dropped** (`fit < nrep`).
3. **Pass 6 (resolve, the actual bug):** cells whose new tile did not fit get
   `idx = (k < fit) ? base + k : 0;` — **silently remapped to atlas tile 0**.
   No flag, no error, no retry. The pass-4 comment says the old code
   "scrambled saturated frames" — the new code still scrambles them, it just
   scrambles deterministically.
4. The frame is then emitted as a normal PATCH. Corruption ships.

## Repro (all files under games/star-bunny-32/art/)

Seven Arms ident: 24 frames, 320×240 4bpp, one arm instanced 7× sweeping
folded→flex. Frame 21 (flex pose) source is clean; `mosaic video frames`
decodes it as **macroblock clumping + checkerboard dither across the whole
emblem** — the tile-0 fallback garbage. Frames early in the sweep decode
perfectly; corruption appears once cumulative new tiles exhaust the atlas
(arm motion makes edge tiles genuinely new every frame).

Numbers:

| measurement | value |
|---|---|
| single flex frame, unique tiles needed | **429 / 1024** (fits) |
| avg new tiles per frame over the run | **57** |
| avg map-ops per frame | 147 |
| payload split per frame | ~75% tile defs (34 B each), ~25% map ops (4 B each) |
| full run | 61,298 B, 2554 B/frame |
| posterized to 32 colours (kills AA) | 2404 B/frame — barely better |
| QFA 160×120 | 1885 B/frame — barely better |

## Two distinct problems, two fixes

### 3a — correctness: silent tile-0 fallback (must fix)
After pass 5, if `fit < nrep`, the frame MUST be re-encoded as INTRA (reset
the atlas, re-run once — guard the recursion). An INTRA of a 1200-cell map
emits only referenced tiles, which is bounded by `min(cells, 1024)` and
recovers cleanly. If even an INTRA cannot fit (pathological >1024 truly
unique tiles), **fail loudly** (`MVID_E_FULL` → non-zero exit in the tool).
Silent corruption violates the repo's own contract that recorded frames
replay identically — worse, it violates "a truncated download never erases a
working console" in spirit: bad video ships looking like bad art.

Test: encode a synthetic 24-frame clip designed to exceed the atlas
(e.g. 200-frame white-noise-in-one-corner animation); assert every decoded
frame equals its source, byte for byte — the same assertion
`mosaic_video_test` already makes for sprite clips.

### 3b — cost model: the 467 B/frame envelope is for slow-moving content
TILE DEFS dominate (~75% of payload) on continuously-moving content, not map
ops. Every frame of a sweeping arm re-tiles its edges: ~57 new 32-byte tiles
per frame regardless of posterization (AA) or resolution (QFA). The docs/10
envelope row ("flat pixel art, 467 B/frame") implicitly assumes content that
changes slowly or pans. **Document the moving-content envelope: ~2 KB/frame
at 320×240 for large moving areas, ~1.9 KB/frame at QFA** — i.e. ~2 s of
dense motion ≈ 60 KB, and a 20 s movie ≈ 600 KB. Affordable, but it must be
budgeted, not discovered.

Authoring mitigation until (a) lands: keep per-frame motion area small
(anchor arms/hands, move the camera via PAN — 16 B/frame — instead of
re-rendering the scene).

## Corrections to my earlier report

- "LRU cache" / "tail-only eviction thrashing" — wrong mechanism name; it is
  a tail-trim with silent fallback. Result was right (late frames corrupt);
  cause is now measured, not guessed.
- "Posterization/QFA will fix the churn" — measured false: 2554 → 2404 → 1886
  B/frame. The churn is structural (motion ⇒ new tiles), not an artifact of
  antialiasing or resolution.
