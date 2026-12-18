# 16 — mosaic-flash

`mosaic-flash` is the native counterpart of `web/flash-ui`. Same model — one ROM per
chip, built from selected modules — but it runs from a terminal, has no runtime
dependency, and does the one thing a browser cannot: open a serial port and write.

```sh
cmake -B build && cmake --build build          # builds mosaic, mosaic-flash, tests
build/mosaic-flash ports --probe
build/mosaic-flash pack game.mrom --chip p4 --node 1 --rom-id 0xdb974429 \
                  --seg 0x0:bootloader.bin --seg 0x8000:app.bin
build/mosaic-flash flash game.mrom --port /dev/ttyACM0 --baud 460800
```

## What it reports, and what it refuses to guess

`ports` lists USB serial devices with VID/PID, description and serial number.
`--probe` opens each one and asks two questions: does Mosaic firmware answer the
`MS?` handshake, and if not, does the ROM loader sync. The result is one of
`mosaic`, `rom-loader`, `bridge`, `foreign`, `unknown` — a bridge (CH340, CP210x,
FTDI) means the chip behind it is unidentified, and the tool says so instead of
inventing a target.

## .mrom

One file that answers "what goes where", so a download cannot be half-right:

| Field | Size | Meaning |
|---|---|---|
| magic | 6 | `MSROM1` |
| version | 2 | 1 |
| header length | 2 | 48 |
| chip | 16 | `esp32-p4`, `esp32s3`, … |
| node | 1 | the id compiled into the ROM |
| rom id | 4 | the composition id `ms build` prints |
| segments | 2 | count |
| segment table | 40 × n | flash offset, size, CRC32, file offset, name |
| payloads | — | 16-byte aligned blobs |

`inspect` prints the whole thing without touching a port. `pack` builds it and
rejects overlapping segments, unaligned offsets and missing files.

## Writing

1. `FLASH_BEGIN` erases the span and declares the block count.
2. `FLASH_DATA` in 4 KB blocks, 16-byte padded.
3. `FLASH_END`, then `SPI_FLASH_MD5` per segment.
4. The MD5 the chip returns is compared with a local hash of the file. A mismatch
   is exit code 3, not a warning.

A segment whose CRC does not match the header is refused **before** the first
erase — a truncated download never erases a working console.

## Tests

`mosaic_flash_test` covers SLIP escaping, the packet checksum, CRC32 and MD5
against known vectors, container rejection (bad magic, truncation, overlap,
CRC), and a full write-then-verify against a simulated chip — a pty that answers
the loader protocol, built only for tests. The simulation proves the host side
is self-consistent; it cannot prove conformance to Espressif's ROM, which needs
hardware. The Windows path (Win32 comm API, SetupAPI enumeration) is written but
has not been compiled in this environment — no mingw or MSVC here.

## Build — compile to order

`pack` still exists for a `.mrom` someone else built. `build` is the path that
means nobody has to install ESP-IDF:

```sh
mosaic-flash build --chip esp32s3 --modules core.vm,display.ppu16 --node 3
mosaic-flash build -o p4.mrom --chip esp32p4 --modules core.vm --provision
```

What it does, in order:

1. **Resolves the tree** by walking up for `modules/` and `ports/esp32`.
2. **Checks the selection** against `modules/<id>/module.json`: an unknown id is
   `E_UNKNOWN_MODULE`, a module that does not list this chip is
   `E_CHIP_INELIGIBLE`. Both refuse before a compiler starts.
   Without `-o` the file is named `<chip>-<rom-id>.mrom` in the current
   directory, so the one-line command above works as written.

3. **Finds ESP-IDF** in `MOSAIC_IDF_PATH`, `IDF_PATH`, or `~/.mosaic/idf/current`.
   With `--provision` it clones `MOSAIC_IDF_BRANCH` (default `v5.4.1`) into
   `~/.mosaic/idf/`, runs that version's `install.sh` for the target, and points
   `current` at it. Without one it says so instead of failing deep in cmake.
4. **Generates a project per chip** in `build/fw/proj-<chip>` with
   `EXTRA_COMPONENT_DIRS` at `ports/`, and builds into
   `build/fw/<chip>-<rom-id>` — the cache key is the composition, so the same
   module set rebuilds incrementally and a changed set gets its own directory.
5. **Reads offsets from `<build>/flash_args`** — the file ESP-IDF itself writes
   for `idf.py flash`. Offsets are never assumed here; a bootloader at 0x0 on
   one target and 0x1000 on another is the build's business, not ours.
6. **Packs the `.mrom`** and writes `<out>.build.json` beside it with the chip,
   node, rom id, module list, IDF version and segment table.

`rom_id` is an FNV-1a over the sorted module list and the chip: the same
composition always yields the same id, module order does not matter, and a
different chip is a different id.

`-DMS_MODULES=` is passed into the component, so `ports/esp32` can guard code
per module (`MS_MODULE_<ID>` defines). The selection is therefore also a
compile-time fact, not a runtime lookup.

## Boards and `go`

```sh
mosaic-flash boards add --name kitchen --chip esp32s3 --modules core.vm,display.ppu16 --port /dev/wchusbserial
mosaic-flash boards ls
mosaic-flash go --board kitchen
```

The registry is a text file at `$MOSAIC_HOME/boards` (default `~/.mosaic/boards`),
so it diffs, survives a replug on a different port (re-adding the same name
edits the record instead of creating a second one), and needs no parser
dependency. `go` builds to `~/.mosaic/images/<board>-<rom_id>.mrom`, records it,
and flashes.

## What is proven, and what is not

`mosaic_build_test` runs the whole path against a fake IDF tree — same
`idf.py`-shaped entry point, a `flash_args` it writes itself, real binaries on
disk. It proves: eligibility refusals, offsets taken from `flash_args`, payload
sizes, the rom-id rules, byte-identical rebuilds, root discovery, and registry
persistence across "restarts".

It does **not** prove that a real `idf.py` build succeeds on a real toolchain:
there is no ESP-IDF in the build environment, so `--provision` and real
per-target offsets still need an integration run on a machine with network
access. The Windows backend now invokes the installed IDF through native
`cmd.exe`, `export.bat`, and `tools\\idf.py`; provisioning uses `install.bat`
and records the managed path in `%USERPROFILE%\\.mosaic\\idf\\current.txt`.
The same fake-IDF test runs on Windows, but that is not a substitute for an
actual board build or flash.

## Probe the panel, not just the flasher

`ports --probe` identifies the *flasher* side of the link. It cannot tell you which
panel sits behind it: an ILI9341 and an ST7789V accept identical wiring and produce
different pictures. The display probe — `mosaic.cyd.probe/1` on UART0 at 115200,
cached in NVS, `mosaic run --reprobe` to force it after a board swap — is specified
in `docs/25-cyd-display-profiles.md`.
