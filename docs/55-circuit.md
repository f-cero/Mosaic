# From a curve to a circuit

Two questions produced this document. The first was mine: what did the last demo
actually look at for reference? The second was yours: why does it feel like going
straight while the world bends?

The answers are related, and the second one is embarrassing in a useful way.

---

## 1. What the reference actually was

`docs/54-mode7.md` was built from four documents and no footage:

| Source | What it gave |
|---|---|
| [SNESdev wiki — Mode 7 transform](https://snes.nesdev.org/wiki/Mode_7_transform) | the registers, the matrix equation, per-scanline HDMA |
| [Super Famicom wiki — Mode 7 scaling](https://wiki.superfamicom.org/mode-7-scaling) | 1024×1024 8bpp map, 8.8 fixed point, out-of-bounds modes |
| [Wikipedia — Mode 7](https://en.wikipedia.org/wiki/Mode_7) | per-line parameters, the second-plane-in-front trick |
| [Digital Foundry — 25 years of Super Mario Kart](https://www.digitalfoundry.net/articles/digitalfoundry-2017-tech-evolution-25-years-of-super-mario-kart) | 256×224, DSP-1, 22 sprite frames × 3 distance sets, 60 fps |

That is a description of the **hardware**. It is not a description of the
**driving**, and the gap is exactly where the demo fell over. Nothing in those
sources says what the camera does in a corner, how fast a kart crosses the frame,
or what a road looks like. So the harness was built from a sine wave and a
tiling texture, and it was faithful to the hardware and wrong about the game.

This pass added one more reference, and it is the one that mattered: the
[Nordschleife layout map](https://www.yourdatadriven.com/track-maps/nurburgring-nordschleife/)
— not for its survey, but for its **order of corners**: a long straight, a fast
kink, a chicane, a right sweeper, kinks, a hairpin, more kinks, a low hairpin, a
climb, flowing sweepers, a banked hairpin, a twisty ridge, a mini hairpin, a
final sweeper, the long straight again.

## 2. Why it felt like going straight

Three separate faults, all measured on the old harness rather than guessed at.

**The camera did not travel.** It sat at a fixed `z` and slid sideways to follow
the curve:

```c
const double cx = centre_at(CAMZ, phase) + (steer_deg / 18.0) * 40.0;
ms_cam_look(&cam, X(cx), w.eye_h, X(CAMZ), yaw, 0);   /* z is a constant */
```

while the ground advanced by rotating the tile's V axis — a scroll along world
`z` alone. So the eye moved *north* while the world moved *south*, and the
barriers curved. Motion on screen: a straight line with a lateral wobble. That
is precisely "going straight through a curved space while strafing".

**The ground had no direction in it.** One isotropic asphalt tile, sampled in
world `x/z`. Nothing in the floor could show a turn: no edge, no line, no kerb.
Even with the camera yawing correctly, a noise texture rotating about the eye is
invisible. The floor needed a *painted* road before the turn could be seen.

**The speed was a constant.** 2 px/frame at 30 Hz is 60 px/s, chosen so that 300
frames would not run off a 768 px map. There was no speed because there was
nowhere to put any.

## 3. The circuit

`tools/track_gen.py` generates it. Not from a spline: a circuit is straights and
**constant-radius corners**, and a spline through waypoints gives a radius that
wanders through every corner, which makes the target speed wrong in a way nobody
can point at. So the layout is a closed polyline of 25 named corners, each
rounded by a circular fillet — exact radius, exact tangent length, exact arc
length — and the closure is free because the polyline is closed by construction.

| | |
|---|---|
| lap | 4 192 px |
| corners | 25, radius 59 … 368 px |
| box | 1 293 × 1 128 px |
| closest approach between separate sections | 138 px (road is 80 px wide) |
| table | 1 048 entries at 4 px, position + yaw |

The names are the Nordschleife's, in order: Antoniusbuche, Hohenrain,
Hatzenbach, Flugplatz, Schwedenkreuz, Aremberg, Fuchsröhre, Adenauer Forst,
Metzgesfeld, Kallenhard, Wehrseifen, Breidscheid, Ex-Mühle, Bergwerk,
Kesselchen, Klostertal, Karussell, Hohe Acht, Wippermann, Eschbach, Brünnchen,
Schwalbenschwanz, Galgenkopf, Döttinger Höhe, Start.

**It is the shape of driving, not the survey.** The real lap is 20.8 km; at
9 px/m that is 193 000 px, which does not fit in 16.16 fixed point and could not
be seen from a 320×240 frame anyway. The corners are the ones the Nordschleife is
made of, at a scale where a lap is fifteen seconds.

`--emit` writes `tools/fs_track.h`: a uniform arc-length table of position and
yaw, so the runtime does one shift and two lerps instead of evaluating anything.

## 4. The road surface, and why it is not a texture

The obvious design is a big track texture with the road painted into it, the way
the SNES did it with a 128×128 tilemap. It cannot work here: an 80 px road on a
4 192 px lap needs a map larger than any palette budget, and quantising it to
cells to make it fit reintroduces the 8 px staircase this engine has already paid
twice to remove.

So the road is a **ribbon of chords**, and the renderer solves its coverage per
screen row (`track_spans`, PLAT-075):

- a screen row is a straight line in world space;
- a closed ribbon is crossed by a straight line an even number of times;
- the road is the inside of that crossing sequence, so a row's road coverage is a
  list of pixel spans, **exact to the pixel at any angle**.

Inside a span the texture is sampled with **u across the road and v along the
arc**, which is the whole point: the kerbs, the edge lines and the centre dashes
are painted *along the track*, so they turn with it. Sampling in world space
would paint them along world `z`, which is the defect in §2.

Cost: 226 edge crossings per row (112 chords × 2 edges + 2 caps) × 240 rows, then
one compare per pixel inside the row — a pixel is either road or infield, and the
infield path is unchanged. Fill went **from 141 % to 128 %** because a road with
markings lets the eye read the ground with less of it on screen.

| Road thing | How |
|---|---|
| edges at any angle | row/ribbon crossing, exact per pixel |
| kerb | u 0–3 and 60–63 of the cross-section texture, red/white per 8 px of arc |
| edge line | u 4–6 and 57–59 |
| centre dash | u 28–35, 16 px on / 16 off in v |
| asphalt grain | per-texel noise, three darks and a mid |

## 5. The driver, and the gyro inside it

The steering is not a sine wave any more. Each frame:

1. the **speed profile** says what the next corner allows — `sqrt(a_lat · R)` in
   the corner, one backward pass for braking, two laps of the pass because the
   table is a loop;
2. the **driver** commands a bank: the feedforward `G · κ` (what the corner
   needs) minus `Kp · lateral error` minus `Kd · heading error`;
3. the **hands** move to it at a finite rate (110 ms time constant, 26° limit);
4. the **gyro** measures that rate, `ms_tilt` turns rate and accelerometer into
   an angle, and **that angle is what turns the kart**:
   `ψ' = v·steer/G − v·κ`, `lat' = v·ψ`.

So a gyro with a bias steers the kart off the line and the same loop has to drive
the error out. `--no-gyro` substitutes the commanded angle for the measured one,
which is the open-loop control.

`G = 1300 deg·px` is the only tuned number: a bank of `b` degrees turns on a
radius of `G/b`, so the bank that holds a corner of radius `R` is `G/R` degrees
and the yaw rate is `v·b/G`.

| | gyro | open loop |
|---|---|---|
| lap | 13.50 s | 13.50 s |
| worst lateral error | 33.0 px of 40 | 33.0 px of 40 |
| barrier taps | 32 | 32 |
| gyro tracking error | 4.18° | 0.00° |

The two laps matching is the useful result: the gyro path costs **nothing** in
line quality, so the sensor is not fighting the driver — it is transparent, and
the 4.18° is the tilt filter's honest lag under a 26° command, not an error
accumulating into a crash.

## 6. Four defects this pass found and fixed

Worth writing down because three of them were invisible until measured.

1. **The palette ceiling.** `pbase()` clamps a surface id at `MS_MAT_MAX`, which
   was 8 — and the two new surfaces were 8 and 9. They silently read palette 0:
   a uniform grey road with no kerb, no line, no dash. Bumped to 16. A visual
   check caught it in one frame ("flat uniform grey, no texture") because a
   correct road cannot look like that; the numbers never would have.
2. **Chord sagitta banding.** A 20 px chord on a 59 px radius deviates by
   `20²/(8·59) = 0.85 px` from the arc. The texture ladder is measured from each
   chord's own frame, so the marking position stepped 0.7 texels at every join —
   visible as bands across the road every 20 px of track. Chords are now 10 px
   (0.21 px), and the rails stayed at 20 px because a rail is straight.
3. **Grazing crossings dropped.** A nearly-parallel edge was rejected outright,
   and one lost crossing flips the parity for a whole row: the road painted as
   infield and the infield as road — a full-width horizontal stripe of grass.
   The threshold is now length-relative and low, because a grazing crossing lands
   far outside the row where it only flips parity harmlessly.
4. **Crossing budget and a row fallback.** The crossing array was capped at 64
   for 226 edges; raised to 160. And a row that comes back empty between two rows
   with road reuses the row above — a precision casualty costs one stripe of road
   a pixel high instead of a stripe of grass a pixel high.

## 7. What is still wrong, honestly

- **The centre dashes step.** u and v are quantised per row from a 10 px chord
  frame, and at grazing angles the dash rectangles shift by a pixel. Visible at
  4×, not at 1×. The fix is a perspective-correct v, not a finer chord.
- **Trackside sprites can look ungrounded** on the far side of a bend: a
  billboard is placed on the centreline and has no contact shadow, so where the
  ground behind it is far away it reads as hovering.
- **The horizon is still a straight line.** It is structurally correct (§1 of
  docs/54: the plane ends there), and the haze at the join is sampled from the
  panorama's bottom row per column. A vertical haze ramp over the last ten rows
  would soften it.
- **Fog is 32 steps.** Per-row, quantised to 1/32 — on a textured road that reads
  as faint banding in the far field.
- No opponent AI. Three karts breathe along the arc at fixed offsets; they are
  there so the frame is not empty, not to race you.

## 8. Order of work from here

1. **PLAT-076** — perspective-correct v along the road, so dashes stop stepping
   and the texture is exact at any look angle.
2. **PLAT-073** — mosaic, 2×2/4×4 by depth. Hides the remaining distance crawl
   and buys fill; two carts asked for the look.
3. **Vertical haze ramp** — the far field fades up into the sky over ten rows
   instead of flattening at one.
4. **PLAT-074** — sprite frame sets and depth LOD, which is also where a face
   gets its angles and a kart gets a shadow.
5. **60 fps budget check on a cart**, not a harness: 176 wall columns and 128 %
   fill is the number to beat.
