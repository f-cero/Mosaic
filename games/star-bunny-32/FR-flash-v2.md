# FEATURE REQUEST — mosaic-flash v2: all-in-one firmware builder + device manager

**Reporter:** project director, 2026-12-07
**Blocks:** flashing current firmware to real hardware (CYD, ESP32-P4)
**Context:** open hardware architecture — Mosaic builds from "whatever parts
you have" (README), so the flash path must be per-device, not per-release.

## Current state (what exists)

- `mosaic-flash` 0.2.0 (tools/flash/, now wired into CMake as of ac2ddeb):
  ports/probe/pack/flash/verify/erase/reset/inspect. Writes a pre-built
  `.mrom`; verifies by chip-side MD5. Windows Win32/SetupAPI enumeration
  compiles and works.
- `mosaic-flash pack` assembles a `.mrom` from **pre-built** binaries
  (bootloader.bin / app.bin) that someone built out-of-band with ESP-IDF.
- `web/flash-ui/msflash.html`: Web Serial GUI, same model.
- Firmware itself: `ports/esp32/` is an ESP-IDF component. ESP-IDF is a
  separate, heavy install; CI does not build firmware; no prebuilt firmware
  ships in releases.

## The gap

The flash tool **cannot produce firmware** — it can only wrap and write
binaries made elsewhere. That forces every user to install ESP-IDF and drive
`idf.py` by hand, per board, per configuration. This defeats the open
hardware architecture: the whole point is "one ROM per chip, built from
selected modules," custom per target hardware. The director's instruction to
the owning agent was that the flash tool be a **standalone exe that builds
the individual console/engine modules into ROMs custom-made for the targeted
hardware** — that is not implemented.

## Requested feature set (v2)

### 1. Firmware compilation in-process ("compile to order")
- `mosaic-flash build --chip <target> ...` invokes the ESP-IDF build for
  `ports/esp32` (managed IDF install, downloaded on demand) and produces the
  bootloader/app/partition binaries without the user ever touching idf.py.
- Cache toolchains per IDF target (esp32, esp32s3, esp32-p4); incremental
  rebuilds when module selection or config changes.
- Determinism: same inputs → same bins (record IDF version/commit in the
  .mrom or a sidecar).

### 2. Board inventory + auto-detection
- `ports --probe` extended: when a Mosaic-firmware or rom-loader device is
  detected, offer **auto-install / auto-update** of the correct image for
  that chip.
- Persist a local board registry (add/remove/edit boards): node id, rom id,
  chip, port history, assigned modules, last flashed image + hash.
- Hot-plug awareness: enumerate on demand and on attach, warn when two
  boards share a node id.

### 3. Module configuration UI (and CLI parity)
- User selects engine modules per board (the `ms` suite's module registry:
  core.vm, display.ppu16, shell.ui, sensor.*, …) subject to chip eligibility
  and the solver's diagnostics (`tools/suite/src/solver.js` already computes
  eligibility/utilisation — reuse it; do not re-implement).
- Output per board: layout plan → module set → firmware bins → .mrom →
  flash, as one command (`mosaic-flash go --board cyd-livingroom`).
- GUI parity in `web/flash-ui`: board list, module checkboxes fed by the
  solver, flash/verify progress. Native GUI (SDL2 studio tab or Win32) is
  the requested end state: **standalone exe, no terminal, no browser
  requirement.**

### 4. ROM packaging rules already fixed by docs/16 — keep them
- One ROM per chip; segment CRCs verified before first erase; MD5 verified
  after write (exit 3 on mismatch); a truncated download never bricks a
  working console. v2 must preserve these invariants.

## Acceptance tests

1. On a machine with **no ESP-IDF installed**, `mosaic-flash build --chip
   esp32s3 --modules core.vm,display.ppu16` produces a flashable .mrom
   (toolchain auto-provisioned).
2. Plug in a CYD and a P4: `ports --probe` identifies both; `go --board`
   flashes each with its own module set; `verify` passes on both.
3. Adding a board in the GUI (name, chip, modules) persists across runs and
   survives replug on a different COM port.
4. Removing a module the chip can't support produces the solver's
   diagnostic, not a broken image.
5. All existing docs/16 refusal semantics still hold (CRC-before-erase,
   MD5-after-write).

## Notes

- `tools/flash/ms_sim.c` (simulated chip) is the right place to extend test
  coverage for the build path: mock the IDF toolchain, prove pack→flash→verify
  stays coherent as module sets change.
- The Windows sim gap (POSIX-only pty) should also be closed so the flash
  path is fully testable on the Windows dev machine.
