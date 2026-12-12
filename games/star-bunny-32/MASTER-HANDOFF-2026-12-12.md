# Master handoff — Star Bunny 32, 2026-12-12 ~13:00 MST

## State at handoff
- Repo `X:\mosaic`, branch `main`, HEAD `d74f9a8` (latest commit; local branch
  3 ahead of origin — do not push without approval). Worktree remains
  intentionally dirty: ~26 modified tracked files + many untracked art/scratch
  files (full list in `HANDOFF-CYD-2026-12-11.md`, still accurate).
- **Backup taken before any edit this session:**
  `X:\mosaic\games\star-bunny-32-backup-20261212\` (~276 MB, robocopy /E).
- New governing docs written this session:
  - `MASTER-PLAN-2026-12-12.md` — phases A–E, locked director decisions.
  - `MASTER-PROMPT-2026-12-12.md` — fresh-session entry prompt.
  - This file.
- Older docs (`CYD-ACTION-PLAN-2026-12-12.md`, `HANDOFF-CYD-2026-12-11.md`,
  `FRESH-SESSION-CYD-PROMPT-2026-12-11.md`) remain valid for hardware
  bring-up (COM4/ESP32/flasher) but are superseded for look-and-feel.

## What the director ordered (2026-12-12 session)
Kill pixel doubling (native 320×240); pseudo-3D gameplay (affine BG,
foreshortened SVG player sprites, 2D billboard enemies); crisp native-res UI;
new asset color pipeline (pal256 / hi510 / true32 at build time → RGB565 at
runtime); composition tool rebuilt as a real timeline editor; intro
recomposed per screenplay with cinematic shot timing.

## Not yet started (next up)
- Phase A1: audit where QFA/doubling is forced (mpj `qfa=1`, port, emulator)
  and implement the native 320×240 mode. First concrete code task.
- Phases B–E per master plan. Nothing of the plan is implemented yet.

## Environment facts (verified this session)
- `git` is NOT on default PowerShell PATH; add
  `C:\Program Files\Git\cmd` (and `C:\msys64\usr\bin`) first.
- Host build: mingw PATH prefix + VS2022 cmake per HANDOFF-CYD-2026-12-11 §Repro.
- ESP-IDF at `X:\esp-idf-tools\mosaic\v5_4_1`; COM4 is the CYD (CH340,
  ESP32-D0WD-V3 MAC 8c:94:df:4e:cc:5c); flash backup SHA-256 5BA469E4…
  unchanged.
- Screens/doubling root cause: `demo/star-bunny-32.mpj` has `qfa=1`
  (160×120, 2× upscale); display pipeline already supports 320×240 RGB565
  (docs/07), and LCD scanout at 40 MHz caps full-frame updates ~32 fps
  (docs/10) — render cadence must be budgeted in Phase A.

## Rules that must survive any context loss
- Never clean/revert/reset or `git add .`. Never push unasked.
- No heap in core/, 16.16 fixed, C99. Numbers before pixels.
- Hardware claims need hardware observation.
