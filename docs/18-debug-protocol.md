# 18 — Debug protocol

A frame is wrong. There are five things it could be, and they are ordered by
cost. Answer them in order; each has exactly one command.

## The five questions

| # | question | command | pass looks like |
|---|---|---|---|
| 1 | did it run at all? | `mosaic run c.mcart --frames 30 --json` | `"error": null`, `frames: 30` |
| 2 | did the thing exist? | `--trace t.jsonl` | entity count > 0 on the expected frames |
| 3 | was it in the right place? | trace `x`,`y` | numbers match intent, not the picture |
| 4 | was it drawing the right thing? | `--screenshot` + `mosaic_probe.py stats` | coverage and blob bboxes |
| 5 | was the art right? | `mosaic_probe.py zoom` on the blob bbox | the sprite, only then |

Most bugs die at 2 or 3. Reaching 5 first is how a session gets spent.

## Exit codes

| code | meaning |
|---|---|
| 0 | ok |
| 2 | input unreadable |
| 3 | cart invalid (see `validate`) |
| 4 | core init failed (config rejected) |
| 5 | game load failed — `ms_game_error` names it |
| 6 | render/screenshot write failed |
| 7 | VM error at runtime — `errmsg` in the trace's `err` field |

A VM error does not abort the run: the frame is still rendered so you can see
how far it got. `err` is sticky from the first fault.

## Trace format

One JSON object per line (`jsonl`), one per rendered frame:

```json
{"f":41,"held":8,"crc":"8f2a91c4","n":3,"err":null,
 "e":[{"i":0,"nm":"player","x":160.0,"y":176.0,"vx":1.5,"vy":0.0,
       "sp":0,"fr":3,"an":1,"pr":1,"pc":184,"vis":1}]}
```

`held` is the button mask (bit0 UP … bit4 A, bit5 B, bit6 START, bit7 SELECT).
`crc` is CRC32 of the RGB565 framebuffer — two runs of the same cart must match
it frame for frame. A mismatch between identical runs means uninitialised state,
and it is the cheapest determinism check available.

`pc` is where each entity is parked: usually a `WAIT`. If `pc` never changes
across a hundred frames, that entity's update handler is stuck and question 4 is
a waste of time.

`x`,`y` are printed in pixels (the 16.16 value divided by 65536), three
decimals. `vis` is 0 when `MS_OAM_HIDE` is set in the entity flags.

Entities appear in trace order by handle. Handles are reused after `DESTROY`, so
watch `n` and `nm`, not `i`.

## Reading a bad frame

- **Coverage 100% of one colour** → the background is unbound or cleared. Not an
  art problem.
- **Coverage near 0** → nothing drew. Check `n` first, then whether the sheet
  index resolves.
- **Blob at the origin (0,0)** → placement matrix or spawn position is zeroed.
- **Right blob, wrong colours** → palette bank, not geometry.
- **Right blob, dithered edges** → sampler, not placement.

## Determinism

`ms_test` (tier 3) will assert on traces. Until it exists, run twice and diff
the `crc` column:

```sh
mosaic run c.mcart --frames 120 --trace a.jsonl
mosaic run c.mcart --frames 120 --trace b.jsonl
cmp a.jsonl b.jsonl && echo deterministic
```

## When the answer is "the tool lied"

If `stats` and your eyes disagree, trust `stats` for counts and geometry, and
the image for palette and legibility. My read of a small sprite is unreliable;
a bounding box measured from pixels is not. When they conflict, print the bbox
and the crop, and compare those two against each other.
