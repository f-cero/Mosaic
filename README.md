# Mosaic Suite

Tooling for consoles built on [Mosaic](https://github.com/f-cero/Mosaic): a partitionable
firmware, a drag-and-drop flasher, and the interface/theme format that draws the home screen
through PPU-16.

Three parts, one data model:

| Part | What it is | State |
|---|---|---|
| `spec/` | Normative format specs: block manifest, link contract, `interface.json`, `theme16` | this repo |
| `packages/core` | Zero-dependency JS: layout solver, theme validator/packer, flash planner | working, tested |
| `apps/flash-ui` | Drag-and-drop layout + flash UI, self-contained build | working, no serial yet |
| `apps/theme` | Theme editor/preview (roadmap) | not started |

## Why the layout is data, not code

An ESP32 cannot load and relocate arbitrary code from a partition the way a PC loads a shared
library: applications are linked at fixed addresses and execute in place. So "move this block to
that chip" cannot mean shipping a differently-linked binary per arrangement — that is a rebuild
per drag, and a toolchain on the user's machine.

Instead each chip carries one **union firmware** for its release: every block eligible for that
chip, compiled in, plus a registry table. The **layout** — which blocks are active on which chip —
is a 200-byte descriptor with a CRC, written to an A/B partition. Drag and drop edits the
descriptor; flashing it takes about a second. A firmware reflash is only needed when a block is
new to that chip's release.

## Quick start

```sh
node packages/core/bin/msflash.mjs validate examples/layouts/reference.json
node packages/core/bin/msflash.mjs plan     examples/layouts/reference.json
node packages/core/bin/msflash.mjs theme check examples/themes/orbit
node tools/build-ui.mjs          # writes apps/flash-ui/dist/msflash.html
node packages/core/test/run.mjs  # all tests
```

## Licence

Apache-2.0, matching Mosaic, ESP-PPU and midicore.
