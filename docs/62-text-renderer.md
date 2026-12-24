# 62 · The bitmap text renderer (PLAT-085)

> **Extended by PLAT-086 → docs/63** (cart fonts, SVG import, faces at 8/16/24/32 px,
> outline/bold/wave/scroll, measured cost). Two things here changed since: the map
> entry is now tile (13 bits) | slot << 13, and the map is 64x32 x 2 B = 4 KiB
> (this document said 2 KB — a slip). Everything else below still holds.

Every game has text the engine could not draw: Current Conflict's ammo and
squad names, Open House's phrase chat, Starfall's score, the radial's labels
(docs/61 closed with "no font" as its first open item). The ask was simply: *a
text renderer — an engine font and a plane a cart can write to*.

That is `core/src/ms_text.c` + `ms_font8x8.c`, the `ppu->text` plane, six VM
opcodes and six graph nodes. The font ships in the engine; the cart writes
characters; the PPU composites them.

## The model

- **One plane, 40x30 cells of 8x8 px** — exactly 320x240 (20x15 on QFA). It is a
  third tile layer inside the PPU (`ms_bg_t text`), not a sprite trick: text
  costs zero OAM entries and has no 128-sprite ceiling.
- **The grid is the map.** `ms_text_t.map` is 64x32 SNES map entries (power of
  two for the PPU's mask, 2 KB); an entry is glyph tile | slot << 10. Writing a
  character is one array store. Tile 0 is the space glyph (all transparent), so
  a cleared grid draws nothing and `memset` is `clear`.
- **The font**: `font8x8_basic` — the public-domain 8x8 table the Studio
  already used (Daniel Hepper, after Marcel Sondaar's IBM VGA font) — baked by
  `tools/gen_font.py` into 2bpp tiles, ASCII 32..127. Two variants: plain
  (index 1 = ink) and shadow (index 1 = ink, index 2 = the 1-px drop shadow,
  placed where the glyph is empty and the pixel up-left is ink). Tiles 0..95
  plain, 96..191 shadow: 3 KB of flash, no RAM.
- **Colour is a palette group, not a colour.** A cell carries slot 0..7; ink is
  `pal_bg[slot*4 + 1]`, shadow `pal_bg[slot*4 + 2]`, index 0 transparent. Eight
  4-colour slots in the background palette — the SNES-era text budget. The same
  slot can be re-pointed between frames for a flash or a fade.
- **Priority is the sprite scale (0 front .. 3 back).** The plane is composited
  after `bg[0]`/`bg[1]` and before OAM: it is always over every tile layer, and
  a sprite of the same priority draws on top of it. HUD text at priority 0 sits
  under nothing but a priority-0 sprite; a prompt at priority 3 sits under every
  sprite and still over the playfield.
- **Off costs nothing.** The plane is disabled until the first glyph is
  written; `ms_text_clear` turns it off again. `ms_text_sync` (called every
  frame by `ms_game_update`) copies enabled/priority/map to the PPU.

## What a cart calls

`ms_game_load` binds the plane (`ms_text_init` + `ms_text_bind`), so a cart
needs no manifest record.

| opcode | form | action |
|---|---|---|
| `TXTCLR` | RRR | blank the grid, cursor home, plane off |
| `TXTCUR a,b` | RRR | cursor to cell (a>>16, b>>16) — 16.16 like every register |
| `TXTCOL imm` | RI | palette group 0..7 for cells written next |
| `TXTSHD imm` | RI | 1 = shadow glyphs, 0 = plain |
| `TXTPUT len,chars…` | variable | write `len` chars at the cursor; 2+len bytes padded to 4 **from the opcode** — the handler advances pc itself |
| `TXTNUM a,digits` | RRI | print register a (16.16) in decimal, zero-padded to `digits` (0 = natural width) |

`ms_text_putc` semantics the opcodes share: `\n` returns to column 0 of the
next row; the cursor wraps at column 40; writing past the last cell is dropped
(the cursor sticks at column 40); a character without a glyph is drawn as `?`.

| graph node | form | emits |
|---|---|---|
| `txtclr` | statement | `TXTCLR` |
| `txtcol slot=N` | statement | `TXTCOL N` |
| `txtshadow on=0\|1` | statement | `TXTSHD` |
| `txtcur x=C y=R` | statement | `TXTCUR` (cells, not pixels) |
| `txtstr text="HELLO"` | statement | `TXTPUT` — the node parser now accepts "quoted values", so a string can hold spaces |
| `txtnum value=<leaf> digits=N` | statement | `TXTNUM` — link a value leaf, or give `value=` |

### Using it in a cart

A HUD line that redraws every frame (the probe project):

    entity g main
    node 1 update 40 40
    node 2 txtclr 200 40
    node 3 txtcol 200 100 slot=2
    node 4 txtcur 200 160 x=2 y=1
    node 5 txtstr 400 40 text="SCORE "
    node 6 txtnum 400 100 value=1234 digits=6
    node 7 txtcur 400 160 x=2 y=3
    node 8 txtstr 400 220 text="PRESS START"
    link 1.next 2.in
    link 2.next 3.in
    link 3.next 4.in
    link 4.next 5.in
    link 5.next 6.in
    link 6.next 7.in
    link 7.next 8.in

The C-level API is the same set as functions: `ms_text_init/clear/cursor/
set_slot/set_shadow/set_priority/putc/puts/num/hex`.

## How the PPU draws it

`ms_ppu_render` calls `bg_scanline` three times per scanline: `bg[1]`, `bg[0]`
(base rank 4), then `ppu->text` with layer -1 and base rank 0. `bg_scanline`
is now `(ppu, const ms_bg_t *bg, int layer, int base_rank, ...)`: `layer >= 0`
selects the affine matrix path; `layer < 0` is the text plane. The 2bpp branch
of `tile_px` and `ms_bg_pal_index` was already there — the text plane is a
plain 2bpp tile layer as far as the PPU is concerned. `stat_bg_px` counts it
when enabled. A cleared cell is transparent (index 0), never a tile: the text
plane has no background fill of its own.

## What was verified (2026-12-24)

`tools/text_test.c` (`mosaic_text`, 22 checks): the font table (192 tiles,
94/94 printable glyphs 33..126 carry ink, space blank, the shadow font's
index-2 pattern derived from up-left ink); init/clear; glyph tile = code-32
(+96 with shadow); cursor advance, newline, wrap at column 39, drop past the
last cell, `?` for a missing glyph; slot bits 10..12; priority clamp;
`ms_text_num` ('1234', '42', '-0007', '000001234') and hex ('BEEF', '0005',
'ABCDEF'); and through the real PPU, pixel for pixel: a cell rendered against
the font tile (64/64 pixels, 28 ink, 0 off), slot 1 recolouring ink (33 px) and
shadow (18 px), text over a 4bpp tile layer at priority 3, sprite-over-text at
equal priority (0 ink vs 33 sprite px) and text-over-sprite at 0 vs 1 (33 vs
0), and the cleared plane leaving the backdrop. VM seam: `TXTCUR (4,1)`,
`TXTCOL 2`, `TXTPUT "HI\nOK"`, `TXTNUM 1234,6` -> cells `H I` at (4,1), `O K`
at (0..1,2) and `1234` at (2..5,2), all slot 2, shadow glyphs; a `TXTCLR`
program then blanks the grid and disables the plane while the slot survives.

Cart probe (`/tmp/probe/textprobe.mpj` -> 435-byte cart, graph only, no sheets,
cyan backdrop): `mosaic run --shot 2=...png` shows **SCORE 001234** at cell
(2,1) and **PRESS START** at (2,3) drawn by the VM — see `text-probe.png`.
(An unquoted `text=PRESS` also builds: 427 bytes, the string is just "PRESS".)

Demo: `tools/text_demo.c` (300 frames, 320x240): 8 palette slots, the pangram
with shadow on and off, a ticking score/frame counter, a blinking prompt over a
scrolling 4bpp background, and two 16x16 sprites — priority 1 passing under the
text, priority 0 passing over it. `text-demo.mp4` (60 fps) and the 2x2 contact
sheet.

## What is not done

- **Scaling / big text**: 8x8 only; a 16x16 title face needs a second font or a
  2x map (flip bits alone cannot scale).
- **A cart-supplied font**: glyphs are the engine's; `ms_text_bind` points the
  plane at `ms_font_tiles`. A custom tileset is a pointer swap away but has no
  manifest key.
- **Proportional widths**: every cell is 8 px; 'i' takes the same room as 'W'.
- **Radial labels**: PLAT-063's ring still draws icons only; a `labels=` record
  can now use this font — not wired yet.
- **Clipping windows / word wrap**: only the hard 40-column wrap and the
  screen edges.
