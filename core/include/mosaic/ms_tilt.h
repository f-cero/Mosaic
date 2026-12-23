/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_tilt.h: a gyro rate turned into an angle you can steer with
 * (docs/45).
 *
 * A gyro measures RATE. Steering and piloting want an angle: "hold the console
 * banked 20 degrees and the kart keeps turning". Integrating the rate alone
 * drifts — 0.2 deg/s of residual bias is 12 degrees a minute, which is a kart
 * that slowly steers itself into the barrier. So this is a complementary
 * filter: the gyro supplies the fast, noise-free derivative, the accelerometer
 * supplies the absolute reference that pins the integral down, and one time
 * constant decides the split.
 *
 * It refuses to trust the accelerometer when the accelerometer is lying, which
 * is the whole difficulty. In a racing game the device is in a vehicle that
 * brakes at 1 g: the gravity vector the accelerometer sees is gravity plus the
 * kart. Two protections, both testable:
 *
 *   MAGNITUDE   |a| far from 1 g means linear acceleration is present. Trust is
 *               scaled down over a 0.2 g band. It cannot say WHICH axis is
 *               corrupted — one triaxial sample cannot — so the next guard
 *               does the per-axis work.
 *   GATE        a reference angle that disagrees with the gyro-propagated angle
 *               by more than 20 degrees is not the same tilt, whatever the
 *               magnitude says. That axis is ignored until it agrees again,
 *               with the gate widened after 0.7 s so a genuine move to a new
 *               attitude is eventually accepted instead of being locked out.
 *
 * Angles are milli-degrees, like the rest of the aiming stack, and positive
 * means what a player means:
 *
 *   pitch  +  the top edge came toward the player  (pull back / nose up)
 *   roll   +  the right edge went down              (steer right)
 *
 * Both are `atan2(axis, az)` with the sensor's own right-handed rates, so the
 * two paths agree in sign with no negation anywhere. A device held face-down or
 * on edge has no usable denominator; `az < 300 mg` publishes trust 0 rather
 * than a mirrored or exploding angle.
 */
#ifndef MOSAIC_MS_TILT_H
#define MOSAIC_MS_TILT_H
#include "mosaic/ms_gyro.h"
#include <stdint.h>

typedef struct {
    int32_t tau_ms;          /* complementary time constant, 800 ms          */
    int32_t acc_trust_mg;    /* |a| - 1 g that takes trust to zero, 200 mg   */
    int32_t gate_mdeg;       /* disagreement that gates an axis, 20 deg      */
    int32_t gate_release_ms; /* gated this long, the gate widens 4x          */
} ms_tilt_cfg_t;

typedef struct {
    int32_t angle[2];        /* pitch, roll: milli-degrees                   */
    int32_t gated_ms[2];     /* how long each axis has been gated            */
    uint8_t trusted[2];
    uint8_t wide[2];      /* gate widened after a real move */
} ms_tilt_t;

void ms_tilt_defaults(ms_tilt_cfg_t *c);
void ms_tilt_init(ms_tilt_t *t, int32_t pitch_mdeg, int32_t roll_mdeg);

/* One frame. `rate_mdps` is the conditioned gyro rate (ms_gyro), `acc_mg` the
 * raw accelerometer in milli-g (1000 = 1 g). dt_ms is the frame's real time,
 * clamped to 1..100 ms so a stalled frame cannot jump the integral. */
void ms_tilt_step(ms_tilt_t *t, const ms_tilt_cfg_t *c,
                  const int32_t rate_mdps[MS_GYRO_AXES],
                  const int32_t acc_mg[MS_GYRO_AXES], int32_t dt_ms);

/* Exposed because the test holds them to a number: atan2 in milli-degrees. */
int32_t ms_tilt_atan2_mdeg(int32_t y, int32_t x);

#endif
