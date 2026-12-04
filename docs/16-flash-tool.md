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
