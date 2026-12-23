# 45 — Motion: one gyro, three uses

*2026-12-22. `ms_gyro.c`, `ms_tilt.c`, `ms_motion.c`, and the measurements that
justify each number in them.*

## Why this is not "the shooter's gyro aim"

The first cut of the gyro (`ms_aim.c`) answered one question: how do you merge an
encoder and a gyro into one yaw for a person aiming a gun. That is the right
answer for a shooter and the wrong answer for a kart, where the player banks the
console and holds a steering angle, or for a fighter, where the wrist commands a
*rate* of roll and the aircraft keeps the attitude when the wrist stops.

Three consumers, three shapes of input, one sensor. So the sensor work was
separated from the use:

```
raw IMU ──► ms_gyro   bias · temperature · averaging · clamp · stillness
              │
              ├──► ms_tilt   rate + gravity → absolute pitch/roll
              │
              └──► ms_motion  shape → axis in [-1, 1] for a USE
                                    aim    (rate, soft centre)
                                    steer  (absolute tilt)
                                    fly    (rate, fine centre)
                                      │
                                      └──► GYRO / TILT opcodes, ms_input_t
```

`ms_aim` is still the shooter's merged integrator; it now consumes a *conditioned*
rate instead of a hand-filled struct, which is the one change it needed. Nothing
else about it moved.

## ms_gyro — the part that must not drift

Three rules from docs/33, implemented and tested:

| Rule | Implementation | Measured |
|---|---|---|
| Bias comes from **explicit calibration**, never from "that looked quiet" | `ms_gyro_cal_begin/sample/end` is the only writer of `bias[]` | 10 min of an 800 mdeg/s offset after calibration still reads **800**, not 0 |
| Deadband must sit above the noise | the sensor does **not** deadband; each consumer floors the rate its own way | 10 s of calibrated noise peaks at 201 mdeg/s and reports `still` |
| Temperature moves the bias, not the threshold | `tco_mdps_c[]` applied where the bias is subtracted | +10 °C at 60 mdeg/s/°C corrects exactly −600 mdeg/s |

The deadband decision is deliberate and it is the one place a naive design goes
wrong. A view wants a **soft** floor — subtract it, so noise integrates to zero
but a slow correction is still linear (`ms_aim`). A steering axis wants a **hard**
one — mute it, because an axis a game multiplies by a steering angle must read
exactly zero or the kart creeps. One deadband in the sensor would be the wrong
shape for one of them, so there is none there.

Averaging is why the API has a sample/frame split, like `ms_enc`. The ICM-42688-P
runs at 1 kHz or more and a frame is 16.7 ms: ~17 samples arrive per frame.
Averaging cuts zero-mean noise by up to 4× for free, and at 0.01 °/s/√Hz that is
the difference between a deadband above the noise and one inside it. Past 64
samples a frame the extras are dropped rather than allowed to corrupt the mean.

### Calibration refuses, rather than storing rubbish

`ms_gyro_cal_end` has two refusals and both name a thing the player can do:

```
the console moved: x spread 16000 mdeg/s          (put it down properly)
put the console down: x reads 40000 mdeg/s        (it is not still — or dead)
```

