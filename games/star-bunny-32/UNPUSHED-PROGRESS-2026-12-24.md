# Unpushed progress — Star Bunny 32 / Mosaic, recovered 2026-12-24

## Backup artifacts (both created 2026-12-24, before any merge)
- `X:\mosaic-unpushed-backup-20261224.bundle` — git bundle of local `main`
  through `bffb839` (restore: `git clone X:\mosaic-unpushed-backup-20261224.bundle`
  or `git fetch X:\mosaic-unpushed-backup-20261224.bundle main:restored-main`).
- `X:\mosaic\games\star-bunny-32-backup-20261212\` — full pre-work copy of the
  game dir from 2026-12-12 (untracked; leave it untracked or move it out of
  the repo before `git add`).

## Unpushed commits (local main, 6 ahead of old origin/main@308a2e4)
1. `a9cb12c` docs: MASTER-PLAN / MASTER-PROMPT / MASTER-HANDOFF 2026-12-12 —
   the director's locked look-and-feel decisions (native 320×240 no pixel
   doubling; pseudo-3D gameplay; pal256/hi510/true32 color pipeline; cutroom
   timeline editor; intro recomposed per screenplay with ~7 s wedding shots).
2. `e9077ef` native 320×240 for star-bunny-32: mpj `qfa=0`, 1:1 title/flight
   UI, 32×32 ship frames, QFA→native coords. Headless-verified crisp.
3. `b77c555` cutroom tool (`art/cutroom/cutroom.py` + `cutroom.json`) +
   113 s native intro (`demo/assets/opening_native.mvid`, 3,402 f @ 30 fps,
   2.0 MB) + MVID envelope documentation.
4. `ce3f16b` **WIP, tests mid-debug** — MVID v2: u32 frame-body length (v1's
   u16 capped INTRA at 64 KB, below a native 8bpp keyframe), MAPRAW flag
   (raw 16-bit tile indices for 8bpp video, replacing the 10-bit `idx |
   slot<<10` PPU packing), per-clip `atlas_max` budget in header @48,
   `ms_bg_t.map_raw` PPU flag, build-time perf warnings in `video compose`.
5. `bffb839` cutroom artifacts (mvj, plates, contact/native screenshots).

## WIP state when credits ran out (2026-12-12 ~13:30)
- All 42-shot native intro composed + validated; vision check crisp.
- MVID v2 was mid-debug: `mosaic_video_test` and `mosaic_play_cart` SEGFAULT
  (0xC00000FD stack overflow) after raising `MVID_MAX_TILES` to 65536 —
  root cause identified but unfixed: `ms_video_t.sheet` is an inline array
  sized by MVID_MAX_TILES inside a struct that callers put on the stack.
  My attempted mitigation (shrink inline sheet to ATLAS_DEFAULT, reject
  bigger clips in ms_video_open) was in place; two tests still crashed.
- Likely residual issue: v1-vs-v2 header discrimination via
  `mvid_info_t.version` (added) — verify `check_body`/`decode_frame` v1
  paths and the test's own `render()` helper still using `& 0x3FF`.

## Upstream (2026-12-24 fetch): origin/main moved 308a2e4 → f8a7f5b (~60 commits)
Direct overlaps to reconcile:
- `aaaf4b8` "video: a shot keeps its own palette, and a new map is always
  sent" — upstream evolved MVID encoding; my v2 work must rebase onto it.
- `04f1105` "qfa is a player setting, not a cart setting" — overlaps the
  native-res switch (mpj qfa handling may have moved to console settings).
- `48d6a1f` "colour: one packer" — possibly a head start on Phase B.
- render3d series + "3d: ..." commits — the 3D-shooter groundwork (Phase E).
