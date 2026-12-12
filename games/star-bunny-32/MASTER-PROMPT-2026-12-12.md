# Master prompt — Star Bunny 32 look-and-feel reset (copy/paste for any session)

Use the Mosaic skill. Read `X:\mosaic\AGENTS.md`, then
`X:\mosaic\games\star-bunny-32\MASTER-PLAN-2026-12-12.md` (the single source of
truth — it supersedes older plans/prompts/handoffs for look-and-feel work).
Then check `git status` in `X:\mosaic` before touching anything.

Director's locked decisions, do not relitigate:

1. **No doubled pixels, ever.** No QFA 160×120 for this game. Native 320×240
   everywhere; the UI layer is authored at 320×240 and stays crisp.
2. **Gameplay**: third-person pseudo-3D space shooter — affine BG layer,
   foreshortened SVG sprites for the player, 2D billboards for enemies.
3. **Color**: assets are never authored in RGB565. Build tool classifies each
   asset as pal256 (256-color RGBA32 palette), hi510 (2×256 palettes, one slot
   reserved for full alpha), or true32 (32-bit), optimizing per asset at build
   time; the console translates to RGB565 at runtime.
4. **Composition tool** works like video-editing software: timeline, shot/
   chapter clips, transitions, audio tracks, image/video source tracks — a
   project file compiled to MVID/MVJ, not a flat script.
5. **Intro** is recomposed shot-by-shot per `storyboard/SCREENPLAY.md`,
   including every correction note in it (dove wipe direction/duration,
   no clouds, strike-not-flyover for shot 11, Norrbottenspets Hamilton,
   split shot 16, Star Fox-style title with save-aware crew slots).
   Slow peaceful wedding shots ≈ 7 s; wipe ≤ 0.5 s.

Safety: full pre-work backup exists at
`X:\mosaic\games\star-bunny-32-backup-20261212\`. The worktree is intentionally
dirty WIP — no clean/reset/revert/`git add .`; small explicit commits; no push
without director approval. Protect the flash backup (SHA-256 5BA469E4…).
Credit budget: keep tool calls lean, no paid generation without need, verify
with traces/screenshots, never claim hardware verification without hardware.
