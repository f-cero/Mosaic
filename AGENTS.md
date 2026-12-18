# AGENTS.md — working on Mosaic

This file is for the agent, not the user. It is the shortest path from "I have an
idea" to "I know whether it worked". Read it before touching `core/`.

## The one rule

**Never ship something you have not seen run.** A clean build is not evidence.
`ms_run` + `ms_trace` + `ms_frame_stats` are the loop; use them on every change
that can affect a frame, and quote the numbers in your report.

## Build and test

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure     # 2 suites + flash tests, must stay green
npm test                                        # 17 tests, JS tooling
```

That produces, in `build/`:

| binary | what it is |
|---|---|
| `mosaic` | CLI: build/validate/run/screenshot/convert/rom, video encode/compose |
| `mosaic-flash` | serial flasher: `ports --probe`, `pack`, `flash`, `verify` (docs/16) |
| `mosaic-studio` | SDL2 GUI editor — only when SDL2 is found (`-DSDL2_ROOT=` on Windows/mingw) |
| `mosaic_tests`, `mosaic_conformance` | host test suites |
| `mosaic_flash_test` | flash tool tests: framing/CRC/MD5 vectors + write/verify vs a simulated chip (sim is POSIX-only; on Windows the Win32 comm/SetupAPI path compiles but needs real hardware) |

The flash tool was nearly lost: the sources live in `tools/flash/` but the
target was missing from CMakeLists until it was re-added (2026-12-07). If
`mosaic-flash` is not in `build/`, check `CMakeLists.txt` before assuming
the tool doesn't exist.

Windows flash GUI (no build needed): `web/flash-ui/msflash.html` — a single
self-contained Web Serial page (regenerate with `node tools/suite/build-ui.mjs`).
Open it in Chrome/Edge; Web Serial needs a secure context, which `file://` is.
It cannot write on machines where Web Serial is unavailable — fall back to
`mosaic-flash` on the command line.

### Firmware binaries (the .mrom payloads)

`mosaic-flash pack` assembles a `.mrom` from a bootloader + app built by
**ESP-IDF** (`ports/esp32/` is an IDF component). ESP-IDF is a separate,
heavy install; CI does not build firmware, and no prebuilt firmware ships in
releases. If the bins are missing, `pack` is not the thing that's broken.

Windows cross-build (needs `SDL2_MINGW` pointing at the mingw dev tree):

```sh
SDL2_MINGW=/path/SDL2-2.30.0/x86_64-w64-mingw32 \
  cmake -S . -B build-win -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j4
```

Cross-compiled binaries are **not executed** here (no wine). Say so; never imply
they were tested on Windows.

## The inner loop

```sh
build/mosaic run game.mcart --frames 120 --screenshot /tmp/f.png
build/mosaic run game.mcart --frames 300 --script in.txt --trace /tmp/t.jsonl
build/mosaic run game.mcart --frames 300 --script in.txt --shot 60=/tmp/a.png --shot 300=/tmp/b.png
build/mosaic run game.mcart --json --frames 60
```

`--script` lines: `START[-END] TOKENS`. Tokens are `LEFT RIGHT UP DOWN A B START
SELECT L R MENU`, `-BTN` to release, `touch=X,Y`. `#` starts a comment.

```
# hold right from frame 30, tap A at 40, jump again at 90
30-120 RIGHT
40-44 A
90-94 A
120 touch=160,120
```

`--trace` writes one JSON line per frame: frame, held mask, crc32 of the
framebuffer, entity count, vm error, and every live entity with position in
pixels (16.16 converted), velocity, sprite/frame/anim/priority/pc.

Read the trace, not the picture. Pixels lie to me at 240×180, numbers do not.

## Debug protocol

See `docs/18-debug-protocol.md`. Short form: when a frame is wrong, ask in order
(1) did it run at all, (2) did the entity exist, (3) was it at the right place,
(4) was it drawing the right thing, (5) was the art right. Each question has one
command that answers it. Do not skip to (5).

## Invariants that fail review

- No heap in `core/`. No `malloc` below `tools/`.
- No floats in `core/` inner loops. 16.16 fixed only. `MS_FIX_ONE == 65536`.
- No per-pixel multiply in samplers.
- No SoC or HAL headers inside `core/`. It must build on the host.
- C99, functional style, comments explain *why* not *what*.
- ESP-PPU canvas is 240×180; 256-wide span buffers clip at 600×450.
- A frame is 1152 stereo samples at 32 kHz — audio and video share the clock.

## The device rules

`docs/22-device-rules.md` is binding for the shell, PCB and mechanical model: it
holds every instruction the owner gave about the physical device, grouped and
cited. Read it before moving any component. The ones that keep getting broken:
Ø19 knobs are fixed and the device widens instead; knobs are thumb-reachable,
never on the palm heel; speakers move out first and down only if out cannot work;
the CYD's antenna strip faces left and its four corner holes (2 mm seat
clearance) are the only position reference; the mid-frame is the chassis; D3 is
not discussed. A fit that breaks a rule there is a regression even when
`fit_checks` is green.

## Things that bite

- `.gitignore` contains `mosaic`, which also matches `core/include/mosaic/`.
  Never `git add .` blind; add paths explicitly and check `git status`.
- A stray `./-o/` directory appears when a gcc line loses its argument quoting.
  It is generated output, not source. Do not commit it; delete it.
- `git push` needs the token **in the URL**; `GH_TOKEN` alone is not enough for
  the https transport. Mask it before printing.
- Tag a release only after `ctest` and `npm test` pass on the exact commit the
  tag points at. v0.3.0 was tagged on a tree that was not an ancestor of `main`;
  that is how a release regressed to an older version.

## Release shape

Follow `v1.1.0` exactly: tag `vX.Y.Z`, title `Mosaic vX.Y.Z`, assets
`mosaic-<ver>-linux-x86_64.tar.gz`, `mosaic-<ver>-windows-x86_64.zip`,
`SHA256SUMS.txt`; one top directory per archive containing `bin/`, `LICENSE`,
`NOTICE`, `README.md`, `docs/`, `examples/starfall/`. Full Changelog last line.

## Where things are

| need | file |
|---|---|
| frame contract | `core/src/ms_core.c`, `docs/01-platform-spec.md` |
| ISA | `core/include/mosaic/ms_vm.h`, `docs/03-bytecode-isa.md` |
| cart format | `docs/02-cart-format.md` |
| video envelope | `docs/10-fmv.md` |
| sound envelope | `docs/11-audio-ingest.md`, `docs/13-firmware-modules.md` |
| agent tooling plan | `docs/17-agent-tooling.md` |
| debug protocol | `docs/18-debug-protocol.md` |
| the physical device | `docs/24-esper-hardware-spec.md`, `docs/22-device-rules.md` |
| bench rig wiring | `docs/27-breadboard-build.md` |
| which CYD / panel identity | `docs/25-cyd-display-profiles.md` |
| shoulder satellites | `docs/26-shoulder-pcb.md` |
| console PCB baseline | `docs/28-console-pcb-baseline.md`, generated by `hardware/pcb/esper_board.py` |
| MCP server | `tools/mcp/mosaic_mcp.py` |

## Reporting

Numbers first, then the picture, then the caveat. "Coverage 11.7%, 3 blobs,
9 colours" beats "looks better". If a check could not run, say which and why.