"Failed" is not something a player can act on, so the routine says which. The
2-second window belongs to the shell (PLAT-019's UI); the module refuses below
200 samples, which at 1 kHz is 0.2 s — enough for the mean to mean something, and
invisible to a correct driver.

## ms_tilt — a rate turned into an angle you can steer with

A gyro measures rate; steering wants an angle ("bank 20° and the kart keeps
turning"). Integrating the rate alone drifts: 0.2 °/s of residual bias is 12° a
minute, which is a kart that steers itself into the barrier. So: complementary
filter. The gyro supplies the fast, noise-free derivative; the accelerometer
supplies the absolute reference that pins the integral down; `tau_ms` (800 ms)
decides the split.

### Conventions, stated once

Angles are milli-degrees and positive means what a **player** means:

| Axis | + direction | Sensor path |
|---|---|---|
| **pitch** | the top edge came toward the player (pull back / nose up) | `atan2(ay, az)`, from `+ω_x` |
| **roll** | the right edge went down (steer right) | `atan2(ax, az)`, from `+ω_y` |

Both are `atan2(axis, az)` with the sensor's own right-handed rates, so the two
paths agree in sign with **no negation anywhere** — the usual source of a flight
model that rolls the wrong way. The integer `atan2` is a Horner minimax series in
q16: **worst error 3 mdeg** over −80…80°, against libm.

### The accelerometer lies, and the filter knows it

In a racing game the device sits in a vehicle braking at 1 g, so the
accelerometer sees gravity plus the kart. Two guards:

| Guard | What it catches | Measured |
|---|---|---|
| **Magnitude** | `‖a‖` far from 1 g means linear acceleration is present; trust scales to zero over a 0.2 g band | 100 ms of 2 g moves the angle **0** mdeg |
| **Gate** | a reference angle more than 20° from the gyro-propagated one is not the same tilt, whatever the magnitude says — this is the per-axis work a single triaxial sample cannot do | a 45° jump from flat is ignored for 100 ms, then followed to 44 730 |

The gate has **hysteresis**, and it is the difference between a filter and a
broken one: once a disagreement survives 0.7 s the gate widens 4×, and it stays
wide until the error is back inside the normal band. Without that, the axis
accepts one step, re-gates, accepts one step, and crawls to the new angle for
minutes — which is what the first version of this file did, and what the
"a real move is gated briefly, then accepted" check exists to prevent.

A device held face-down or on edge (`az < 300 mg`) has no usable denominator:
trust goes to 0 and the angle is frozen rather than mirrored or exploded.

Long run: **20 minutes of 0.2 °/s residual bias moves the angle 151 mdeg**, where
the open loop would have been 7200. That is the number the whole filter exists
for.

## ms_motion — the three uses

The axis comes out in 16.16, the same unit as a VM register, so a game multiplies
it by a steering limit or a roll rate with no conversion.

| Use | Input | Deadband | Full | Expo | What the game does |
|---|---|---|---|---|---|
| **aim** | rate | 300 mdeg/s | 60 °/s | 0.63 | turn a view (cockpit look) |
| **steer** | absolute tilt | 4° | 32° | 0.75 | hold a steering angle |
| **fly** | rate | 250 mdeg/s | 90 °/s | 0.50 | integrate into pitch/roll rate |

Why those numbers:

- **Steer's 4° deadband is wrist slop** — a wheel you can hold without steering.
  Full lock at 32° is a comfortable bank for a device in two hands and short of
  the 45° where the gravity reference starts to compress. Expo is nearly linear
  because a kart has to be predictable; measured, 2° near centre moves the axis
  3548/65536 while 2° near lock moves it 6272 — the curve is there, not
  dominating.
- **Fly's half-cubic expo** gives finesse where a fighter needs it. 45 °/s of
  wrist is 20 294/65536, not half — the soft centre is doing its job.
- **Aim uses the same 0.3 °/s floor docs/33 publishes.** A shooter should use
  `ms_aim` for its merged encoder+gyro integrator; this preset is for a cockpit
  look, where there is no encoder to fight.

`invert` negates the axis and nothing else, so a player's inverted-Y preference
and a game's own sign mistake are both expressible.

## In a cart

Two opcodes, both reading the frame's conditioned input:

```
GYRO  dst, axes     dst = rate in deg/s, 16.16   (0 = x, 1 = y, 2 = z)
TILT  dst, axes     dst = angle in deg, 16.16    (0 = pitch, 1 = roll)
```

```
TILT  r1, 1                 ; roll, degrees in 16.16
LDI   r2, 21000             ; 32 deg of full lock
MUL   r1, r1, r2            ; steering angle in degrees
```

A cart that reads neither never sees motion, and a console with **no IMU fitted
at all** answers zero to both — so nothing has to be conditional on the hardware,
and a game that does not use motion does not care whether the part is there.
Nothing forces a cart to use the gyro; the opcode is the declaration.

## Simulating motion without a board

`mosaic run --script` now feeds the *raw* sensor, so a script exercises the whole
pipeline — bias, filter, axis — rather than a pre-baked angle:

```
0-17     gyro=0,66000,0  acc=342,0,940     # bank right at 66 deg/s ...
18-240   gyro=0,0,0      acc=342,0,940     # ... then wrist still, gravity holds 20 deg
```

```
mosaic run game.mcart --frames 240 --script bank.txt
motion: 240 frames, peak rate 66000 mdeg/s, peak tilt 21809 mdeg```


That line is the agent's eye on the sensor path, in the same spirit as `budget`'s
counters: if a script that should bank the console reports `peak tilt 0`, the bug
is in the pipeline and not in the art.

`mosaic run --save prefs.msav` reads the cart's settings before the first frame
(`docs/46`), and a record that says motion off suppresses the feed entirely — so
a script that banks the console reports nothing at all, exactly like a device
whose player flipped the switch.

## What is still hardware

- **PLAT-016** — the ICM-42688-P driver: ODR, range, FIFO, I²C. The module's only
  obligation from a driver is a burst of raw samples and a temperature, which is
  a deliberately small surface because that is the part that cannot be written
  without a board.
- **PLAT-019's UI** — the calibration button and its 2-second countdown.
- **PLAT-018's coefficient** — `tco_mdps_c[]` ships as 0 because measuring bias
  drift against die temperature needs the real part. A made-up coefficient moves
  the view in a way nobody can debug.
- **PLAT-024** — done: the player's sensitivity, invert and gyro-off choice
  persist per cart in the save image, and `device.conf` can veto motion
  console-wide. The record and the precedence are `docs/46`'s subject.

## Recipe: steering in a racing game

Engine side, once:

```c
ms_motion_t motion;
ms_motion_defaults(&motion);            /* gyro cfg + filter cfg */
ms_axis_cfg_t steer;
ms_motion_preset(&steer, MS_USE_STEER);  /* edit db/full/expo to taste */
```

Every frame:

```c
ms_motion_update(&motion, &device_frame, dt_ms);   /* dt_ms = 16 */
int32_t axis = ms_motion_tilt_axis(&motion, &steer, 1);   /* roll */
float   whe  = FX(axis) * MAX_STEER;               /* -1..1 scaled */
```

A kart should read `axis` as the **desired** steering angle and let its own tyre
model (weight transfer, understeer) decide what the wheels do. Read the axis as a
*rate of change of steering* and the car feels like a boat.

## Recipe: piloting

```c
ms_axis_cfg_t pitch, roll;
ms_motion_preset(&pitch, MS_USE_FLIGHT);   /* both axes, same preset */
ms_motion_preset(&roll,  MS_USE_FLIGHT);

int32_t r = ms_motion_rate_axis(&motion, &roll,  MS_GYRO_Y);  /* roll rate */
int32_t p = ms_motion_rate_axis(&motion, &pitch, MS_GYRO_X);  /* pitch rate */
bank   += FX(r) * MAX_ROLL_RATE  * dt;
nose_up += FX(p) * MAX_PITCH_RATE * dt;
```

The axis is a **commanded rate**, not an angle: an aircraft holds attitude when
the wrist stops, and the game integrating the axis is what makes that true. Yaw
stays on the encoder — a wrist cannot sustain a turn, which is the same reason
`docs/33` splits the two devices for aiming. Do not shoehorn the gyro into yaw
just because it is there.
