/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_motion.c: sensor pipeline and the three uses. See ms_motion.h. */
#include "mosaic/ms_motion.h"
#include <string.h>

void ms_motion_defaults(ms_motion_t *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    ms_gyro_init(&m->gyro);
    ms_tilt_init(&m->tilt, 0, 0);
    ms_gyro_defaults(&m->gcfg);
    ms_tilt_defaults(&m->tcfg);
}

void ms_motion_preset(ms_axis_cfg_t *c, ms_use_t use)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->expo_q8 = 256;
    switch (use) {
    case MS_USE_STEER:
        /* Absolute tilt. 4 degrees of deadband is wrist slop — a wheel you can
         * hold without steering. Full lock at 32 degrees, which is a comfortable
         * bank for a device held in two hands and far short of the 45 where the
         * accelerometer reference starts to compress. Expo is nearly linear:
         * a kart has to be predictable, and a curve near centre reads as lag. */
        c->db_mdeg   = 4 * 1000;
        c->full_mdeg = 32 * 1000;
        c->expo_q8   = 192;
        /* the rate path is unused for steering, but a game may mix both */
        c->db_mdps   = 400;
        c->full_mdps = 90 * 1000;
        break;
    case MS_USE_FLIGHT:
        /* Wrist commands a rate. 250 mdeg/s of deadband sits above the sensor's
         * zero-rate noise, 90 deg/s of wrist is full deflection, and half-cubic
         * expo gives finesse where a fighter needs it. The game integrates the
         * axis into bank and pitch — an aircraft holds attitude when the wrist
         * stops, which is the difference from steering. */
        c->db_mdps   = 250;
        c->full_mdps = 90 * 1000;
        c->expo_q8   = 128;
        c->db_mdeg   = 3 * 1000;
        c->full_mdeg = 40 * 1000;
        break;
    case MS_USE_AIM:
    default:
        /* Cockpit look, not a shooter's merged integrator (ms_aim). The floor is
         * the same 0.3 deg/s docs/33 publishes, and 60 deg/s of wrist is a full
         * turn of the view. */
        c->db_mdps   = 300;
        c->full_mdps = 60 * 1000;
        c->expo_q8   = 160;
        c->db_mdeg   = 3 * 1000;
        c->full_mdeg = 30 * 1000;
        break;
    }
}

/* Deadband, scale over the live range, expo, saturate, sign. The deadband is
 * hard here and soft in ms_aim on purpose: a view that sits still under noise
 * wants the floor subtracted (so a slow correction is still linear), while an
 * axis a game multiplies by a steering angle must read exactly zero or a kart
 * creeps. */
static int32_t shape(const ms_axis_cfg_t *c, int32_t v, int32_t db, int32_t full)
{
    int32_t s = v < 0 ? -1 : 1;
    int64_t m = v < 0 ? -(int64_t)v : v;
    if (db < 0) db = 0;
    if (full <= db) full = db + 1;
    if (m <= db) return 0;
    int32_t y;
    if (m >= full) {
        y = MS_FIX_ONE;                      /* past full is still full */
    } else {
        int32_t x = (int32_t)(((m - db) << 16) / (full - db));   /* q16, 0..1 */
        int64_t x2 = ((int64_t)x * x) >> 16;                     /* q16, 0..1 */
        int64_t w = c->expo_q8 + (((int64_t)(256 - c->expo_q8) * x2) / 65536);
        y = (int32_t)(((int64_t)x * w) / 256);
    }
    if (c->invert) y = -y;
    return s < 0 ? -y : y;
}

int32_t ms_axis_rate(const ms_axis_cfg_t *c, int32_t mdps)
{
    if (!c) return 0;
    return shape(c, mdps, c->db_mdps, c->full_mdps);
}

int32_t ms_axis_tilt(const ms_axis_cfg_t *c, int32_t mdeg)
{
    if (!c) return 0;
    return shape(c, mdeg, c->db_mdeg, c->full_mdeg);
}

int32_t ms_motion_rate_axis(const ms_motion_t *m, const ms_axis_cfg_t *c, int axis)
{
    if (!m || !c || axis < 0 || axis >= MS_GYRO_AXES) return 0;
    return ms_axis_rate(c, m->gyro.rate[axis]);
}

int32_t ms_motion_tilt_axis(const ms_motion_t *m, const ms_axis_cfg_t *c, int axis)
{
    if (!m || !c || axis < 0 || axis >= 2) return 0;
    return ms_axis_tilt(c, m->tilt.angle[axis]);
}

static int32_t deg_fix(int32_t mdeg)
{
    /* milli-degrees -> degrees in 16.16. 250 deg/s and 180 deg both fit. */
    return (int32_t)(((int64_t)mdeg * MS_FIX_ONE) / 1000);
}

void ms_motion_update(ms_motion_t *m, const ms_motion_in_t *in, int dt_ms)
{
    if (!m) return;
    if (!in || in->count == 0) {
        /* No IMU fitted, or the driver failed this frame. Publish zeros: a cart
         * reading GYRO/TILT keeps running and simply never sees motion, which
         * is the honest result of a console without the part. */
        memset(m->rate_dps, 0, sizeof(m->rate_dps));
        memset(m->tilt_deg, 0, sizeof(m->tilt_deg));
        m->present = 0;
        return;
    }

    int n = in->count > MS_MOTION_MAX_SAMPLES ? MS_MOTION_MAX_SAMPLES : in->count;
    for (int i = 0; i < n; i++) ms_gyro_sample(&m->gyro, in->rate_mdps[i]);
    ms_gyro_frame(&m->gyro, &m->gcfg, in->temp_mc);
    ms_tilt_step(&m->tilt, &m->tcfg, m->gyro.rate, in->acc_mg, dt_ms);

    for (int i = 0; i < MS_GYRO_AXES; i++) m->rate_dps[i] = deg_fix(m->gyro.rate[i]);
    m->tilt_deg[0] = deg_fix(m->tilt.angle[0]);
    m->tilt_deg[1] = deg_fix(m->tilt.angle[1]);
    m->present = 1;
}
