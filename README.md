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

## What is in the box

| Path | What |
|---|---|
| `core/` | engine + runtime: PPU, synth, VM, cart, link, device manager — pure C99, zero heap on the frame path |
| `studio/` | SDL2 GUI editor (Linux + Windows): drag/drop node graph, sequence view, scene preview, inspector, asset browser, Build/Export |
| `tools/main.c` | `mosaic` CLI: `build`, `validate`, `run`, `screenshot`, `convert`, `rom` |
| `examples/starfall/` | complete example: PNG art, SMF music, node graph, built cart + ROM |
| `docs/` | normative platform spec, formats, ISA, SPI protocol, porting guide |
| `ports/esp32/` | ESP-IDF component: display, audio, SD, Wi-Fi/BLE, SPI link |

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

Flash tool — build a ROM per chip from the modules you choose, then write it:

```sh
../../build/mosaic-flash build -o kitchen.mrom --chip esp32s3 --modules core.vm,display.ppu16
../../build/mosaic-flash boards add --name kitchen --chip esp32s3 --modules core.vm --port /dev/ttyACM0
../../build/mosaic-flash go --board kitchen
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

## Documentation

| File | What |
|---|---|
| `docs/01`-`docs/08` | normative platform spec, cart format, ISA, SPI link, studio, porting, compatibility, conformance |
| `docs/10`-`docs/18` | FMV, audio ingest, server, firmware modules, link/urgency/input, theme/flash, flash tool, agent tooling, debug protocol |
| `docs/19`-`docs/23` | case study, device shell, PCB architecture, device rules, network topologies |
| `docs/24-esper-hardware-spec.md` | **the device**: chip topology, renderer budget, display, input, audio, power, mechanical, certification |
| `docs/39-building-a-game.md` | **how to build a cart**: rooms, tracks, events, doors, sight, multiplayer, saves, determinism, the pitfalls in order |
| `docs/41-tracked-voices.md` | **engine and ambience**: a voice you retune instead of retriggering, exponential glide, why it is stolen last |
| `docs/42-asset-audit.md` | **what is real and what is a stand-in**: six carts, every asset, md5 and colour-count evidence |
| `docs/43-stand-ins.md` | **how a cart says "temporary"**: the `.placeholder.` convention, the `stand_in=` manifest line, `validate --shipping` |
| `docs/44-authoring-music.md` | **music as text**: the `.notes` notation, `tools/mktheme.py`, and the measured state of playback |
| `docs/45-gyro.md` | **motion**: bias, temperature, calibration, the complementary filter, and the three uses (aim, steer, fly) |
| `docs/46-settings.md` | **settings**: the two homes (save vs firmware config), the 16-byte record, and which one wins |
| `docs/47-music.md` | **music**: the sequencer, the two bugs that made a cart's theme silent, and the mix level |
| `docs/48-ungated-3d.md` | **the 3D gate, removed**: what the P4 measurement can and cannot change |
| `docs/49-camera.md` | **camera**: the axes, the projection algebra, and how a game uses it |
| `docs/50-culling.md` | **draw distance as a count**: why the far plane is an output and the pop is gone |
| `docs/51-3d-renderer.md` | **the 3D layer**: three passes, what is exact, and the three bugs the picture found |
| `docs/52-palettes.md` | **palettes are data**: eight materials, one texture, and the test that lied |
| `docs/53-occlusion.md` | **what a wall hides is not an object**: spans, per-column depth, and a ray that was not unit length |

| `docs/25-cyd-display-profiles.md` | CYD variants A-H, the flash-time display probe, what each panel can and cannot do |
| `docs/26-shoulder-pcb.md` | donor shoulder-button satellites, measured from one photograph |
| `docs/27-breadboard-build.md` | the bench rig: one-sheet wiring and bring-up order |
| `docs/hardware/` | drawing set (3-sheet breadboard schematic + its geometric checks), audio handoff, consolidation record |
| `docs/28-console-pcb-baseline.md` | **the console PCB baseline**: parts, nets, power, I2C map, pin map, stackup, open items |
| `hardware/pcb/` | the generator behind it: netlist, BOM, CPL, DXF, review sheets |

License: Apache-2.0 (`LICENSE`, `NOTICE`).
