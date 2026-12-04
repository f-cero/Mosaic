# Mosaic — a modular handheld console, engine and studio

**Mosaic** turns the standards extracted from the ESP-16 reference platform
(PPU-16 + midicore + the ESP16 Unreal plugin) into a standalone, Apache-2.0
game platform you can build from whatever parts you have: one or more ESP32
boards, a CYD display, a DAC, an SD slot — wired over SPI in any arrangement.

```
┌──────────────── Mosaic Studio (Windows / Linux) ────────────────┐
│ node graph · sequence · scene preview · asset pipeline           │
│                    │ build (ms_build)                            │
└────────────────────┼─────────────────────────────────────────────┘
                     ▼  game.mcart  (game object, flash-mapped)
┌──────────────── Mosaic Core (portable C99, no heap) ────────────┐
│ PPU (tiles/OAM/affine/RGB565) · MIDI synth · bytecode VM        │
│ cart loader · input · SPI link · device/role manager            │
└───────┬───────────────────────┬───────────────────────┬──────────┘
        ▼                       ▼                       ▼
   ESP32 CORE              CYD / PPU node           AUDIO node
   (VM, logic)             (scanout over SPI)       (I2S / PWM)
```

## Audio

Recorded sound can be transcribed into a midicore SMF, in music or
speech mode: `mosaic audio ingest take.wav -o take.mid --mode music`. See
[docs/11-audio-ingest.md](docs/11-audio-ingest.md).

## What is in the box

| Path | What |
|---|---|
| `core/` | engine + runtime: PPU, synth, VM, cart, link, device manager — pure C99, zero heap on the frame path |
| `studio/` | SDL2 GUI editor (Linux + Windows): drag/drop node graph, sequence view, scene preview, inspector, asset browser, Build/Export |
| `tools/main.c` | `mosaic` CLI: `build`, `validate`, `run`, `screenshot`, `convert`, `rom` |
| `examples/starfall/` | complete example: PNG art, SMF music, node graph, built cart + ROM |
| `docs/` | normative platform spec, formats, ISA, SPI protocol, porting guide |
| `ports/esp32/` | ESP-IDF component: display, audio, SD, Wi-Fi/BLE, SPI link |
| `modules/` | firmware modules: `module.json` + sources, dropped in, no tool change |
| `tools/suite/` | firmware assembler, emitters, `ms` CLI, tests (zero-dependency ES modules) |
| `tools/flash/` | `mosaic-flash`: native C flasher, serial enumeration, `.mrom` writer (Linux + Windows) |
| `web/flash-ui/` | drag-and-drop build/flash UI, self-contained single file |
| `boards/`, `themes/` | board manifests and `theme16` themes |

## Firmware

Each console ROM is assembled per chip from the modules you select — no union image, no
runtime relocation. Cross-chip services keep one signature (`svc(op, in, n, out, cap, done,
ctx)`); a remote service gets a generated proxy with that same shape, always asynchronous, so a
module never knows which chip it lives on. Scheduling is deadline-derived urgency (starvable /
droppable / undroppable), input exposes down, lift and level with unused signals pruned at
build, and themes ride inside carts.

```sh
node tools/suite/bin/ms.mjs build examples/selection-reference.json -o out/
node tools/suite/bin/ms.mjs detect ports.json
npm test          # assembler, urgency, input, theme, emit
npm run ui        # writes web/flash-ui/msflash.html
cmake -B build && cmake --build build     # mosaic, mosaic-flash, studio, tests
```

Normative: [docs/13](docs/13-firmware-modules.md) modules and builds,
[docs/14](docs/14-link-urgency-input.md) link, urgency, input,
[docs/15](docs/15-interface-theme-flash.md) interface, themes, flashing.

## Build & run (host)

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/mosaic-studio examples/starfall/starfall.mpj
```

CLI end-to-end:

```sh
cd examples/starfall
../../build/mosaic build starfall.mpj -o starfall.mcart
../../build/mosaic validate starfall.mcart
../../build/mosaic run starfall.mcart --frames 90 --left --screenshot shot.png
../../build/mosaic rom starfall.mcart -o starfall.mrom
```

Windows: install SDL2 (vcpkg `sdl2`), then
`cmake -B build -DSDL2_DIR=<sdl2>/lib/cmake/SDL2` and build with MSVC.
The engine and tools have no platform dependencies; only the Studio needs SDL2.

## Design rules

1. **Limits are enforced, not advisory** — editor, builder, cart mount and
   runtime share one validator table (`core/include/mosaic/ms_limits.h`).
2. **Registers, not framebuffers** — a full 320×240 RGB565 frame is
   153.6 KB (9.2 MB/s at 60 Hz) and will not fit a 40 MHz SPI link, so the
   link streams register/OAM deltas and each display node rasterises its own
   band. QFA (160×120) halves the pixel path when streaming is unavoidable.
3. **No floats, no heap on the hot path** — 16.16 fixed point, static arenas.
4. **One format, one truth** — the builder writes exactly what the loader
   validates; `mosaic validate` re-runs the same checks in Python-free C.

## Status

Working today: engine core, cart format, node compiler, CLI, Studio, example
game, host tests, ROM packing. ESP32 port is compile-ready source that needs
ESP-IDF (not built here). See `docs/07-compatibility.md` for the ESP-16
reference deltas that Mosaic fixes.

Open work — sprite matrices, save formats, dedicated server — is planned in
[docs/ROADMAP.md](docs/ROADMAP.md).

License: Apache-2.0 (`LICENSE`, `NOTICE`).

## Freedom

There is no DRM in Mosaic and there will be none: cartridges carry no
signature, the runtime has no lockout, and copying is a documented command.

```
mosaic dump game.mcart -o game.msdm --saves game.msav   # cart + its SRAM, one file
mosaic run  game.msdm                                   # plays with the cart absent
```

Read [FREEDOM.md](FREEDOM.md) for the full statement, including what every check
in the platform actually protects and how to get past it.

## Two screens, one authority

```
mosaic serve --cart starfall.mcart --port 7777 --saves player.msav
mosaic play  --connect 127.0.0.1:7777 --cart starfall.mcart
```

The server runs the game headlessly; the client is a display node that mounts
the same cartridge, applies the PPU register stream and renders its own
scanlines. No pixels are sent — a frame costs ~500 bytes. The loopback test
(`mosaic_net_test`) starts a server and two clients, runs 300 frames and
requires their per-frame hashes to equal the server's, frame for frame. See
[docs/12-server.md](docs/12-server.md).
