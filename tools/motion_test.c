/* SPDX-License-Identifier: Apache-2.0 */
/* ms_motion acceptance test (docs/45): the axis a kart, a fighter and a cockpit
 * all read from one sensor. The numbers here are the ones docs/45 quotes. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_aim.h"
#include "mosaic/ms_motion.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

static int32_t iabs32(int32_t v) { return v < 0 ? -v : v; }

/* Fill a frame with `n` identical raw samples: the shape a driver produces. */
static void feed(ms_motion_t *m, int32_t rx, int32_t ry, int32_t rz,
                 int32_t ax, int32_t ay, int32_t az, int n)
{
    ms_motion_in_t in;
    memset(&in, 0, sizeof in);
    for (int i = 0; i < n && i < MS_MOTION_MAX_SAMPLES; i++) {
        in.rate_mdps[i][0] = rx;
        in.rate_mdps[i][1] = ry;
        in.rate_mdps[i][2] = rz;
    }
    in.acc_mg[0] = ax; in.acc_mg[1] = ay; in.acc_mg[2] = az;
    in.temp_mc = 25000;
    in.count = (uint8_t)n;
    ms_motion_update(m, &in, 17);
}

int main(void)
{
    ms_axis_cfg_t steer, flight, aim;
    ms_motion_preset(&steer, MS_USE_STEER);
    ms_motion_preset(&flight, MS_USE_FLIGHT);
    ms_motion_preset(&aim, MS_USE_AIM);

    /* 1. the presets are the ones the docs describe */
    {
        snprintf(buf, sizeof buf, "steer %d-%d mdeg, flight %d-%d mdps, aim %d-%d mdps",
                 steer.db_mdeg, steer.full_mdeg, flight.db_mdps, flight.full_mdps,
                 aim.db_mdps, aim.full_mdps);
        check("each use ships its own deadband and range",
              steer.db_mdeg == 4000 && steer.full_mdeg == 32000 &&
              flight.db_mdps == 250 && flight.full_mdps == 90000 &&
              aim.db_mdps == 300 && aim.full_mdps == 60000, buf);
    }

    /* 2. steering: deadband, half lock, full lock, past full */
    {
        int32_t a0 = ms_axis_tilt(&steer, 0);
        int32_t a1 = ms_axis_tilt(&steer, 3999);
        int32_t a2 = ms_axis_tilt(&steer, 4000);
        int32_t a3 = ms_axis_tilt(&steer, 18000);
        int32_t a4 = ms_axis_tilt(&steer, 32000);
        int32_t a5 = ms_axis_tilt(&steer, 90000);
        snprintf(buf, sizeof buf, "0=%d 3999=%d 4000=%d 18k=%d 32k=%d 90k=%d",
                 a0, a1, a2, a3, a4, a5);
        check("steering is dead at rest and saturates at full lock",
              a0 == 0 && a1 == 0 && a2 == 0 && iabs32(a3 - 26624) <= 64 &&
              a4 == MS_FIX_ONE && a5 == MS_FIX_ONE, buf);
    }

    /* 3. the axis is symmetric, so left and right turn equally hard */
    {
        int32_t worst = 0;
        for (int32_t v = 0; v <= 60000; v += 1500) {
            int32_t p = ms_axis_tilt(&steer, v), n = ms_axis_tilt(&steer, -v);
            if (iabs32(p + n) > worst) worst = iabs32(p + n);
        }
        snprintf(buf, sizeof buf, "worst asymmetry %d of 65536 over 41 samples", worst);
        check("left and right are the same axis inverted", worst <= 1, buf);
    }

    /* 4. expo: the centre is finer than the rim */
    {
        int32_t step_c = ms_axis_tilt(&steer, 8000)  - ms_axis_tilt(&steer, 6000);
        int32_t step_r = ms_axis_tilt(&steer, 30000) - ms_axis_tilt(&steer, 28000);
        snprintf(buf, sizeof buf, "2 deg near centre = %d, near lock = %d", step_c, step_r);
        check("near centre moves the axis less than near full lock",
              step_r > step_c * 3 / 2, buf);
    }

    /* 5. flight: wrist rate to axis, and the deadband below noise */
    {
        int32_t zero = ms_axis_rate(&flight, 250);
        int32_t half = ms_axis_rate(&flight, 45000);
        int32_t full = ms_axis_rate(&flight, 90000);
        int32_t neg  = ms_axis_rate(&flight, -45000);
        snprintf(buf, sizeof buf, "250=%d 45deg/s=%d 90deg/s=%d -45=%d",
                 zero, half, full, neg);
        check("flight maps a wrist rate to a bounded axis",
              zero == 0 && full == MS_FIX_ONE && half > 18000 && half < 23000 &&
              neg == -half, buf);
    }

    /* 6. invert flips the sign and nothing else */
    {
        ms_axis_cfg_t inv = steer;
        inv.invert = 1;
        int32_t a = ms_axis_tilt(&steer, 20000), b = ms_axis_tilt(&inv, 20000);
        snprintf(buf, sizeof buf, "%d vs inverted %d", a, b);
        check("invert negates the axis", b == -a && a != 0, buf);
    }

    /* 7. no IMU: zeros, and the game keeps running */
    {
        ms_motion_t m; ms_motion_defaults(&m);
        ms_motion_in_t in; memset(&in, 0, sizeof in);
        ms_motion_update(&m, &in, 17);
        int32_t axis = ms_motion_tilt_axis(&m, &steer, 0);
        snprintf(buf, sizeof buf, "present=%d axis=%d", m.present, axis);
        check("a console with no IMU reports no motion, not garbage",
              !m.present && axis == 0 && m.rate_dps[0] == 0, buf);
    }

    /* 8. a yaw rate does not leak into pitch or roll */
    {
        ms_motion_t m; ms_motion_defaults(&m);
        for (int i = 0; i < 60; i++) feed(&m, 0, 0, 30 * MS_DEG, 0, 0, 1000, 4);
        snprintf(buf, sizeof buf, "yaw 30 deg/s -> rate x=%d y=%d z=%d, tilt %d/%d",
                 m.rate_dps[0], m.rate_dps[1], m.rate_dps[2],
                 m.tilt_deg[0], m.tilt_deg[1]);
        check("the axes stay separate",
              m.rate_dps[2] > 0 && m.rate_dps[0] == 0 && m.rate_dps[1] == 0 &&
              m.tilt_deg[0] == 0 && m.tilt_deg[1] == 0, buf);
    }

    /* 9. steering through the sensor, the way a player does it: the wrist
     * banks at 66 deg/s for a third of a second, then holds. The gyro has to
     * carry the move (no waiting for a filter) and gravity has to hold it. */
    {
        ms_motion_t m; ms_motion_defaults(&m);
        for (int i = 0; i < 20; i++) feed(&m, 0, 66 * MS_DEG, 0, 342, 0, 940, 4);
        int32_t during = m.tilt.angle[1];
        for (int i = 0; i < 160; i++) feed(&m, 0, 0, 0, 342, 0, 940, 4);
        int32_t axis = ms_motion_tilt_axis(&m, &steer, 1);
        snprintf(buf, sizeof buf, "banked 22 deg in 0.34 s -> %d, held -> %d, axis %d",
                 during, m.tilt.angle[1], axis);
        check("banking the console steers it, immediately and then held",
              during >= 20000 && iabs32(m.tilt.angle[1] - 20000) <= 500 &&
              axis > 25000 && axis < 40000, buf);
    }

    /* 10. determinism: same feed, same axes, to the bit */
    {
        ms_motion_t a, b;
        ms_motion_defaults(&a); ms_motion_defaults(&b);
        for (int i = 0; i < 500; i++) {
            int32_t rx = ((i * 7919) % 120000) - 60000;
            int32_t ry = ((i * 104729) % 90000) - 45000;
            int32_t ax = ((i * 37) % 900) - 450;
            int32_t ay = ((i * 53) % 900) - 450;
            feed(&a, rx, ry, 0, ax, ay, 866, 4);
            feed(&b, rx, ry, 0, ax, ay, 866, 4);
        }
        int same = memcmp(a.rate_dps, b.rate_dps, sizeof a.rate_dps) == 0 &&
                   memcmp(a.tilt_deg, b.tilt_deg, sizeof a.tilt_deg) == 0;
        snprintf(buf, sizeof buf, "500 frames x 4 samples: %s", same ? "identical" : "diverged");
        check("the whole pipeline is exact integer arithmetic", same, buf);
    }

    /* 11. the seam: a gyro from THIS pipeline feeding ms_aim still never fights
     * the encoder. This is the "used in a lot of places" property — ms_aim is a
     * consumer of the conditioned rate, not of a hand-filled struct. */
    {
        ms_motion_t m; ms_motion_defaults(&m);
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_cfg_t ac; ms_aim_defaults(&ac);
        int flips = 0, prev = 0;
        for (int i = 0; i < 240; i++) {
            int32_t jitter = (i & 1) ? 2000 : 600;
            feed(&m, jitter, 0, 0, 0, 0, 1000, 4);
            ms_aim_in_t in;
            memset(&in, 0, sizeof in);
            in.enc_delta = 1;
            in.gyro_mdps = m.gyro.rate[MS_GYRO_X];
            int32_t t = ms_aim_step(&a, &ac, &in);
            if (prev && ((t > 0) != (prev > 0))) flips++;
            prev = t;
        }
        snprintf(buf, sizeof buf, "%d reversals over 240 frames of pan + jitter", flips);
        check("ms_aim consumes the conditioned rate with no oscillation", flips == 0, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
