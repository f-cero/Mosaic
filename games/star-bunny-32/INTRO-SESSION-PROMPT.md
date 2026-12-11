# Fresh-session prompt: Star Bunny 32 intro recovery

Continue the intro movie work in `X:\mosaic`.

1. Read `games/star-bunny-32/HANDOFF-2026-12-10.md` first, then the director's `storyboard/SCREENPLAY.md`, `storyboard/EMELIA.md`, `storyboard/CAST.md`, and `art/SPRITES.md`.
2. Pull latest `main`; inspect `git status` before touching anything. Current handoff documents the uncommitted `tools/video_main.c` draft; inspect that diff and decide deliberately whether to keep/commit or discard it.
3. Rebuild with the current MinGW/CMake setup and run ctest + node tests before production work.
4. The previous export was rejected. Do **not** reuse the previous `main.mvj`, `main.mvid`, `compose_final*` plates, or `X:\tmp\sb32_intro_composed.mp4` as acceptable work.
5. The director requires the Mosaic `.mvj` composition tool: one raster per shot, position + PPU pan/zoom. Do not use the Pillow full-frame compositor for the deliverable.
6. Rebuild one shot at a time. Begin with the dove flyby/wall. Use storyboard stills as style references; keep Emelia snow-white and Hamilton the Norrbottenspets dog per their canonical prompt files.
7. Alpha-key/crop sprites before scaling; do not use `Lighten` as transparency. Pan source maps must be larger than the viewport or they wrap/repeat. Check aspect, atlas tile count, palette, and decoded frames.
8. After every shot: compose with Mosaic, decode frames, make a contact sheet, inspect it for positioning/orientation/palette/clipping/wrap artifacts, and only then proceed. A successful encode is not visual verification.
9. If the compose tool cannot layer/animate sprites, state exactly which beat is blocked by FR-2 and ask before using a visibly inferior workaround. Do not silently replace animated action with scrambled cuts or full-frame rasters.
10. Export a playable MP4 only after the decoded contact sheets pass visual review. Report what is complete, what remains blocked, and link the actual output.
