# 10 — Blocks, placement, and the union firmware

Normative. Implementation: `packages/core/src/solver.js`.

## 10.1 What a block is

A **block** is one function of the console, compiled into a chip's firmware and selected at boot:

| Block | Provides | Default host |
|---|---|---|
| `core.vm` | `exec.tick`, `save.store` | P4 |
| `shell.ui` | `shell.home`, `ui.launch` | P4 |
| `storage.sd` | `fs.read`, `fs.write`, `fs.list` | P4 |
| `io.expander` | `input.pad`, `input.aux` | P4 |
| `display.ppu16` | `display.out`, `display.caps` | CYD |
| `audio.midicore` | `audio.sink`, `audio.synth` | CYD |
| `net.wifi` | `net.link`, `net.time` | CYD |

A block is **not** a dynamically loaded object. It is a struct in a registry table plus its
initialiser, tick function and message handler:

```c
typedef struct {
    const char *id;                 /* "display.ppu16"                          */
    const char *version;            /* semver, must match the manifest          */
    uint32_t    provides;           /* bitmask of MS_SVC_*                      */
    uint32_t    requires;           /* must be provided somewhere on the console*/
    int       (*init)(ms_block_ctx_t *);
    void      (*tick)(ms_block_ctx_t *, uint32_t frame);
    int       (*msg)(ms_block_ctx_t *, const ms_msg_t *);
    void      (*stop)(ms_block_ctx_t *);
    uint32_t    ram_bytes;          /* from the static arena, checked at init   */
} ms_block_reg_t;
```

`ms_block_ctx_t` carries the block's config blob (from `layout.bin`), its service handles
(function pointers or link routes), and its arena. Blocks never call each other directly; they call
**services**, which are either local function pointers or link routes. That indirection is the whole
trick: the same block source compiles unchanged whether its consumer is on its own chip or across
the UART.

## 10.2 Why one union image per chip

A monolith per *layout* cannot ship: the arrangement is a product of blocks and chips, and
rebuilding per arrangement needs the toolchain on the user's machine.

A block per *partition* with runtime loading cannot ship either: ESP32 apps link at fixed addresses
and execute in place; there is no MMU to map a partition into an address space, and RISC-V/Xtensa
relocation of an arbitrary ELF is not something to put in a handheld.

So: **one firmware per chip per release**, containing every block eligible for that chip. Size is
the constraint, and it is comfortable — the display block is ~40 KB, audio ~30 KB, the VM ~90 KB,
the shell ~60 KB. A P4 union image with all seven blocks is well under 1 MB in a 16 MB flash; a CYD
union with display + audio + net is under 400 KB in 4 MB.

The cost is honest: adding a *new* block to a chip, or updating one, means reflashing that chip's
firmware (seconds to a minute). Moving an existing block between chips means writing
`layout.bin` (~1 s).

## 10.3 The layout descriptor

`layout.bin`, version 1, little-endian, CRC-32 over everything but the last four bytes. 4 KB
partition, two copies (A/B), a 4-byte generation counter and CRC on each.

```
MLL1 | u16 ver | u16 flags | u32 gen | u16 device_count | u16 block_count
     | device[device_count]
     | binding[block_count]
     | u32 crc32
```

`device`: `u8 id_len, char id[], u8 chip, u8 block_count, u8 reserved[2], u32 flash_kb, u32 psram_kb`
`binding`: `u8 device, u8 block_index, u8 config_len, u8 flags, u16 config_off, char block_id[24]`

Config blobs follow, 4-byte aligned. A binding without a config blob has `config_len = 0`.

Writing protocol: erase the inactive copy, write, verify CRC by read-back, then write the
generation counter last. Boot picks the valid copy with the higher generation. A cut at any point
leaves the previous layout authoritative — the same A/B argument as `ms_save`, for the same reason.

If **both** copies fail CRC, the kernel starts the **factory layout**: `core.vm` + `display.ppu16` +
`io.expander` + the built-in shell theme, and shows a repair prompt. A console with a corrupt
layout still boots, still renders, and still lets you reflash over USB.

## 10.4 Manifest

Each block ships a JSON manifest (`blocks/<id>.json`) used by the solver, the flasher, and the
docs generator. Schema: `schema/block.schema.json`.

```json
{
  "id": "display.ppu16",
  "version": "1.0.0",
  "provides": ["display.out", "display.caps"],
  "requires": ["link.fabric"],
  "optional": ["audio.cue"],
  "chips": ["esp32", "esp32s3", "esp32p4"],
  "exclusive": ["display.out"],
  "memory": { "flash": 40960, "ram": 7900, "psram": 0 },
  "peripherals": ["spi0"],
  "link_rates": { "display_delta": 25700 },
  "config": { "mode": { "type": "enum", "values": ["text", "rich", "affine"], "default": "rich" } }
}
```

- `exclusive` names services of which the console may have exactly one provider. `display.out` is
  exclusive; `fs.read` is not (a cartridge filesystem could provide it alongside SD).
- `peripherals` are *logical* claims (`spi0`, `i2s0`, `sdmmc`, `i2c0`, `usb_hs`, `wifi`). The board
  profile maps them to pins, so a block stays portable and pin conflicts are a property of the
  board, not the block.
- `link_rates` are bytes/second that cross a link when this block is remote from its consumer.
  The solver uses them for the bandwidth check; the values here are measured or derived (see 20.4).
- `memory.flash` is the block's own code+rodata, used to size union images. `memory.ram` is its
  static arena request.

## 10.5 Solver rules

| Code | Severity | Rule |
|---|---|---|
| `E_NO_CORE` | error | exactly one `core.vm` must be placed |
| `E_MULTI_CORE` | error | a second `core.vm` |
| `E_BLOCK_UNKNOWN` | error | id not in the registry |
| `E_CHIP_UNKNOWN` | error | unknown chip id |
| `E_CHIP_INELIGIBLE` | error | block's `chips` excludes the device chip |
| `E_EXCLUSIVE_DUP` | error | two providers of an exclusive service |
| `E_REQUIRE_UNMET` | error | a `requires` service has no provider anywhere |
| `E_NO_PATH` | error | provider exists but no link path reaches it |
| `E_FLASH` | error | union image exceeds the device's flash budget |
| `E_RAM` | error | static arenas exceed RAM after the kernel reserve |
| `E_PSRAM` | error | block needs PSRAM the device lacks |
| `E_PERIPHERAL` | error | two blocks on one device claim the same peripheral |
| `E_EMPTY_DEVICE` | error | a declared device has no blocks |
| `W_LINK_HEADROOM` | warn | a link's estimated load exceeds 70 % of its capacity |
| `W_SINGLE_NODE` | warn | a device has blocks but no link |
| `W_NO_DISPLAY` | warn | no `display.out` provider (headless build) |
| `W_OPTIONAL_MISSING` | info | an `optional` service is unprovided |

Capacity: `baud / 10` bytes/s for UART (8N1), `spi_hz / 8` for SPI. Kernel reserve: 96 KB RAM on
P4, 64 KB on ESP32/S3/C6; 900 KB flash on P4, 700 KB elsewhere (bootloader, partitions, NVS,
layout A/B, factory assets).

## 10.6 Route table

The solver emits a route for every `requires` edge: `(service, from_device, to_device, transport,
hops)`. The flasher prints it and the firmware logs it at boot; a mismatch between the flashed
layout's routes and the routes negotiated by `HELLO` is a hard error, not a silent degradation.

Local services resolve to function pointers and cost a call. Remote ones cost a frame.
