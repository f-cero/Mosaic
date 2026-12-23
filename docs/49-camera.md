# 49 — The camera

*2026-12-22. PLAT-008's maths, and the convention every later 3D item reads from.*

The camera is the part of the 3D path whose errors are silently plausible. A
flipped pitch still draws a room. A yaw that turns the wrong way still draws a
room. A projection off by a factor of two draws a claustrophobic room. So this
document exists before the renderer does: it fixes the convention, states the
algebra, and the test asserts all of it in numbers rather than in pixels.

## The convention

| | |
|---|---|
| axes | **X east, Y up, Z north** |
| units | one unit = one 320×240 pixel, 16.16 (`MS_FIX_ONE` = 65536) |
| cell | 8 px, so a 24×24-cell room is 192×192 px |
| angles | turns, 1.0 turn (65536) = 360°, as `ms_sin`/`ms_cos` take them |
| yaw | 0 looks north (+Z); **+0.25 turns looks east (+X)** |
| pitch | **positive looks up**; clamped to ±84.4° |
| screen | origin top-left, y down; centre `(cx, cy)`; above the horizon is `sy < cy` |

`ms_sin`/`ms_cos` return **Q15** (32768 = 1.0), while everything else in this
module is Q16. That mismatch is worth stating in a manual, because it cost an
afternoon: a basis built from Q15 values has length 0.25 in Q16 terms, so every
distance came out four times too far while every picture still looked like a
corridor. `ms_cam_look` shifts once, at the source; no call site sees Q15.

## The algebra

Basis from yaw and pitch:

```
fwd   = ( sin(yaw)·cos(pitch),  sin(pitch),  cos(yaw)·cos(pitch) )
right = ( cos(yaw),              0,         −sin(yaw) )
up    = fwd × right = ( −sin(yaw)·sin(pitch), cos(pitch), −cos(yaw)·sin(pitch) )
```

`right` does not tilt with pitch, which is why the horizon stays level and wall
columns stay vertical however far up or down the camera looks.

View space, from the eye to a point:

```
d  = p − eye
vx = d·right      vy = d·up      vz = d·fwd
```

Projection, one divide per point:

```
sx = cx + (vx · proj) / vz
sy = cy − (vy · proj) / vz
```

with `proj = cx / tan(fov/2)` — 160 px for a 90° horizontal FOV on a 320-wide
screen, computed once at init from the engine's own trig, no table and no float.

The near-plane test is `vz > near`; a segment that straddles it is clipped to it
(`ms_cam_clip_near`), so a wall you are standing in becomes a wall that begins at
the plane rather than a wall that disappears.

Unprojection is the same two divides read backwards: the pixel's offset from the
centre, divided by the focal length, **is** the tangent of the angle off-axis. So
the ray through a pixel is `fwd + right·tx + up·ty` with no trig at all, and it
returns to the point it was projected from — which is what makes aiming possible.

## Cost

A few hundred multiplies per frame, whatever the resolution: the module is asked
for endpoints and answers in one divide apiece. Nothing here is per-pixel, which
is the constraint PLAT-006 wrote down and the reason a column renderer can afford
to call it 320 times a frame.

## Using it

```c
ms_cam_t cam;
ms_cam_init(&cam, 160, 120, 16384);              /* 90° across 320 px      */
ms_cam_look(&cam, eye_x, eye_y, eye_z, yaw, pitch);

/* one wall column: project the two ends once, then walk between them */
int16_t x0, y0, x1, y1;  ms_fix d0, d1;
if (ms_cam_project_px(&cam, top, &x0, &y0, &d0) &&
    ms_cam_project_px(&cam, bottom, &x1, &y1, &d1)) { /* ... */ }

/* a billboard: its world centre, projected, and its scale from `depth` */
/* a shot: */
ms_fix dir[3];
ms_cam_ray_centre(&cam, dir);                    /* the authority ray      */
```

**Third person is a parameter, not a code path.** `ms_cam_place` puts the eye
`dist` behind and `shoulder` to the right of the target and leaves the aim alone,
so the same `ms_cam_ray_centre` resolves the shot in both cameras. That is the
whole mechanism behind PLAT-012's "identical hit registration": there is one ray
and it belongs to the camera, not to the mode. Where the tracer is *drawn* from
is a viewmodel question (docs/33) and changes nothing about what was hit.

## Measured — `tools/cam_test.c`, fifteen checks

Every line below is that test's own detail column:

| Claim | Number |
|---|---|
| 90° across 320 px gives a 160 px focal length | `proj = 160.00 px` |
| at rest: forward north, right east, up up | `fwd (0.000 0.000 1.000) right (1.000 0.000 0.000) up (0.000 1.000 0.000)` |
| a quarter turn of yaw looks east | `yaw 90 -> fwd (1.000 0.000 0.000)` |
| pitch tilts forward up, up goes nearly horizontal | `pitch 84.4 deg -> fwd (0.000 0.995 0.098) up (0.000 0.098 -0.995)` |
| pitch clamps short of the pole both ways | `clamped to 84.4 and 84.3 degrees` |
| the basis is orthonormal everywhere | `worst \|dot\| 0.00015, worst \|len-1\| 0.00026 over 120 poses` |
| ahead is the centre, right is right, above is up | `ahead (160,120) right (176,120) above (160,104)` |
| depth is forward distance | `depth 999.9 for a point 1414 away` |
| the near plane rejects behind and at | `behind 0 at 0 just in front 1` |
| a straddling segment clips to the plane | `(46.0 0.0 8.0) -> (100.0 0.0 100.0)` |
| a segment entirely behind is dropped | `both behind -> 0` |
| a ray through a point's pixel returns to that point | `tan 0.6057/0.0673 vs 0.6058/0.0673` |
| 1P and 3P aim along the same ray | `1P (0.2574 0.1906 -0.9471) 3P` identical |
| the third-person eye is behind and to the side | `eye 3P (82.0 32.4 135.8), 40.8 behind the head` |
| the third-person camera looks at its target | `target projects to (160,120) from 48 px behind` |

The empirical findings, in the order they were found:

1. **Q15 vs Q16.** The first run reported every basis vector at half length and
   `fwd.z = 0.25`. Fixed at the source, as above.
2. **Truncation.** A point 100 px aside at 1000 px depth projects to 15.99998 px
   because the focal length is itself a division; truncating toward zero put it
   at 15, one pixel high, and would have done that to every point at that angle.
   `round_px` now rounds to nearest, symmetrically.
3. **The up vector is not horizontal at the clamp.** It is `cos(pitch)` = 0.098;
   it reaches zero only at the pole, which is exactly what the clamp is for. The
   test asserts 0.098, not 0.

## Not done here

The renderer that consumes this is PLAT-006's runtime port (`docs/48`). Head bob,
weapon sway and the viewmodel layer are art-timing and belong with PLAT-011.
Shoulder-convergence — whether the 3P shot leaves the muzzle or the camera — is a
design question left open on purpose: the *reregistration* rule (reticle is
authority) is already enforced, and a muzzle origin is a tracer, not a hit.
