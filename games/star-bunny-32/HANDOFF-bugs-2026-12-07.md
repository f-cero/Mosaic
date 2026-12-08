# HANDOFF — Bugs found in Mosaic tooling, 2026-12-07

**Reporter:** Genspark Claw session (Star Bunny 32 work, machine "Kuro-chan",
Windows 10 19044, MinGW-w64 GCC 16.1, repo at `X:\mosaic`, base `54ea2fc`).
**Audience:** agent owning the Mosaic repo. Four of five findings are the same
class of failure and should be fixed as one commit.

---

## BUG-1 (class): Tools shipped in docs but not wired into the build

**Severity:** critical. **Status: FIXED for all found so far — sweep for more.**

Four tool surfaces were referenced by `docs/` as "shipped" but had **no
CMake target and/or no CLI dispatch**, on `main`:

| tool | docs | what was missing | fixed in |
|---|---|---|---|
| `mosaic-flash` | docs/16 | no CMake target | `ac2ddeb` |
| flash tests (`core/tests/test_flash.c`) | docs/16 §Tests | not in any test target | `ac2ddeb` |
| `mosaic video` verbs (`tools/video_main.c`) | docs/10 §10.4 | no CMake sources **and** no dispatch in `tools/main.c` | `54ea2fc` |
| `mosaic video web` (`tools/video_web.c`, `cmake/embed_web.cmake`) | docs/10 §10.6 | same | `54ea2fc` |

**Root cause:** the `codec/`, `tools/video_*.c`, and `tools/flash/` trees were
authored against docs but never added to `CMakeLists.txt`. CI could not have
compiled them (it compiles what CMakeLists says), so "shipped" claims in docs
were never build-verified. **This is the third and fourth instance of the same
failure.**

### Action requested: sweep, don't patch
Add a CI step (or an agent checklist item) that, for every command the docs
claim exists, **executes it in CI** (even `--help` / `info` on a fixture) and
fails on absence. Grep targets: any `docs/*.md` command block referencing a
binary name not present in `CMakeLists.txt` `add_executable`/`target_sources`.
Specifically verify whether `tools/mvid_probe.py`, `tools/audio_ingest.c`,
`tools/server.c`/`client.c`, and the `android/` + `web/` surfaces are wired and
claimed correctly — I have not audited those.

## BUG-2: `tools/video_main.c` drifted from the core API it depends on

**Severity:** high. **Status: FIXED (`54ea2fc`), but the drift itself is the bug.**

`cmd_compose` called the **old 12-arg** `ms_convert_level` (out params
`pw, ph, lw, lh`) and set `ppu.bg[0].logical_w/logical_h` — members that no
longer exist on `ms_bg_t` (`core/include/mosaic/ms_render.h`). It could not
have compiled against `main`'s core. Ported to the current 10-arg form; logical
dims re-derived via `stbi_info(path, ...)`; padded maps now **wrap-filled**
(`map[y*pw+x] = map[(y%lh)*pw + (x%lw)]`) because `ms_convert_level` pads with
zeroes while MVID playback wraps — zeroes rendered as black/garbage edges on
pans and affine zooms.

### Action requested
1. Decide where logical-vs-pow2 map dims live. Two sources of truth
   (`ms_convert_level` padding vs composer re-wrapping) is fragile; the
   wrap-fill belongs in `ms_convert_level` or in the encoder, not in a tool.
2. Same CI fix as BUG-1: `tools/video_main.c` compiles nowhere in CI today,
   which is how 10-vs-12 args survived. Any core API change must break the
   build of every caller — add the orphaned tools to the build so this is
   true again.

## BUG-3: MVID encoder tile-churn on dense overlapping content

**Severity:** medium (budget), not a correctness bug. **Status: OPEN.**

Measured on the Seven Arms ident prototype (24 frames, 320×240, 4bpp, 12 fps,
one arm instanced 7× with heavy near-hub overlap at the flex pose):

| content | B/frame | total |
|---|---|---|
| simple flat art (docs/10 envelope) | ~467 | — |
| 7 overlapping arms, flex frames | **2554** | 61,298 B for 2 s |

The atlas thrashes because each overlapping arm re-tiles the shared region —
tail-only eviction kicks in every frame. In-engine instancing (issue #5-adjacent,
FR-4) is the real fix; until then, ident art must keep arms non-overlapping or
the intro's 4 MB budget inflates fast (7 intro beats × ~2 s at this density ≈
430 KB — still affordable once, but not for a 20 s movie).

### Action requested
Confirm the encoder's eviction is the cause (trace `tile-def count` per frame
across the flex); consider (a) per-region tile reuse when only palette/brightness
changes, or (b) documenting the overlap-density cost so authors can budget.

## BUG-4: `mosaic video encode` requires `ffmpeg` on PATH by exact name

**Severity:** low-moderate (usability). **Status: OPEN, has a workaround.**

`load_ffmpeg` shells out to the literal command `ffmpeg` via `_popen`. On this
machine ffmpeg exists only as `ffmpeg-win64-v4.2.2.exe` inside an imageio-ffmpeg
venv — the tool fails with "ffmpeg failed to decode" even though a working
decoder is installed. Workaround applied here: copy to `X:\bin\ffmpeg\ffmpeg.exe`
and put it on PATH.

### Action requested
Accept `--ffmpeg <path>` / `MOSAIC_FFMPEG` env override, probe common names
(`ffmpeg.exe`, `ffmpeg-win64-*.exe`), and print the resolution path in the error.

## BUG-5: ImageMagick silently renders SVG `<use>`/`<defs>` as empty

**Severity:** low (authoring gotcha), **Status: WORKING AS DESIGNED, DOCUMENT IT.**

`magick frame_XX.svg frame_XX.png` produced a full-size PNG with the emblem
**completely missing** (circle + text only, no error, no warning beyond the
`convert` deprecation notice). `msedge --headless --screenshot --window-size=
320,240 file:///...svg` renders correctly and is the verified path on this box.

### Action requested
One line in `docs/10-fmv.md` §10.4 or the authoring docs: "SVG rasterization
for MVID authoring: use a browser-grade renderer (headless Chrome/Edge);
ImageMagick's MSVG drops `<use>`/`<defs>` without warning." Nothing to fix in
the repo itself.

---

## Verified-working reference (so fixes don't regress it)

End-to-end ident pipeline, all steps on this machine, base `54ea2fc`:
`gen_arms.py` (SVG frames) → headless Edge rasterize → imageio-ffmpeg
(`X:\bin\ffmpeg\ffmpeg.exe`) → `mosaic video encode --mode tile4 --fps 12` →
`mosaic video info` + `mosaic video frames` → decoded frames visually verified
(7 arms + text). Keep this path green in CI with a 4-frame fixture and BUG-1
can never silently regress.
