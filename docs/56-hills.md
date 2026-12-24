# Hills, valleys, and why banking is a different animal

Short answers, then the evidence.

**Hills and valleys: done.** The road carries a world y at each end of every
chord, the floor solves the row twice per scanline, the rails stand on their own
base height, and the camera rides the profile. A lap with hills is one flag.

**Banking (a rolled road cross-section): possible, not done, and it is not a
variation on the hill work** — it needs the pass described in §6.

**Camera roll (tilting the horizon): no**, not with a row-major floor pass, and
you do not want it in a kart racer anyway.

---

## 1. What the reference actually did

The question "can a road have hills" has a hardware answer, and it splits the
16-bit era cleanly:

| Family | Ground | Hills |
|---|---|---|
| SNES Mode 7 (Super Mario Kart, F-Zero) | one flat 1024×1024 map, four numbers per line | **faked** — background layers only; every SMK track is flat |
| Raster road (OutRun, Super Hang-On, Pole Position) | a perspective image read through a Z-map | **faked** — vary the Z-map index per line; a hill is the road being drawn twice as tall, a dip is the index running the other way |
| 3D-projected segments (Road Rash, Test Drive II) | per-segment quads with a **world y** | **real** — `screen_y = world_y / z` per segment, widths and texture interpolated between segment heights |

