# The strip pass: banking, crest occlusion, and the road as quads

`PLAT-080`. The road stops being a per-row solve and becomes **strips**: one per
chord, drawn as a quad between its own two edges. This is the pass Road Rash and
Test Drive II used, and it is the only one of the three shapes (Mode 7, raster
road, projected segments) that can lean a corner over.

## 1. What changed shape

Before: for every screen row, solve *one* world line (intersect the row's edge
rays with the ground plane) and find where the ribbon crosses it. The road is
whatever falls inside those crossings. That is exact for a flat or hill-following
plane, and it cannot express a tilted one, because **a screen row of a tilted
plane is not at a constant world y** — the pixel ladder walked `wx += dx` at one
height and would be stepping across the wrong surface, one end of the road
several pixels off the other.

Now: each chord is a quad with four 3D corners. Project them to get the band of
rows the chord can reach, then for every row in that band intersect the row's
rays with **that chord's own plane** and fill between the two edge crossings.

## 2. Why a chord is a plane

The surface is bilinear in (across, along) with a **zero twist term** — height
varies linearly across and linearly along, with no `across × along` product —
and a bilinear surface with no twist is planar. So one plane per chord covers the
banked case exactly:

```
y(x,z) = cy + ka*lat + kl*(along - s0)      ka = roll/half,  kl = (cy1-cy)/len
```

and the row solve keeps the shape the flat pass had:

```
den = dir.y - (gx*dir.x + gz*dir.z)        /* g = dy/dx, dy/dz of the plane */
num = y(cam) - cam.y
t   = num / den
```

At `roll = 0` and `kl = 0` that *is* the old flat solve, so the pass is a
generalisation rather than a fork. One divide per chord-row; no divide in the
pixel loop.

`ms_r3d_chord_t` gained `roll`: positive means the left edge stands higher.

## 3. Occlusion falls out of the painting order

The chords are sorted by the view depth of their centres and painted **far to
near**, so a nearer strip paints over a farther one. That is the whole visibility
rule, and it is what the per-row pass could not do: two world points at different
depths landing on the same pixel is invisible to a pass that thinks in rows.

The reference states the same rule in screen space ("a segment whose screen y is
lower than the last drawn is hidden"); expressed as paint order it needs no
per-column state at all.

Note that track order is **not** depth order on a closed circuit — the lap comes
back past the camera — so the sort is load-bearing, not defensive.

## 4. Three defects, all found by measuring

1. **A skipped row is a band of grass through the road.** On a banked chord the
   plane's own horizon can sit inside the frame, so the ray at one end of the row
   misses the plane and the row was `continue`d. Fixed by re-solving over the
   span the chord had on the row below: the road does not move a whole screen
   across in one row.
2. **An unclamped fraction is an int overflow.** A near edge-on chord divides by
   a step of a few units; the quotient, multiplied by the width, is a span thrown
   to the far end of the screen — a slash of road across the frame. The
   fractions are now clamped to `[-2, 3]` of a row before they become pixels.
3. **34 is not a banking constant, it is a ramp.** The first `BANK_K` gave 23 px
   of roll across an 80 px road at the tightest corner (radius 59 px) — a 30°
   section, which also put the plane's horizon inside the frame and cost the road
   28 % of its area. Real circuits bank 3–10°; the harness now uses 7, about
   5 px, and the road area comes back to 94 % of flat.

## 5. Measured

`fs_gp`, 900 frames at 60 Hz, 320×240, gyro steering:

| run | road px / frame | torn rows | fill |
|---|---|---|---|
| flat | 11 526 | 0 | 128 % |
| hills (9 px) | 11 387 | 0 | 127 % |
| hills + bank (K=7) | 10 810 | 0 | 127 % |
| hills at 2.5× (22 px) | 12 929 | 0 | 127 % |

Lap time unchanged at 13.50 s in every configuration — the geometry of the road
is visual; the speed profile still comes from corner radii.

At 2.5× amplitude the road's top row moves **79 … 163 px** around the lap, and
there are frames where the road is gone entirely behind the near side of a rise:
that is the crest occlusion PLAT-079 asked for, and it arrives as a consequence
of paint order rather than as a clip rule bolted onto the ground.

## 6. What this does not claim

- **Banking is real geometry, but it reads subtle at 7°.** Measured: 4 px of
  visible road area less than the unbanked frame and no tearing. A design number
  (`BANK_K` in `tools/fs_gp.c`), not an engine limit. 20° would read; it would
  also need the harness's follow camera to stop being a level eye, which is a
  separate decision.
- **The elevation still does not feed the physics.** `lat`, `psi` and the speed
  profile are flat-track values.
- **Contact shadows (PLAT-077) are not in yet** — the strip has a row loop that
  can darken the texels beside a chord's edge, which is where that goes next.
- The per-row crossing solver (`track_spans`, `track_frame`, `track_reframe`) is
  **deleted**, not left dormant. The strip pass subsumes all three: the road is
  no longer sampled by rows, so a row-crossing routine has nothing to do.
