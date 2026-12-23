# 53 — The far plane cannot see what is behind a wall

*2026-12-22. PLAT-056. Three defects, found in that order, one of them the reason
the other two were hard to see: the corridor render emitted draw distances that no
geometry in the world existed at.*

## The symptom

The 300-frame corridor walk reported a far plane of **184 .. 792 px**. The corridor
is 768 px long and the room is 128 px wide, so the maximum it reported was longer
than the world. Raise the DDA limit past the corridor's length and it got worse:
**48 .. 1312 px**. Meanwhile the frame was paying for figures standing behind
pillars — billboards whose every column was covered by a wall, counted as objects,
spending the item budget, and setting the draw distance that everything else was
fogged against.

## 1. A billboard was offered at its own depth

The cull's far plane is the deepest *accepted* candidate, so anything offered
becomes a candidate for "the farthest thing the frame has to draw". A figure behind
a pillar writes no pixel and was offered anyway.

The renderer knows, per column, how far the wall in front of that column is — the
cast pass already produces it. So `ms_r3d` now builds `wdep[]` from the cast and
offers a billboard only if at least one column it covers is **in front of that
column's wall**. Half behind a pillar still counts: it does write pixels. Entirely
behind: `st.spr_culled`, no candidate.

One condition: the wall has to be tall enough to hide it (`wall_h >= y + size/2`).
A figure standing behind a knee-high wall is visible above it, and the offer path
takes the conservative side rather than the pretty one.

## 2. A wall face was offered at its nearest column

A face is one object spanning a range of depths — the side of a corridor starts at
the eye and ends at the far wall. Offering it at its nearest column made the far
plane, which is the deepest accepted thing, land at the *near* end; the draw pass
then cut the face's far columns and called the result fog. That is the seam: the
budget bought a wall, and the fog ate the half of it that was already paid for.

`ms_cull_add_span(near, reach)`. Ordered by `near`, because a near wall must never
lose its budget to a far one. Accounted to `reach`, because the far plane must
cover the deepest pixel an accepted object writes — `far` is now the maximum reach
of the accepted prefix, not the depth of the last thing accepted. `ms_cull_add`
stays as the degenerate case, so every existing caller and test is unchanged.

## 3. The cast ray was not a unit vector, and the strike point was invented

This is the one that made the other two look like tuning problems.

`ms_cam` hands the cast `fwd + right * tx`. That vector has length `sqrt(1 + tx²)`:
exactly 1 down the middle of the screen, **1.41 at the edge of a 90° fov**. The DDA
divides 1 by each component to get its step, so every distance it computes is in
units of that vector — meaning the same wall reads 41 % farther at the frame edge
than at the centre. Column 0 of the test corridor read 104 px for a wall 64 px
away. Fog was applied to the wrong depth, and the far plane inherited it.

And the strike point was assembled from the accumulated per-axis walk parameter:

```c
cz_c = (mz << 16) + (fz - cellz) + perp_c * rdz;   /* cell index + camera fraction
                                                      + a whole-direction product */
```

which cancels to `fz + perp_c * rdz` — right only while the direction is unit
*and* the parameter is a distance. Column 280 reported a hit at **z = 245 px in a
192 px grid**: a strike outside the map it was cast in, so its depth was garbage and
nothing downstream could be trusted.

Both are fixed at the source. The direction is normalized once per column with an
integer `isqrt` (`dir_len`, no float), and the strike comes from the **plane the ray
crossed**: x is the cell boundary exactly, z follows from the ray's own slope,
`x = fx + (z_hit - fz) · rdx/rdz`. Both coordinates are then exact by construction,
and the perpendicular distance — the quantity fog and the far plane are actually
measured in — is `|Δx| / |rdx|`.

The bug was invisible in the middle column of the screen, which is where every
hand-checked frame was.

## 4. ... and the budget was not enforced

Found while wiring the above. `face_of[]` was set when a face was **offered** and
the draw pass drew every column whose face had been offered. Sprites were drawn if
they were inside `far`, whether or not the cull had accepted them. With spans that
hole becomes reachable rather than theoretical, because accepted faces reach
farther than rejected ones start. The accepted prefix is now walked after
`ms_cull_end` and marks columns and billboards; nothing else draws.

## Measured

300-frame walk, 8 palettes, same camera path, same geometry:

| | before | after |
|---|---|---|
| far plane, DDA limit 400 px | 184 .. 792 px | — |
| far plane, DDA limit 832 px | 48 .. 1312 px | **48 .. 680 px** |
| deepest drawn wall | 792 px (world is 768) | 664 px |
| billboards culled before drawing | 2 / frame | **5 / frame** |
| sprite texels written | 17 403 / frame | 14 212 / frame |
| fill | 132 % | 139 % |

Fill went **up**, and that is the result, not a regression: the frame now draws the
corridor it was previously fogging out at a distance that did not exist. The
figures behind pillars no longer buy space at the front of the queue.

## What is asserted — `tools/occlude_test.c`, five checks

| Claim | Its own measurement |
|---|---|
| a billboard behind a wall does not extend the far plane | `far 16 px (wall at 16), 0 sprite px, 1 culled` |
| the same figure with the wall gone draws, inside the plane | `far 160 px, 3721 sprite px, 0 culled` |
| half behind a wall draws its visible half | `4984 sprite px, 2937 occluded` |
| the far plane never exceeds the world | `26 frames, deepest 160 px, world 192 px, 28 culled` |
| a figure behind the far wall cannot stretch the corridor | `far 160 px, end wall at 168` |

Two of these were written wrong first and are worth recording, because both were
the same mistake in different clothes: **asserting something the test could not
see**. One compared pixels written against the accepted candidates' bounding-box
area — but a face's box is measured at its middle column and a perspective face
writes taller columns than that, so a 4 % "overrun" appeared with nothing wrong.
The other hard-coded `168` as the end wall's distance instead of deriving it from
the camera the module actually placed. A test that recomputes the code's own
arithmetic elsewhere is not a check, it is a second implementation of the bug.

## Not here

- Billboards still do not sort among themselves; they are opaque and per-column
  depth-tested, which is what this frame needs.
- The floor and ceiling rows are still cut by their middle depth, so a row can
  carry texels a little past the far plane at its edges.
- No mip/LOD for near walls (docs/51 keeps that open).
