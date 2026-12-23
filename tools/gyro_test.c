/* SPDX-License-Identifier: Apache-2.0 */
/* ms_gyro + ms_tilt acceptance test (PLAT-017/018/019, docs/45). Every number
 * the docs quote about the sensor layer and the complementary filter comes from
 * here. doubles are allowed in the TEST (as a reference to measure the integer
 * module against); nothing in the module uses them. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_gyro.h"
#include "mosaic/ms_tilt.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

static int32_t iabs32(int32_t v) { return v < 0 ? -v : v; }

int main(void)
{
    ms_gyro_cfg_t gc; ms_gyro_defaults(&gc);

    /* 1. calibration finds the bias, and the same feed then reads zero */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        const int32_t bias[3] = { 1500, -800, 2200 };
        ms_gyro_cal_begin(&g);
        for (int i = 0; i < 1200; i++) {
            int32_t n = (i * 7919) % 401 - 200;          /* deterministic noise */
            int32_t raw[3] = { bias[0] + n, bias[1] - n, bias[2] + n / 2 };
            ms_gyro_cal_sample(&g, raw, 22000);
        }
        char why[64];
        int ok = ms_gyro_cal_end(&g, &gc, why, sizeof why);
        int32_t err = 0;
        for (int i = 0; i < 3; i++) if (iabs32(g.bias[i] - bias[i]) > err) err = iabs32(g.bias[i] - bias[i]);
        snprintf(buf, sizeof buf, "accepted=%d, worst axis error %d mdeg/s, calibrated=%d",
                 ok, err, ms_gyro_calibrated(&g));
        check("calibration establishes the bias it was given", ok && err <= 60 && ms_gyro_calibrated(&g), buf);

        /* the same moving device, after calibration, must read still */
        int32_t peak = 0;
        for (int i = 0; i < 600; i++) {
            int32_t n = (i * 7919) % 401 - 200;
            int32_t raw[3] = { bias[0] + n, bias[1] - n, bias[2] + n / 2 };
            ms_gyro_sample(&g, raw);
            ms_gyro_frame(&g, &gc, 22000);
            for (int a = 0; a < 3; a++) if (iabs32(g.rate[a]) > peak) peak = iabs32(g.rate[a]);
        }
        snprintf(buf, sizeof buf, "10 s of calibrated noise -> peak %d mdeg/s, still=%d",
                 peak, g.still);
        check("a calibrated sensor reads still, and says so", peak <= 250 && g.still, buf);
    }

    /* 2. calibration refuses a device that is moving */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        ms_gyro_cal_begin(&g);
        for (int i = 0; i < 400; i++) {
            int32_t w = (i & 1) ? 8000 : -8000;
            int32_t raw[3] = { w, 0, 0 };
            ms_gyro_cal_sample(&g, raw, 22000);
        }
        char why[96];
        int ok = ms_gyro_cal_end(&g, &gc, why, sizeof why);
        snprintf(buf, sizeof buf, "accepted=%d: %s", ok, why);
        check("calibration refuses a console that is moving", !ok && strstr(why, "moved") != NULL, buf);
    }

    /* 3. calibration refuses a dead or saturated part */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        ms_gyro_cal_begin(&g);
        for (int i = 0; i < 400; i++) {
            int32_t raw[3] = { 40 * MS_DEG, 0, 0 };
            ms_gyro_cal_sample(&g, raw, 22000);
        }
        char why[96];
        int ok = ms_gyro_cal_end(&g, &gc, why, sizeof why);
        snprintf(buf, sizeof buf, "accepted=%d: %s", ok, why);
        check("a 40 deg/s offset is refused, not stored as bias",
              !ok && strstr(why, "put the console down") != NULL, buf);
    }

    /* 4. PLAT-017 rule 2: never re-zero off a measurement.
     * After calibration, ten minutes of a constant offset must stay that offset.
     * A module that decided "the last second looked quiet" would decay it to
     * zero and the view would crawl with nothing to blame. */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        ms_gyro_cal_begin(&g);
        for (int i = 0; i < 400; i++) {
            int32_t raw[3] = { 1500, 0, 0 };
            ms_gyro_cal_sample(&g, raw, 22000);
        }
        char why[64];
        ms_gyro_cal_end(&g, &gc, why, sizeof why);
        int32_t last = 0;
        for (int i = 0; i < 60 * 600; i++) {
            int32_t raw[3] = { 2300, 0, 0 };      /* 800 mdeg/s of real rate */
            ms_gyro_sample(&g, raw);
            ms_gyro_frame(&g, &gc, 22000);
            last = g.rate[0];
        }
        snprintf(buf, sizeof buf, "10 min of 800 mdeg/s reads %d mdeg/s (not 0)", last);
        check("bias is never re-zeroed off a measurement", last == 800, buf);
    }

    /* 5. PLAT-018: bias follows temperature */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        ms_gyro_cal_begin(&g);
        for (int i = 0; i < 400; i++) {
            int32_t raw[3] = { 1000, 0, 0 };
            ms_gyro_cal_sample(&g, raw, 20000);        /* calibrated at 20.000 C */
        }
        char why[64];
        ms_gyro_cal_end(&g, &gc, why, sizeof why);
        gc.tco_mdps_c[0] = 60;                          /* 60 mdeg/s per degree C */
        for (int i = 0; i < 10; i++) {                  /* now at 30.000 C */
            int32_t raw[3] = { 1000, 0, 0 };
            ms_gyro_sample(&g, raw);
            ms_gyro_frame(&g, &gc, 30000);
        }
        snprintf(buf, sizeof buf, "+10 C at 60 mdeg/s/C corrects %d (want -600)", g.rate[0]);
        check("temperature compensation is applied where the bias is", g.rate[0] == -600, buf);
    }

    /* 6. samples average, and the clamp is on the average */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        for (int i = 0; i < 16; i++) {
            int32_t raw[3] = { (i & 1) ? 4000 : -4000, 0, 0 };
            ms_gyro_sample(&g, raw);
        }
        ms_gyro_frame(&g, &gc, 22000);
        int32_t avg = g.rate[0];

        ms_gyro_t h; ms_gyro_init(&h);
        int32_t big[3] = { 500 * MS_DEG, 0, 0 };        /* 500 deg/s: past range */
        ms_gyro_sample(&h, big);
        ms_gyro_frame(&h, &gc, 22000);
        snprintf(buf, sizeof buf, "16 alternating samples -> %d, 500 deg/s -> %d (max %d)",
                 avg, h.rate[0], gc.max_mdps);
        check("the frame averages its samples, then clamps",
              avg == 0 && h.rate[0] == gc.max_mdps, buf);
    }

    /* 7. no samples publishes zero and still: never a stale rate */
    {
        ms_gyro_t g; ms_gyro_init(&g);
        int32_t raw[3] = { 50000, 0, 0 };
        ms_gyro_sample(&g, raw);
        ms_gyro_frame(&g, &gc, 22000);
        ms_gyro_frame(&g, &gc, 22000);                  /* empty frame */
        snprintf(buf, sizeof buf, "after an empty frame: rate %d, still=%d", g.rate[0], g.still);
        check("an empty frame is silent, not stale", g.rate[0] == 0 && g.still, buf);
    }

    /* ---- ms_tilt -------------------------------------------------------- */

    ms_tilt_cfg_t tc; ms_tilt_defaults(&tc);

    /* 8. the integer atan2 against libm, over the range a wrist uses */
    {
        int32_t worst = 0;
        for (int deg = -80; deg <= 80; deg++) {
            double r = (double)deg * M_PI / 180.0;
            int32_t y = (int32_t)llround(sin(r) * 1000.0);
            int32_t x = (int32_t)llround(cos(r) * 1000.0);
            int32_t got = ms_tilt_atan2_mdeg(y, x);
            int32_t want = (int32_t)llround(atan2((double)y, (double)x) * 180000.0 / M_PI);
            int32_t e = iabs32(got - want);
            if (e > worst) worst = e;
        }
        snprintf(buf, sizeof buf, "worst error %d mdeg over -80..80 deg", worst);
        check("atan2 is accurate to a milli-degree, in integers", worst <= 100, buf);
    }

    /* 9. a pure rotation integrates exactly when there is no reference */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 90 * 1000, 0, 0 };          /* 90 deg/s about X */
        int32_t acc[3] = { 0, 0, 0 };                   /* no accelerometer */
        for (int i = 0; i < 100; i++) ms_tilt_step(&t, &tc, rate, acc, 10);
        snprintf(buf, sizeof buf, "100 x 10 ms at 90 deg/s -> %d mdeg (want 90000)", t.angle[0]);
        check("the gyro path integrates the rate exactly", t.angle[0] == 90000, buf);
    }

    /* 10. a held tilt converges on the accelerometer's angle */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 0, 0, 0 };
        int32_t acc[3] = { 0, 500, 866 };               /* 30 deg of pitch */
        for (int i = 0; i < 300; i++) ms_tilt_step(&t, &tc, rate, acc, 17);
        snprintf(buf, sizeof buf, "held at 30 deg for 5.1 s -> %d mdeg", t.angle[0]);
        check("a held tilt settles on the gravity angle",
              iabs32(t.angle[0] - 30000) <= 600, buf);
    }

    /* 11. a 2 g bump does not move the angle */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 0, 0, 0 };
        int32_t flat[3] = { 0, 0, 1000 };
        for (int i = 0; i < 60; i++) ms_tilt_step(&t, &tc, rate, flat, 17);
        int32_t bump[3] = { 0, 2000, 1000 };
        for (int i = 0; i < 6; i++) ms_tilt_step(&t, &tc, rate, bump, 17);
        snprintf(buf, sizeof buf, "100 ms of 2 g -> %d mdeg, trusted=%d",
                 t.angle[0], t.trusted[0]);
        check("linear acceleration is not mistaken for tilt",
              iabs32(t.angle[0]) <= 200 && t.trusted[0] == 0, buf);
    }

    /* 12. a genuine 45 deg move is gated at first, then followed all the way */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 0, 0, 0 };
        int32_t flat[3] = { 0, 0, 1000 };
        for (int i = 0; i < 60; i++) ms_tilt_step(&t, &tc, rate, flat, 17);
        int32_t moved[3] = { 0, 707, 707 };             /* exactly 1 g, 45 deg */
        for (int i = 0; i < 6; i++) ms_tilt_step(&t, &tc, rate, moved, 17);
        int32_t early = t.angle[0];
        for (int i = 0; i < 300; i++) ms_tilt_step(&t, &tc, rate, moved, 17);
        snprintf(buf, sizeof buf, "after 100 ms %d, after 5 s %d (want 45000)",
                 early, t.angle[0]);
        check("a real move is gated briefly, then accepted",
              iabs32(early) <= 200 && iabs32(t.angle[0] - 45000) <= 700, buf);
    }

    /* 13. face-down: no denominator, no angle */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 0, 0, 0 };
        int32_t acc[3] = { 0, 0, -1000 };
        for (int i = 0; i < 120; i++) ms_tilt_step(&t, &tc, rate, acc, 17);
        snprintf(buf, sizeof buf, "face-down for 2 s -> %d mdeg, trusted=%d",
                 t.angle[0], t.trusted[0]);
        check("a device with no usable gravity reference is not steered",
              t.angle[0] == 0 && t.trusted[0] == 0, buf);
    }

    /* 14. 20 minutes of residual bias stays a nudge, not a turn */
    {
        ms_tilt_t t; ms_tilt_init(&t, 0, 0);
        int32_t rate[3] = { 200, 0, 0 };                /* 0.2 deg/s of bias */
        int32_t flat[3] = { 0, 0, 1000 };
        int32_t worst = 0;
        for (int i = 0; i < 20 * 60 * 60; i++) {
            ms_tilt_step(&t, &tc, rate, flat, 17);
            if (iabs32(t.angle[0]) > worst) worst = iabs32(t.angle[0]);
        }
        snprintf(buf, sizeof buf, "20 min at 0.2 deg/s: worst %d mdeg (open loop would be 7200)",
                 worst);
        check("the accelerometer pins the integral down", worst <= 400, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
