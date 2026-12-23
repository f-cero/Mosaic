# 50 — Draw distance is a number of objects, not a length

*2026-12-22. PLAT-055. The far plane becomes an output, and the pop disappears
because there is no longer a second knob to disagree with it.*

## The decision

A draw distance in units of length is a guess, and it is wrong in both
directions at once: too short and the world is four walls in a fog bank, too long
and the frame is spent on things nobody can see. What a frame can afford is
**things** — wall faces and billboards — so the budget is counted in them and the
distance is whatever the last affordable thing turned out to be.

```
budget: 96 objects, 400 000 px of fill
        ↓
candidates sorted by depth, accepted until a budget runs out
        ↓
far = the depth of the last accepted thing, quantized down to a cell
```

Consequences, all of them deliberate:

| | before | now |
|---|---|---|
| far plane | an input, tuned by hand | an output, whatever the budget reached |
| fog | a second knob, tuned by someone else | defined from the far plane: opaque exactly there |
| sparse scene | wastes the frame on fog | pushes the plane out until the frame is full |
| dense scene | overdraws | pulls in until the fill fits |

## Why this removes the pop

The pop people complain about is not caused by counting objects. It is caused by
**two independent knobs**: where you stop drawing, and where fog becomes opaque.
They are set by different people for different reasons — the culler wants a round
number, the artist wants a distant silhouette still faintly visible — so the cut
lands inside the visible range and things blink out of existence.

`ms_cull_fog` returns **255 exactly at the emitted far plane**, so a thing crossing
the cut is already invisible when it crosses. There is no range of depths where an
object is both outside the drawn set and visible. The invariant is:

> an object may only leave the frame already at fog opacity.

Measured, not argued: over a 1000-frame walk with 63 far-plane departures, the
dimmest object at the moment it left was **255/255**. Not "close to opaque" —
opaque. The matching control (a fixed 480 px cut with fog tuned to the artist's
usual 220/255) produced **187 departures with visible pixels on screen**.

The second half of the trick is that **the backdrop is the fog colour**. The
renderer clears the buffer to it, so "not drawn" and "fogged out" are the same
pixels: there is no hole to see where geometry stops, because that area is
already the colour it would have faded to.

## Cost is in pixels, and both caps apply

A full-height wall column and a 4-pixel billboard are not the same object to a
rasteriser, so an item count alone would let one frame be twenty times the fill of
another. The budget carries both:

- `max_items` — 96, which is about where a 320×240 frame cannot tell objects apart
  (96 items is 800 px each, a 28×28 blob)
- `max_px` — the fill the frame can pay for, in pixels written

Whichever runs out first sets the plane. Measured: full-height walls hit the fill
cap after **one** item (76 800 px of a 90 000 px budget) — which is correct, and
is why the cap has to exist.

## Numbers — `tools/cull_test.c`, ten checks

| Claim | Its own measurement |
|---|---|
| the budget sets the plane, not a constant | `12 items -> far 192 px, limited 1` |
| every frame shows the whole budget | `24 asked, 23..24 drawn, mean 23.14` |
| nothing inside the plane is missing | `0 holes over 134 frames` |
| an object leaves only at fog opacity | `63 departures, dimmest 255/255` |
| a fixed cut with capped fog pops | `187 objects left while >0 visible` |
| fog runs 0 → 255, opaque at and past | `at fade_from 0, mid 128, at far 255, beyond 255` |
| the fill cap binds before the item cap | `1 item, 76 800 px of 90 000, limited by fill` |
| the list stays nearest-first and bounded | `held 96 of 200, nearest 1 px, 104 overflowed` |
| a frame is a function of the frame | `far 34603008 vs 34603008` |
| a sparse scene fills to the budget | `fixed 480 px draws 7.4 things, the budget draws 19.0` |

The 23-of-24 line is the quantization trade, stated rather than hidden: the plane
is floored to a cell so the fog ramp does not shimmer when things cross, and the
object straddling the new plane is the one that goes. Mean 23.14 of 24.

## What is deliberately not here

- **No hysteresis.** Hysteresis needs state; state makes a frame depend on the
  frames before it, and `budget`, `run --script` and the tests all promise that a
  frame is a function of its inputs. One cell of quantization already bounds the
  motion that hysteresis would have smoothed.
- **No occlusion awareness.** A billboard behind a wall still costs budget and can
  extend the plane. That is PLAT-056; it needs the wall depth buffer fed back into
  the candidate list.
- **`fade` is a fraction, not a distance.** 52/64 of the plane. An artist who
  wants "more atmosphere" moves the fraction, and the look is stable no matter how
  the budget moves the plane.

## Using it

```c
ms_cull_cfg_t cfg = { 96, 400000u, MS_CULL_FADE };
ms_cull_t cull;
ms_cull_begin(&cull, &cfg);
for (each wall face and billboard, near to far)
    ms_cull_add(&cull, depth, x, y, w, h, MS_CULL_WALL, id);
ms_cull_res_t r = ms_cull_end(&cull);

for (i < r.n) draw(ms_cull_at(&cull, i));          /* the drawn prefix      */
uint8_t fog = ms_cull_fog(&r, depth);              /* 0..255, opaque at far */
```

The list is ordered, so "the drawn prefix" is the whole of the contract: a caller
that draws item `r.n` has drawn something that was culled.
