# Contact shadows, and a driver that reads the road

`PLAT-077` (contact shadows) and `PLAT-083` (the driver). Two things in one
pass because both land in the same harness: the shadow pass sits between the
ground and the billboards, and the driver is what the camera hangs off.

## 1. Contact shadows (`PLAT-077`)

A billboard has no origin on the ground: it is a card with a centre and a size,
so a kart on the road reads as hovering. The fix is one darkened ellipse under
each card's base, and it lives in the renderer because every game has the same
problem and nobody should redraw it.

- `ms_r3d_sprite_t` gained `shadow`: **0 = none, else the strength in 32nds**
  (karts 18, trackside props 10 in `fs_gp`). A zeroed struct still means
  "no shadow", the same convention `alpha` uses.
- The disc is `0.375 x size` across, centred on the card's base
  `(x, y - size/2, z)`. Its screen height is not a constant squash: the near
  rim is one radius of ground closer to the eye, so that point is projected and
  the difference is the vertical radius. A constant squash unrolls the ellipse
  the moment the eye drops onto it.
- The falloff is `1 - q` where `q` is the normalised squared radius, shifted
  through `shade()`: three channels, no divide in the inner loop's colour
  maths, both ends exact (0 leaves the pixel, 32 is black). It is fog-attenuated
  so a shadow at the far plane is as invisible as the figure casting it.
- Order: after the ground and the walls, before the billboards, in the same
  far-to-near order the billboards use. A wall in front of the shadow stops it
  per column with the renderer's existing wall depth.

Measured on the banked lap: **117 px darkened per frame** (100..130 over five
sampled frames, 0.9 % of the frame), strongest texel −132 of 255. The fill
budget moves by that much and no more.

## 2. The driver reads the road (`PLAT-083`)

The old driver was a feedback controller: `bank = G*k_road - KP*lat - KD*psi`.
It oscillated — measured before this pass, flat lap: heading swung **−302° to
+286°**, |dψ/dt| p95 **2053°/s**, max **13 057°/s**, 66 sign flips in 900
frames, 32 barrier taps. The camera is on the kart, so the camera jerked.

The replacement is **pure pursuit over the road's own geometry**:

- aim at the centre line `PREVIEW_T = 0.40 s` ahead, clamped to 46..150 px
  (length grows with speed, so the wheel looks further at speed);
- `k_path = 2·sin(alpha) / d`, the curvature of the arc that reaches the aim
  point, and `bank = STEER_G · (k_path - k_bank)`;
- the bank does part of the turning, so the tyres are asked for the difference.

The pieces the driver reads are separate one-line functions because an NPC will
use the same ones:

| function | what it reads |
|---|---|
| `bank_angle(s)` | the cross-section tilt at `s`, `atan(BANK_K*k)` |
| `k_bank(s, v)` | curvature the tilted surface supplies: `G·sin(θ)/v²` |
| `grade_at(s)` | slope `dh/ds` over ±6 px |
| `road_h(s, lat)` | surface height at a lateral offset (the bank) |

and the physics now consumes the same geometry (`PLAT-082`, in part):
`v -= G_PX·grade·dt` (a 5.8 % grade is 55 px/s² in the units `A_LAT` is
measured in), the yaw equation adds `k_bank`, and the speed profile's corner
limit becomes `sqrt((A_LAT + G_PX·|sin θ|)/|k|)`. `G_PX = 950 px/s²` is the
same scale `A_LAT` is in: the tyres pull about 1 g.

The camera follows the surface it is on: **pitch from the grade** under the
kart, low-passed at 8/s (3.3° at the 5.8 % grade, 8.2° at the 2.5× test
profile), and the eye's height is `road_h(s, lat)` — the bank at the kart's
lateral offset, not the centre line's height. **Roll stays 0**: the sky row and
the wall columns both assume a level horizon (PLAT-081 is still open).

### Three defects found on the way

1. **The bank was the wrong way round.** The chord's roll came from
   `txa*tzb - tza*txb`, which is negative for a right-hander; with `+yaw` a
   right turn and the left edge its outside, that rolled the *inside* up. The
   arithmetic was right and the label was wrong. Negated; right-handers now
   bank the outside high, and `k_bank` leans into the turn.
2. **The lateral drift had the opposite sign to the world.** `lat` is the left
   normal and `psi > 0` is a heading rotated right of the tangent, so a right
   heading error drifts *right*, toward `-lat`: `lat -= v*psi*dt`, not `+`.
   The old feedback loop was only self-consistent because its gains were
   flipped with it; pure pursuit reads world coordinates and cannot work in a
   mirrored frame. The barrier response was worse: `psi *= 0.25` every frame
   whatever the heading's sign, which parked a gently-steering kart against the
   rail for the rest of the straight — **489 of 900 frames** at the barrier
   before it was changed to "clamp the offset, kill only the outward heading".
3. **`curvature()` differentiated an unwrapped yaw.** The yaw table is an
   absolute turn count, so the one 4 px step that crosses 0↔1 turn reads as
   0.99 turns and invents **k = 0.30 — a 3.3 px corner that is not there** — at
   about six places around the lap. Pure pursuit honestly tried to steer round
   it (ψ jumped 35–41° per frame, 35 samples over 0.02 rad/px). The same spike
   was also in the speed profile, which was braking to `V_MIN` for a hairpin
   that did not exist. Unwrapped (short way round).

### Measured, 900 frames at 60 Hz, 320×240

| | before (flat) | flat | hills | hills + bank |
|---|---|---|---|---|
| heading range | −302° … +286° | −23.6 … +30.2° | −23.6 … +30.2° | −24.5 … +31.9° |
| \|dψ/dt\| p95 / max | 2053 / 13057 °/s | 142 / 208 | 142 / 210 | 148 / 210 |
| sign flips | 66 | 48 | 47 | 48 |
| gyro tracking error | 4.18° | **0.23°** | 0.22° | 0.17° |
| worst lateral (of 33) | 33.0 | 24.2 | 24.3 | 25.9 |
| barrier taps | 32 | **0** | **0** | **0** |
| lap | 13.50 s | **11.88 s** | 11.87 s | **11.62 s** |
| fill | 128 % | 129 % | 130 % | 130 % |

The lap-time drop is the curvature fix (the speed profile was braking for the
phantom hairpins) and the bank assist, not a braver driver: worst lateral fell
from 33 px to 24–26 px at the same time.

## 3. What this does not claim

- **No camera roll.** A rolled basis breaks two passes that assume a level
  horizon: the sky is sampled once per row from the centre ray, and the wall
  columns are drawn screen-vertical. Both need real work (PLAT-081).
- **Shadows have no floor depth.** They test the wall depth per column, so a
  wall clips them, but a crest between the eye and a shadow does not. At the
  2.5× hill profile that can smear a shadow onto a row that the crest owns.
- **The shadow is a flat ellipse on the ground**: it does not tilt with the
  bank and does not shade the card above it.
- **Pure pursuit still cuts corners** — worst lateral 25.9 px of 33 in the
  banked run is a cut, not an apex-seeking line. An NPC that wants a racing
  line wants a lateral offset on the aim point; the mechanism is the same.
- **Grade acts on speed and bank on yaw only**: no lateral slide from the
  slope, no roll-induced load transfer, no airborne crest. Elevation is
  otherwise still visual.