Sources: [Lou's Pseudo-3D Page](http://www.extentofthejam.com/pseudo/) — the hills
chapter, the "3d-projected segments" chapter, and the Road Rash case study ("each
segment also has a height which is relative to the last segment's height"); the
Mode 7 material is the same set `docs/54` was built from; the flatness of SMK's
tracks is corroborated by [the-pixel.art's Mode 7 piece](https://the-pixel.art/articles/mode-7-snes-pixel-art/).

Two things fall out of that table, and both matter here:

1. The machine everyone points at for this look **never had a hill**. So "high
   colour 32-bit era" does not imply hills; adding them is a choice, and a good
   one, because a crest is the cheapest speed cue there is.
2. Where hills were real, the model was **a height on the road segments**, not a
   terrain heightfield. That is the model Mosaic already had the shape for — the
   road is a ribbon of chords, and a chord is exactly a segment.

## 2. The data model

`ms_r3d_chord_t` gained `cy` and `cy1`: the height of the road at the near and far
end of the chord. Nothing else changed shape.

```c
typedef struct ms_r3d_chord {
    ms_fix lx, lz, rx, rz;       /* edges at the near end  */
    ms_fix lx1, lz1, rx1, rz1;   /* ... and at the far end */
    ms_fix cx, cz;               /* centre at the near end */
    ms_fix cy, cy1;              /* HEIGHT at each end (PLAT-078) */
    ms_fix tx, tz, s0, len;
} ms_r3d_chord_t;
```

One function answers the only question the renderer asks:

```c
static ms_fix track_h(const ms_r3d_track_t *t, ms_fix px, ms_fix pz);
```

It finds the chord whose frame the point is in — the same walking search
`track_frame` already does, with a static hint so a frame costs one step, not 112 —
and linearly interpolates `cy..cy1`. **The height comes from the same piecewise
model the ribbon is**, so a hill cannot disagree with the road drawn over it. A
separate heightfield would have been a second source of truth, and the two would
eventually drift apart by a pixel and produce a road that floats.

## 3. The floor solve, twice

The floor pass had one assumption: the ground under a row is the plane `y = 0`.
A hill breaks it, and the break is not expressible by moving the plane, because
*where the row lands* depends on the height it lands on. So it is solved twice:

```c
/* solve on the flat plane to find WHERE the row lands */
t0 = (0 - cam->y) / rl[1];   wx0 = cam->x + rl[0]*t0;   /* ... */
/* read the height there, solve again at that height */
hh = track_h(w->track, (wx0 + wx1) / 2, (wz0 + wz1) / 2);
t0 = (hh - cam->y) / rl[1];  wx0 = cam->x + rl[0]*t0;   /* ... */
```

One iteration, not Newton. A circuit grade is a few per cent, so the second solve
moves the row by a fraction of a pixel while the first one moves the picture by
the whole hill: the error of stopping after one step is second order in the grade,
and the cost is one chord lookup and two divides per row.

Everything downstream is untouched: the row is still a straight line in x/z at a
constant y, so `track_spans` still solves the ribbon's coverage exactly, and the
texture still samples u across / v along.

## 4. What had to follow the height

| Thing | Change |
|---|---|
| camera | `ms_cam_look(cam, px, h_at(s) + EYE, pz, ...)` — the eye rides the profile, so the *relative* height above the road stays 26 px and the perspective does not change with the hill |
| rails | `ms_r3d_seg_t` gained `y0`; the wall pass projects `(bx, y0, bz)` and `(bx, y0 + h, bz)` instead of `0` and `h` |
| billboards | sprite `y` is `h_at(s) + size/2` — a palm on a crest is planted on the crest |
| road surface | chords carry `cy/cy1`; v is still arc length, so markings do not stretch on a slope |

The rail one is the one that gives a hill away if it is missed: a 14 px rail with
its base at y=0 while the road climbs 9 px is a rail half-buried at the crest and
floating in the dip, and it is the first thing an eye catches.

## 5. The elevation profile, and why it is gentle

```python
def height(s, total):
    return (6.0 * math.sin(2 * math.pi * 3 * s / total + 0.7)
          + 3.0 * math.sin(2 * math.pi * 7 * s / total + 2.1))
```

Whole-lap winding numbers (3 and 7) are what make the height at the start line
equal the height one lap later. A polynomial or a filtered random walk does not
close, and a lap that ends 2 px above where it started is a step in the road at
the start line that reappears every fifteen seconds.

Amplitude 9 px crest-to-trough over a 4 190 px lap gives a maximum grade of
**5.8 %**. Measured effect: the road's top row moves 3–6 px around the lap, fill
128 % → 127 %, and the lap time is unchanged at 13.50 s (the elevation is visual;
the speed profile still comes from the corner radii).

**It reads gentle because it is.** The interesting numbers are amplitude and
wavelength in that one function: 16 px with a 2-lap winding is a 12 % grade and a
crest that actually hides road, at the cost of 10 px of headroom under a 26 px eye.
That is a design decision, not an engine limit, so it is left as a number rather
than guessed at here.

## 6. Banking, and why it is not the same job

A rolled road means the cross-section is tilted: the left edge is at `y + δ`, the
right at `y − δ`. Three things break at once, and they break in the floor pass's
core assumptions rather than in a helper:

1. **The row is no longer at constant y.** A screen row is a plane through the
   eye; intersecting it with a *tilted* plane still gives a line, but that line's
   y varies along it, so the pixel ladder that walks `wx += dx` at one height is
   walking the wrong surface. The u/v step stops being constant per pixel, which
   is precisely the assumption that makes the current inner loop one compare and
   one add.
2. **The ribbon crossing ignores y.** `track_spans` intersects the row's x/z line
   with the ribbon's x/z edges. An edge that is slanted in y crosses that line
   somewhere else, so the road's silhouette would be off by δ·(dy/dx).
3. **Occlusion gets harder, not easier.** A rolled surface can be seen from
   underneath at the outside of a crest.

The honest fix is the pass Road Rash used, and it is a **separate road pass**, not
a modification of this one:

- project each chord's four corners (with their y) to screen;
- for each row between a chord's two projected edges, interpolate the left and
  right x along the edges, and fill between them with u across and v along —
  exact for a straight 3D quad, no per-pixel divide;
- visibility by the reference's own rule: walking near to far, a segment whose
  projected screen y is *lower* than the last drawn is hidden — one compare, and
  it gives crest occlusion for free.

Cost estimate against what exists: 112 chords × 4 projections, plus roughly
2 000–4 000 row-fills per frame (bounded by the chords' screen bands, not by the
frame), no divide in the inner loop. Comparable to the current span solve, and it
replaces three special cases with one general one.

**So the order is:** hills (done, this pass) → strip pass (banking *and* crest
occlusion *and* grounded billboard shadows) → nothing.

## 7. What still looks wrong, honestly

- **A crest does not hide what is behind it.** The floor is solved per row and
  drawn far to near, so ground beyond a rise is still painted. The fix is the
  strip pass's near-to-far y-clip or an equivalent depth rule; I wrote one, it was
  never verified against a frame, and I withdrew it rather than ship an unexplained
  change to the ground. Filed as PLAT-079.
- **Rails can float over a crest** for the same reason — their base is right, their
  visibility is not.
- **The horizon is still a structural straight line**, and fog is still 32 steps.
- The elevation does not feed the physics: `lat`, `psi` and the speed profile are
  flat-track values. On a 5.8 % grade that is invisible; on a 12 % one it is not
  (the kart should lose speed climbing and gain it descending).

## 8. PLAT-076, and a correction

PLAT-076 was written as "perspective-correct v, so the centre dashes stop stepping
at grazing angles". Measured on a real frame, the premise was wrong, and the
measurement is worth keeping:

- the far-field centre dash came back as runs of **2, 5 and 8 px**, and a 16 px
  stripe **should** be 2–8 px tall at those distances — that is foreshortening, not
  error;
- the actual aliasing signature was **vertical**: consecutive rows disagreed
  (27, 35, 9, 19, 12, 20 dash pixels per row), which is the row-to-row step, not
  the along-row step. The first fix consulted only `|dalong|` and left the picture
  byte-identical — the useful measurement of the pass.

So the sampler now takes its footprint as `max(|dalong|, Δdepth between rows)` and
picks a level from that, and the chain is **2×, 4×, 16×** — not 8×, because every
marking period in the surface divides 8, and a box average of a periodic signal
preserves it exactly. A 2× mip of a 16-on/16-off stripe is an 8-on/8-off stripe
seen at half the sample rate: the same picture, and it is why the first two
attempts changed nothing. Only a box that covers a whole stripe turns a marking
into the value it averages to.

Residual, stated plainly: a 16 px stripe 2 px tall near the horizon is still a 2 px
stripe. It is not aliasing and no filter removes it; the option, if it ever looks
wrong at 1×, is to drop the dash from the far surface entirely (paint the
cross-section flat past the Nyquist distance) rather than average it.
