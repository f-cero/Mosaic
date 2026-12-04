# 13 — Firmware modules and per-chip builds

A console ROM is **built, not configured**. The assembler reads a selection, resolves it
against the module catalogue, and emits one ESP-IDF project per chip containing only the
modules that chip runs. There is no union image and no runtime relocation: an ESP32 executes
in place from fixed addresses, so "which modules" is decided at link time.

## Module manifest

`modules/<id>/module.json`:

```json
{
  "id": "sensor.bme280",
  "kind": "sensor",
  "chips": ["s3", "p4", "cyd"],
  "flash": 6, "ram": 0.9,
  "provides": ["env.read"],
  "requires": ["bus.i2c0"],
  "buses": [{ "bus": "i2c0", "addr": "0x76" }],
  "urgency": [{ "op": "env.read", "deadline_ms": 5000, "class": "starvable" }]
}
```

`flash` and `ram` are kilobytes, and they are the only budget numbers the assembler trusts.
A module that declares a bus address makes that address unavailable to any other module on
the same chip — two devices at `0x76` on `i2c0` is `E_DUP_PROVIDER`, not a warning.

**Adding a module is a directory drop.** Copy it into `modules/`, and it appears in the
palette and the assembler with no tool change. The weather station (`sensor.bme280`) is the
worked example; a VR or GPS module follows the same shape.

## Kernel

Every chip carries the kernel regardless of selection: `bus.fabric`, `sched`, `time.tick`,
`mem.arena`, `log`, `power`, `panic` — 26 KB flash, 6 KB RAM, charged once per chip. The
kernel is what makes chips interchangeable; only the module set differs.

## Resolution rules

| Code | Meaning |
|---|---|
| `E_CHIP_UNKNOWN` / `E_DEVICE_UNLISTED` | chip or board device not in the board manifest |
| `E_CHIP_INELIGIBLE` | module does not list this chip |
| `E_DUP` / `E_DUP_PROVIDER` | same module twice, or two providers for one service/address |
| `E_REQUIRE_UNMET` / `E_NO_PATH` | a required service has no provider reachable on the bus |
| `E_FLASH` / `E_RAM` / `E_PSRAM` | budget exceeded on that chip |
| `E_PERIPHERAL` | more modules claim a pin/peripheral than the chip has |
| `E_EMPTY_DEVICE` | a chip selected with nothing to run |

Warnings never block a build: `W_OPTIONAL` (optional requirement unmet), `W_NO_PINMAP`,
`W_ORPHAN_DEVICE` (board device with no module), `W_NO_TRAFFIC` (provider nothing calls).
Buses are shareable — `i2c*` and `spi0`/`spi1` — everything else is exclusive by address.

## Output

`ms build selection.json -o out/` writes, per chip, `CMakeLists.txt`, `main/CMakeLists.txt`,
`main/generated/{ms_config.h,ms_modules.c,ms_routes.c,ms_proxy.c,ms_proxy.h}`,
`sdkconfig.fragment`, `BUILD.txt`. `ms_config.h` carries the node id, the ROM id and the
budgets; `ms_modules.c` is the static registry; `ms_proxy.c` holds only the proxies that chip
actually needs. Nothing else is compiled.
