# BUG — compose pan-INTRA payload corrupt: header claims 1200 ops, payload carries 4

**Reporter:** Star Bunny 32 session, 2026-12-09. **Status: FIXED 2026-12-22.**
**Blocked:** the entire intro movie — every `mosaic video compose` output.

## What was actually wrong

The original report's evidence does not reproduce on the current tree. Re-running
the 10-command repro, the first frame's payload is complete and self-consistent:
`len=5078`, `ops=1200`, `tiles=8`, and `6 + 8*34 + 1200*4 = 5078` — the op count
in the header matches the bytes on disk, and the decoded frame puts pure red at
(160,120) inside the square and black outside. The "4 entries of `0x2222`" was a
dump artefact; that value is a tile's bytes, and the region it came from is tile
data, not the op list.

Two real defects were left, and the report's third acceptance item (two shots of
different sizes) is what exposed them:

### 1 · The first frame leaned on a palette the container writes last

An MVID container has **one** palette block, and `mvid_enc_write` fills it from
the palette in force at write time — for a multi-shot compose, the **last**
shot's. The first frame emitted `np = 0` palette bytes (its palette already
"matched" the encoder's idea of current), so it decoded with the header palette.

Measured, 320x240 red square then 512x240 blue one:

```
before   f00 center = (0, 0, 255)   shot 0 decoded in shot 1's colours
after    f00 center = (255, 0, 0)   shot 0 keeps its own palette
```

Fix: `emit_full_pal` — the first frame ships every palette entry, so no frame
depends on a header assembled after it.

### 2 · A new source map did not force a keyframe

`mvid_enc_source_map` set `pan_ready` but not `force_intra`. A pan frame carries
no ops, so a second shot's map would never be transmitted. It only worked by
accident, because `cmd_compose` happens to call `mvid_enc_palette` for every shot
after the first and *that* forces a keyframe — an API that is correct only for
one particular caller.

Fix: `mvid_enc_source_map` forces INTRA, the same way `mvid_enc_palette` does.

### Why the unit test never caught either

`test_video.c`'s pan test used a 48-wide map — **48 is already a power of two**,
so a padded stride and a logical stride are the same buffer. It also never
changed palettes inside a clip, and never handed the encoder a second source map.

## Fix, as accepted

| # | Acceptance | Evidence |
|---|---|---|
| 1 | Red-square repro decodes with a red square at (100,80)-(220,160) | center `(255,0,0)`, corners `(0,0,0)` |
| 2 | `test_video.c` gains a non-pow2, colour-asserting pan case | `repack` case: 64x32 padded map repacked to 40x30, asserts red inside and green outside |
| 3 | Two-shot compose, 320x240 then 512x240, decodes both | before: shot 0 blue; after: shot 0 red, shot 1 blue |
| 4 | Palette change mid-clip keeps earlier frames intact | new `twopal` case: frame 0 red, last frame blue |

`mosaic video compose opening.mvj` now produces 3 shots, 360 frames at 160x120
(the scene's own declared size), 78,451 bytes — 217.9 B/frame.

Before/after, both frames the same clip's frame 0:
`art/compose/pan-fix.png`. Four frames of the real opening:
`art/compose/opening-check.png`.

## Notes for the next person

- The identity test (`pv.map[0] == 0`) proves nothing about pixels. Every pan
  assertion from here on decodes colours.
- `ms_convert_level` pads to a power-of-two map and fills the padding by
  wraparound; the composer repacks to the clip's logical stride. That contract
  is documented at the call site and is now covered by a test.
