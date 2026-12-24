# 59 — Saves in a cart (PLAT-031, the runtime half)

The format, the CLI and the torn-write sweeps landed on 2026-12-22 (`docs/35`).
What was missing was the last mile a game actually touches: a cart declaring
what it wants, a program reading and writing it, and a host that opens the
image with the right identity and persists it. That mile is this pass.

## What a cart declares

Four lines in the project, and the builder turns them into data:

    save=8192 4 console          bytes, slots, home (console | cart | both)
    dev=Seven Arms               the studio; defaults to author
    save_id=tower                the SAVE, not the game; defaults to title
    dev_key=... , save_reads=... only when a cart signs its records or links

`save=` becomes the four-byte kind-15 asset the validator already knew
(`u16 bytes | u8 slots | u8 where`). `dev`, `save_id`, `dev_key` and
`save_reads` ride in the manifest, where `ms_save_cfg_from_cart` reads them. No
new format was added: this is the declaration PLAT-031 built and nobody used.
The four demos that were waiting — current-conflict, full-send, open-house,
unbalanced — now carry `save=8192 4 console`.

## The two opcodes

    SAVEWR dst, slot, count     write globals[0..count) to slot
    SAVELD dst, slot, count     load a slot back into globals[0..count)

RRR form. `slot` and `count` are registers holding integers in 16.16, read the
way CELLSET reads a cell coordinate. The payload is the VM's globals block, one
little-endian 32-bit word per global: the same 256 words a cart already keeps
with STOREG/LOADG. `count` is capped at 256 (1024 bytes; at the default 8 KiB /
4 slots a slot holds 973, so an oversized request is MS_SAVE_E_BODY).

`dst` is the words moved on success (0..count) or the ms_save error code:

| dst | meaning |
|---|---|
| 0..count | words transferred |
| -16 MS_SAVE_E_NOSTORE | no store attached: this console has no save memory |
| -6 MS_SAVE_E_EMPTY | SAVELD of a slot nothing was written to |
| -8 MS_SAVE_E_BODY | block larger than the slot's body |
| -7 MS_SAVE_E_SLOT | slot past the declared count |
| -12 MS_SAVE_E_RO | image opened read-only (linked or raw) |
| -1 MS_SAVE_E_PARAM | SAVEWR with count 0 |

The record SAVEWR writes is fmt 1 (`MS_SAVE_FMT_VM`), name `state`. A shorter
SAVELD than the record stops at `count` words and leaves the rest of the globals
alone; that is how a game adds a field to a save without losing the old one.

## The graph nodes

A `.mpj` graph could not read or write a global, so four node types came with
the opcodes:

| node | form | meaning |
|---|---|---|
| `savewr slot=0 count=4` | action or expression | the opcode; as a value it is the status, words or error |
| `saveld slot=0 count=4` | action or expression | the same |
| `global index=3` | expression | LOADG: reads globals[3] |
| `setglobal index=3 amount=42` | action | STOREG: writes globals[3] |

The expression forms are what let a graph ask "was there a save?" (`lt` the
status against 0) or branch on it. `global` and `setglobal` came because without
them a graph had no way to put anything into the globals the save carries.

## The host

    mosaic save init FILE --cart game.mcart    identity + home straight from the cart
    mosaic run game.mcart --save FILE          open by that identity, flush after the last frame

`mosaic run --save` opens the image with the cart's own identity (`dev_id`,
`app_id`, and `ms_cart_build_crc` — crc32 of the whole cart — when the cartridge
home is asked for) and binds it with `ms_game_bind_save`. A file that belongs to
another developer, title or build is refused by name, not written into. A
`SAVEWR` commits inside the image with the commit word last, so a power cut
before the flush leaves the previous copy authoritative. With no `--save` the
run says the cart declares a save and has none; the opcodes answer
MS_SAVE_E_NOSTORE. On hardware the same bytes go to the device's store
(PLAT-016 NVS), which is still unmeasured.

`ms_game_t` carries `ms_save_store_t *save` (borrowed; the host owns the image)
and a `save_dirty` flag the host reads to decide the flush.

## Two defects found on the way

1. **RET with an empty stack stopped nothing.** The compiler writes RET at the
   end of every handler and docs/03 says a frame "runs until WAIT, RET or
   budget". The VM instead did `alive = 0; continue`, so the interpreter ran on
   past the terminator into the next handler, and off the end of a program it
   errored "pc out of range" — a probe cart that merely did `start: saveld;
   return` died that way. Fixed: an empty-stack RET returns from the frame and
   leaves the entity alive; DESTROY still ends an entity. `star-bunny-32` still
   runs 40 frames clean and ctest is 24/24.
2. **LDI is a raw integer, not 16.16.** The save nodes first emitted
   `LDI r13, count` and the opcode read `reg >> 16` — the probe saved count 0
   and returned E_PARAM every frame until the emission became `LDI32 r, n << 16`.
   (CELLSET has the same convention and is reached only from hand-assembled
   bytecode.) The same emission pattern was in the `playsfx` node: it loaded
   prog and note with LDI into registers PLAYSFX reads as 16.16, so a
   graph-triggered effect asked for program 0 note 0. **Fixed 2026-12-24
   (PLAT-084)**: `eldi32(e, 9, prog << 16)` / `eldi32(e, 10, note << 16)`.
   Before the fix, two carts differing only in `note=` (72 vs 48) produced
   byte-identical audio energy; after, they differ. `tests/playsfx_node.py`
   (ctest `mosaic_playsfx_node`) is the guard.

## Verified

`tools/save_test.c` gained nine checks over a real store: unbound write is
E_NOSTORE, SAVEWR reports 4 words and sets dirty, the record is fmt 1 / name
state / little-endian globals, SAVELD restores them, a shorter SAVELD leaves
the tail alone, an empty slot is E_EMPTY, count 0 is E_PARAM and 300 is E_BODY,
slot 9 is E_SLOT. ctest 24/24.

End to end, a 462-byte probe cart (`start: saveld`, `A: setglobal 42; savewr`):

    mosaic save init p.msav --cart probe.mcart
      p.msav: 1024 bytes, 2 slots, dev a034b9d9, app 7de2adb1, console home
    mosaic run probe.mcart --save p.msav --jump --frames 30
      save: p.msav updated
    mosaic save list p.msav
      slot 0  state  full  16 bytes  fmt --  seq 1     ; raw open: fmt not verifiable, shown --
    mosaic save read p.msav 0
      00 00 2a 00 00 00 00 00 00 00 00 00 00 00 00 00      ; globals[0] = 42.0
    mosaic run probe.mcart --save p.msav --frames 30       ; no press
      save: p.msav unchanged

A foreign image (`--dev SomeoneElse`) is refused: "save belongs to another
developer"; a run without `--save` prints the notice and continues.

## What this does not claim

- `mosaic save list`/`read` print `fmt --`: those verbs open the image raw (no
  identity, no MAC key), and the fmt word sits inside the MAC-covered header,
  so rec_state refuses to report it until the tag is checked — the verified
  path (`mosaic run --save`, the store bind) reads fmt 1. The write was never
  wrong; the raw verbs now say `--` instead of a `0` that read like a value.
- No cartridge-home image was exercised end to end — the probe declares
  `console`. The cart home binds to the build crc and is covered by the format
  tests, not by a run.
- The device NVS home (PLAT-016) is unmeasured on hardware.
- The VM's surface is one record per slot; a game that wants named records or
  its own fmt uses the existing `mosaic save write` / C API.
