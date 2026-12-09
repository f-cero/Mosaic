# BUG — compose pan-INTRA payload corrupt: header claims 1200 ops, payload carries 4

**Reporter:** Star Bunny 32 session, 2026-12-09. **Blocks:** the entire intro
movie — every `mosaic video compose` output decodes as scrambled tiles.

## Minimal repro (10 commands, deterministic)

```
magick -size 320x240 xc:black red_test.png
magick red_test.png -fill red -draw "rectangle 100,80 220,160" red_test.png
mosaic video compose tred.mvj --out tred.mvid        # tred.mvj: 1 pan shot of red_test.png
mosaic video frames tred.mvid --out out/             # decoded frame 5 center = BLACK, expected RED
```

Same image through the encode path (`mosaic video encode --input red_test.png`)
decodes CORRECT (center = pure red). Bug is isolated to the compose chain:
`cmd_compose` → `ms_convert_level` → `mvid_enc_source_map` → `mvid_enc_pan` INTRA.

## Evidence (container dump of tred.mvid, first frame)

- frame header: type INTRA, **ops field = 1200**, tiles = 7
- palette block: [0x0000, 0x0000, 0xF800] (red at index 2 — correct)
- tile defs: 7, slot 2 contains the red/black square pattern (correct)
- payload op list: **only 4 entries, all `0x2222`** — that value is the tile
  BYTES (nibbles of index 2) being read as map ops: the ops payload region
  overlaps/misreads the tile-def region. Payload length does not match the
  header's op count.

## Root-cause hypothesis (strong, unverified)

Stride mismatch. `ms_convert_level` returns a map with **pow2 stride**
(320×240 image → tw=40, padded pw=64). `cmd_compose` repacks into
`pmap[y*max_lw + x]` and passes logical dims — that part looks right. But
`mvid_enc_pan`'s INTRA path emits `no = src_w * src_h` ops while the payload
length bookkeeping (`emit_frame_slots` plen, or the `cells/entries` static
buffers) disagrees for **non-pow2 logical widths**.

**Why the unit test never caught it:** `test_video.c`'s pan test uses a
48×30 map — **48 is already a power of two**, so pw == lw and the stride bug
is invisible. Add a 40-wide (non-pow2) pan case to `test_video.c` with a
COLOR assertion (decode and check pixels, not just map-entry identity).

## Acceptance

1. Red-square repro decodes with a red square at (100,80)-(220,160).
2. `test_video.c` gains a non-pow2-width pan case asserting decoded COLORS.
3. A two-shot compose with different image sizes (320×240 then 512×240)
   decodes both shots correctly.
