/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_gyro.c: bias, temperature, clamp. See ms_gyro.h. */
#include "mosaic/ms_gyro.h"
#include <stdio.h>
#include <string.h>

/* The floor that makes an average mean something. The shell owns the 2 s
 * window PLAT-019 promises; this is the number of samples below which `end`
 * refuses rather than storing a bias drawn from three reads. At the ICM's
 * 1 kHz that is 0.2 s, so a correct driver never notices it. */
#define MS_GYRO_CAL_MIN 200

void ms_gyro_defaults(ms_gyro_cfg_t *c)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->max_mdps        = 250 * MS_DEG;   /* docs/24: the range aiming happens in */
    c->still_mdps      = 700;            /* 0.7 deg/s peak: nothing is holding it */
    c->cal_spread_mdps = 4000;           /* 4 deg/s peak-to-peak is a hand at rest */
    c->cal_max_mdps    = 30 * MS_DEG;    /* a mean above this is not a bias */
    /* tco stays 0: unmeasured, and a made-up coefficient is worse than none. */
}

void ms_gyro_init(ms_gyro_t *g)
{
    if (!g) return;
    memset(g, 0, sizeof(*g));
}

int ms_gyro_calibrated(const ms_gyro_t *g) { return g ? (int)g->calibrated : 0; }

void ms_gyro_cal_begin(ms_gyro_t *g)
{
    if (!g) return;
    memset(g->cal_sum, 0, sizeof(g->cal_sum));
    for (int i = 0; i < MS_GYRO_AXES; i++) {
        g->cal_lo[i] = INT32_MAX;
        g->cal_hi[i] = INT32_MIN;
    }
    g->cal_n = 0;
    g->cal_temp = 0;
    g->cal_active = 1;
}

int ms_gyro_cal_sample(ms_gyro_t *g, const int32_t raw_mdps[MS_GYRO_AXES],
                       int32_t temp_mc)
{
    if (!g || !raw_mdps || !g->cal_active) return -1;
    for (int i = 0; i < MS_GYRO_AXES; i++) {
        int32_t r = raw_mdps[i];
        g->cal_sum[i] += r;
        if (r < g->cal_lo[i]) g->cal_lo[i] = r;
        if (r > g->cal_hi[i]) g->cal_hi[i] = r;
    }
    g->cal_n++;
    g->cal_temp = temp_mc;      /* the last sample's temperature is close enough
                                 * for a 2 s window: die temperature moves in
                                 * tenths of a degree per second at most */
    return 0;
}

static int32_t ms_gyro_abs_local(int32_t v) { return v < 0 ? -v : v; }

int ms_gyro_cal_end(ms_gyro_t *g, const ms_gyro_cfg_t *c, char *why, size_t cap)
{
    if (why && cap) why[0] = 0;
    if (!g || !c) return 0;
    if (!g->cal_active) {
        if (why && cap) snprintf(why, cap, "no calibration running");
        return 0;
    }
    g->cal_active = 0;

    if (g->cal_n < MS_GYRO_CAL_MIN) {
        if (why && cap)
            snprintf(why, cap, "only %ld samples, need %d",
                     (long)g->cal_n, MS_GYRO_CAL_MIN);
        return 0;
    }

    /* Two refusals, and both are things a player can fix by putting the console
     * down. A spread means it moved; a large mean means it is still moving (or
     * the part is dead), and neither is a bias. */
    for (int i = 0; i < MS_GYRO_AXES; i++) {
        const char *ax = i == 0 ? "x" : i == 1 ? "y" : "z";
        int32_t spread = g->cal_hi[i] - g->cal_lo[i];
        if (spread > c->cal_spread_mdps) {
            if (why && cap)
                snprintf(why, cap, "the console moved: %s spread %ld mdeg/s",
                         ax, (long)spread);
            return 0;
        }
        int32_t mean = (int32_t)(g->cal_sum[i] / g->cal_n);
        if (ms_gyro_abs_local(mean) > c->cal_max_mdps) {
            if (why && cap)
                snprintf(why, cap, "put the console down: %s reads %ld mdeg/s",
                         ax, (long)mean);
            return 0;
        }
    }

    for (int i = 0; i < MS_GYRO_AXES; i++)
        g->bias[i] = (int32_t)(g->cal_sum[i] / g->cal_n);
    g->temp_c0 = g->cal_temp;
    g->calibrated = 1;
    return 1;
}

void ms_gyro_sample(ms_gyro_t *g, const int32_t raw_mdps[MS_GYRO_AXES])
{
    if (!g || !raw_mdps) return;
    if (g->n >= MS_GYRO_MAX_SAMPLES) return;   /* drop: never corrupt the mean */
    for (int i = 0; i < MS_GYRO_AXES; i++) g->acc[i] += raw_mdps[i];
    g->n++;
}

void ms_gyro_frame(ms_gyro_t *g, const ms_gyro_cfg_t *c, int32_t temp_mc)
{
    if (!g || !c) return;
    if (g->n == 0) {
        /* No samples is a driver failure, not a still hand. Publish zero AND
         * still so nothing integrates a stale rate into a view. */
        memset(g->rate, 0, sizeof(g->rate));
        g->peak = 0;
        g->still = 1;
        return;
    }

    int32_t peak = 0;
    for (int i = 0; i < MS_GYRO_AXES; i++) {
        int64_t n = g->n;
        int64_t sum = g->acc[i];
        /* round to nearest, toward the direction of travel */
        int64_t mean = sum >= 0 ? (sum + n / 2) / n : (sum - n / 2) / n;

        int64_t r = mean - g->bias[i];
        if (g->calibrated && c->tco_mdps_c[i]) {
            /* PLAT-018: the bias is a function of temperature, so it is
             * corrected there — the deadband never has to widen to hide it.
             * tco is mdeg/s per degree C; the difference is milli-C. */
            r -= ((int64_t)c->tco_mdps_c[i] * (int64_t)(temp_mc - g->temp_c0)) / 1000;
        }
        if (r >  c->max_mdps) r =  c->max_mdps;
        if (r < -c->max_mdps) r = -c->max_mdps;
        g->rate[i] = (int32_t)r;

        int32_t a = g->rate[i] < 0 ? -g->rate[i] : g->rate[i];
        if (a > peak) peak = a;
    }
    g->peak = peak;
    g->still = (uint8_t)(peak <= c->still_mdps);

    memset(g->acc, 0, sizeof(g->acc));
    g->n = 0;
}
