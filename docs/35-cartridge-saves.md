# 35 — Cartridge saves

*A save is a small block of bytes with two copies of every slot, a CRC on each,
and an identity stamped in the header. Nothing here is clever; everything here is
about what happens when the power goes out mid-write.*

## The image

One layout, two homes. The bytes are identical whether they sit in a cartridge's
SRAM, in the console's flash, in a `.msav` file on a PC, or in AI Drive. What
differs is the **binding**:

| Home | Bound to | A rebuild of the cart |
|---|---|---|
| `MS_SAVE_LOC_CART` | dev + app + this build's `cart_crc` | is a new cart: its SRAM is new too |
| `MS_SAVE_LOC_CONSOLE` | dev + app | keeps working — the memory-card model |

Identity is a developer key (`dev=`), which namespaces a studio, plus a save id
(`save_id=`), which names the **save, not the game**. A trilogy that wants one
continuous save declares the same `save_id` in all three titles. A sequel that
keeps its own save but imports the predecessor's declares
`save_reads=<predecessor id>` — read-only access to that one save and nothing else.

Default size is 8192 bytes, four slots, which is the whole budget: the platform
never hands a cartridge more than 8 KiB.

v3 adds one block to the header and moves nothing else: two 32-byte preference
records at offset 24, before the slots. They cost 64 bytes of the image — about
eight bytes of stride per copy — and no slot. The record, its commit word and the
precedence between the cart and the console are `docs/46`'s subject; a v2 image
still opens, still reads and writes its slots, and answers
`MS_SAVE_E_PREFVER` for preferences rather than writing through a layout it does
not have.

## Header (v3, little-endian)

```
0   u32  'MOS1'
4   u16  version = 2
6   u16  image size in bytes
8   u8   slots (1..8)
9   u8   location (1 console, 2 cart)
10  u16  flags
12  u32  app_id       (save_id)
16  u32  dev_id       (dev)
20  u32  cart_crc     (only enforced for the cart home)
24  pref[0..1]        32-byte preference records, double-buffered (PLAT-024)
88  copy[slot*2 + which], fixed stride
```

Each copy record:

```
0   u32  'SLT1'
4   u32  seq                 newest valid copy wins
8   u16  body length
10  u16  crc16(body)
12  u8   name[12]
24  u16  body format         the game's business; core never interprets it
26  u16  0
28  u64  tag                 SipHash-2-4 over the first 28 bytes + body
36  u16  hcrc                crc16 of the first 36 bytes — the commit word
38  u16  0
40  body
```

`tag` is keyed by `dev_key=` (via `ms_mac_key`, which expands the string into 16
bytes). It is not DRM and it is not a signature: it stops a hex editor from
producing a file that reads back as valid, and that is all it claims. A cartridge
with no `dev_key` gets the zero key, and says so.

## Why two copies

`hcrc` is written **last**. A write targets the copy with the lower `seq`, never
the live one, so at every instant at least one copy is either complete or about
to be superseded. Reading a slot means "pick the highest-seq copy that passes its
checks"; a slot whose live copy is torn falls back to the older one and reports
`MS_SAVE_F_FELLBACK | MS_SAVE_F_TORN`, which is information the shell can show
rather than an error it must swallow.

The claim that matters is the one nobody can get from reading the code, so
`tools/save_test.c` measures it: it builds the image before a write and after it,
then reconstructs **every** "the power died after N bytes" image across the
write's entire footprint — 1086 possible interruptions for a body of 30 bytes,
70 for a first-ever save, 38 for an erase — and requires each one to read as the
old body, the new body, or empty. Not 1000 of 1086: all of them.

One honest exception: if a slot was **never** written and the very first save is
interrupted, there is nothing to fall back to. That case is reported (an explicit
refusal), not recovered — never handed back as a body.

## What the tests cover

`tools/save_test.c`, 19 checks:

- 8 KiB / 4 slots contract, format, write/read round trip, freshness
- a fresh open over the same bytes reads back (`power cycle`)
- six successive writes always read back the newest
- one damaged copy falls back to the other and flags it; two damaged copies is an
  error, never a guess
- erase empties one slot and nothing else
- **the three torn-write sweeps above**
- a body over the slot's capacity is refused, not truncated
- identity: wrong developer, wrong title, and a granted `save_reads` lineage that
  opens read-only and refuses writes
- a rebuild invalidates cart-bound SRAM but not a console save
- raw inspection opens a foreign image read-only, without its key
- the two-home store answers with the newest copy and says which home it used
- bundle export/import round trip, and a tampered bundle is refused
- a v1 image still reads, is flagged legacy, and refuses writes (there is no
  in-place v2 upgrade: the v2 header is 10 bytes larger and every record 12, so a
  promotion needs a second buffer — `mosaic save init` rewrites from the identity
  the caller supplies, which is the only place that identity is known)
- a slot past the end is refused

## The command

```
mosaic save init  FILE [--bytes N] [--slots N] [--dev NAME] [--save-id NAME]
                        [--dev-key KEY] [--cart-crc HEX] [--loc console|cart]
mosaic save info  FILE          identity, size, slots, legacy flag
mosaic save list  FILE          one line per slot
mosaic save read  FILE SLOT [OUT]
mosaic save write FILE SLOT NAME BODY
mosaic save erase FILE SLOT
mosaic save dump  FILE          header and per-copy detail
mosaic save export FILE BUNDLE  .msv transfer bundle
mosaic save import FILE BUNDLE
mosaic save verify FILE
```

The write verbs read the identity back out of the image, so the caller does not
retype what the file already says. The MAC key is the one thing an image
deliberately does not store, so a signed image needs `--dev-key` on every verb.

## What is not done

- **The cart runtime is wired (docs/59).** A `save=` line in the project becomes
  the kind-15 asset plus `dev=`/`save_id=` identity in the manifest; the VM's
  `SAVEWR`/`SAVELD` move `globals[0..count)` to and from a slot;
  `ms_game_bind_save` hands the game a store and `mosaic run --save FILE` opens
  the image with the cart's identity and flushes it after the last frame;
  `mosaic save init FILE --cart CART` builds the matching image. Still open:
  the raw verbs (`list`/`read`) print `fmt --` because the fmt word is only
  trusted after the MAC check (the verified store path reads fmt 1), and where
  the image lives on hardware is still PLAT-016.
- **No battery-backed SRAM on the breadboard.** The console's home is the ESP32's
  NVS (PLAT-016), which is flash with wear levelling; the image is written whole,
  so a power cut during a flash erase relies on the same two-copy argument, but it
  has not been measured on hardware.
- `MS_SAVE_BYTES_MAX` is 65532 so a console home could be larger than a cartridge
  home. Nothing uses that yet, and a cart may not declare more than 8 KiB: the
  kind-15 validator enforces the cartridge budget, not the format's ceiling.
