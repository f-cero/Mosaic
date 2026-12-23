/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_motion.h: the gyro, for everything that is not aiming at a
 * person (docs/45).
 *
 * ms_aim merges an encoder and a gyro into one yaw for a shooter. That is the
 * right answer for a shooter and the wrong answer for a kart, where the player
 * wants to bank the console and hold a steering angle, or for a flight model,
 * where the wrist commands a rate of roll and the aircraft keeps the attitude
 * when the wrist stops. Three consumers, one sensor, one conditioning path:
 *
 *   sensor  ->  ms_gyro   bias, temperature, clamp          (always)
 *           ->  ms_tilt   rate + gravity -> absolute angles  (steer)
 *           ->  ms_motion shape -> axis in [-1, 1]           (per use)
 *
 * The axis comes out in 16.16 so it is the same unit as a VM register and can
 * be multiplied by a steering limit or a roll rate without a conversion.
 *
 * What it deliberately does not do: decide that this cart should use the gyro.
 * A cart asks by reading GYRO/TILT; a cart that never asks never sees motion,
 * and the console works with no IMU fitted at all. Motion is a control the
 * player can also turn off (comfort), so nothing here gates anything.
 */
#ifndef MOSAIC_MS_MOTION_H
#define MOSAIC_MS_MOTION_H

#include "mosaic/ms_gyro.h"
#include "mosaic/ms_tilt.h"
#include "mosaic/ms_types.h"

#define MS_MOTION_MAX_SAMPLES 32    /* per frame; 32 * 62.5 Hz ~ 2 kHz ceiling */

typedef enum {
    MS_USE_AIM = 0,     /* look around / turn a view        (rate, soft centre) */
    MS_USE_STEER,       /* bank to steer                    (absolute tilt)     */
    MS_USE_FLIGHT,      /* wrist commands a rate of roll    (rate, fine centre) */
    MS_USE_COUNT
} ms_use_t;

typedef struct {
    int32_t db_mdps;      /* deadband on the RATE path, mdeg/s                  */
    int32_t full_mdps;    /* rate that gives full axis, mdeg/s                  */
    int32_t db_mdeg;      /* deadband on the TILT path, mdeg                    */
    int32_t full_mdeg;    /* tilt that gives full axis, mdeg                    */
    int32_t expo_q8;      /* 256 = linear; 128 = half cubic (soft near centre)  */
    int32_t invert;
} ms_axis_cfg_t;

/* One frame of device input, as the driver actually has it: several raw rate
 * samples (1 kHz sensor, 60 Hz frame), one accelerometer sample, one
 * temperature. count == 0 means no IMU is present. */
typedef struct {
    int32_t rate_mdps[MS_MOTION_MAX_SAMPLES][MS_GYRO_AXES];
    int32_t acc_mg[MS_GYRO_AXES];
    int32_t temp_mc;
    uint8_t count;
} ms_motion_in_t;

typedef struct {
    ms_gyro_t     gyro;
    ms_tilt_t     tilt;
    ms_gyro_cfg_t gcfg;
    ms_tilt_cfg_t tcfg;
    /* cart-facing, 16.16: rate in deg/s, angle in deg */
    int32_t rate_dps[MS_GYRO_AXES];
    int32_t tilt_deg[2];
    uint8_t present;
} ms_motion_t;

void ms_motion_defaults(ms_motion_t *m);
void ms_motion_update(ms_motion_t *m, const ms_motion_in_t *in, int dt_ms);

/* The tuning each use ships with. A game may edit the struct afterwards; the
 * presets are the starting point that makes the first build feel right. */
void ms_motion_preset(ms_axis_cfg_t *c, ms_use_t use);

/* Shape one reading into an axis. Symmetric, deadbanded, expo'd, saturated. */
int32_t ms_axis_rate(const ms_axis_cfg_t *c, int32_t mdps);
int32_t ms_axis_tilt(const ms_axis_cfg_t *c, int32_t mdeg);

/* The two calls a game makes. axis: MS_GYRO_X/Y/Z for rate, 0/1 for tilt. */
int32_t ms_motion_rate_axis(const ms_motion_t *m, const ms_axis_cfg_t *c, int axis);
int32_t ms_motion_tilt_axis(const ms_motion_t *m, const ms_axis_cfg_t *c, int axis);

#endif
