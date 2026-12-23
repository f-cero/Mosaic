/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_tilt.c: the complementary filter. See ms_tilt.h. */
#include "mosaic/ms_tilt.h"
#include <string.h>

/* atan(z) for z in [0, 65536] (0..1 in q16), returning radians in q16.
 * Horner form of the usual minimax series; |error| < 2e-5 rad, which is under
 * 2 mdeg — an order of magnitude finer than the tilt a player can hold. */
static int32_t atan_q16(int32_t z)
{
    const int64_t c1 = 65527, c3 = -21645, c5 = 11806, c7 = -5579, c9 = 1365;
    int64_t z2 = ((int64_t)z * z) >> 16;
    int64_t p = c9;
    p = c7 + ((p * z2) >> 16);
    p = c5 + ((p * z2) >> 16);
    p = c3 + ((p * z2) >> 16);
    p = c1 + ((p * z2) >> 16);
    return (int32_t)((p * z) >> 16);
}

static int32_t rad_to_mdeg(int32_t rad_q16)
{
    /* 180000/pi = 57295.78 milli-degrees per radian */
    return (int32_t)(((int64_t)rad_q16 * 57296) / 65536);
}

static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

int32_t ms_tilt_atan2_mdeg(int32_t y, int32_t x)
{
    if (x == 0 && y == 0) return 0;
    int32_t ay = iabs(y), ax = iabs(x), a;
    if (ax >= ay) {
        if (ax == 0) return y > 0 ? 90000 : -90000;
        a = rad_to_mdeg(atan_q16((int32_t)((((int64_t)ay) << 16) / ax)));
    } else {
        a = 90000 - rad_to_mdeg(atan_q16((int32_t)((((int64_t)ax) << 16) / ay)));
    }
    if (x < 0) a = 180000 - a;
    return y < 0 ? -a : a;
}

/* Integer magnitude for the trust test: |a| in mg, exact for the ranges that
 * matter (a 4 g sample is 4000 mg, so squares are 1.6e7 — no overflow). */
static int32_t imag(const int32_t v[3])
{
    int64_t s = (int64_t)v[0] * v[0] + (int64_t)v[1] * v[1] + (int64_t)v[2] * v[2];
    if (s <= 0) return 0;
    int64_t r = s, guess = s;
    /* Newton on integers; converges in a handful of steps from a big guess */
    while (guess > 0) {
        int64_t next = (guess + r / guess) / 2;
        if (next >= guess) break;
        guess = next;
    }
    return (int32_t)guess;
}

void ms_tilt_defaults(ms_tilt_cfg_t *c)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->tau_ms          = 800;    /* settles a held tilt in about 2 s */
    c->acc_trust_mg    = 200;    /* 0.2 g of linear accel = no trust */
    c->gate_mdeg       = 20000;  /* 20 deg is not the same tilt */
    c->gate_release_ms = 700;
}

void ms_tilt_init(ms_tilt_t *t, int32_t pitch_mdeg, int32_t roll_mdeg)
{
    if (!t) return;
    memset(t, 0, sizeof(*t));
    t->angle[0] = pitch_mdeg;
    t->angle[1] = roll_mdeg;
    t->trusted[0] = t->trusted[1] = 1;
}

void ms_tilt_step(ms_tilt_t *t, const ms_tilt_cfg_t *c,
                  const int32_t rate_mdps[MS_GYRO_AXES],
                  const int32_t acc_mg[MS_GYRO_AXES], int32_t dt_ms)
{
    if (!t || !c || !rate_mdps || !acc_mg) return;
    if (dt_ms < 1) dt_ms = 1;
    if (dt_ms > 100) dt_ms = 100;

    /* --- the gyro carries the angle ---------------------------------------- */
    t->angle[0] += (int32_t)(((int64_t)rate_mdps[MS_GYRO_X] * dt_ms) / 1000);
    t->angle[1] += (int32_t)(((int64_t)rate_mdps[MS_GYRO_Y] * dt_ms) / 1000);
    for (int i = 0; i < 2; i++) {
        if (t->angle[i] >  180000) t->angle[i] =  180000;
        if (t->angle[i] < -180000) t->angle[i] = -180000;
    }

    /* --- the accelerometer pins it down, when it can be believed ----------- */
    int32_t az = acc_mg[2];
    int32_t trust = 0;
    if (az >= 300) {                       /* face-down / on edge: no denominator */
        int32_t dev = iabs(imag(acc_mg) - 1000);
        trust = 256 - (int32_t)(((int64_t)256 * dev) / (c->acc_trust_mg > 0
                                                        ? c->acc_trust_mg : 1));
        if (trust < 0) trust = 0;
        if (trust > 256) trust = 256;
    }
    int32_t ref[2];
    ref[0] = ms_tilt_atan2_mdeg(acc_mg[1], az);
    ref[1] = ms_tilt_atan2_mdeg(acc_mg[0], az);

    for (int i = 0; i < 2; i++) {
        int32_t gate = c->gate_mdeg;
        if (t->wide[i]) gate *= 4;
        int32_t err = ref[i] - t->angle[i];
        int32_t w;
        if (trust == 0 || iabs(err) > gate) {
            w = 0;
            t->gated_ms[i] += dt_ms;
            /* A disagreement that survives 0.7 s is a real move, not a bump, so
             * the gate opens. It stays open until the error is back inside the
             * normal band — without that hysteresis the axis would accept one
             * step, re-gate, accept one step, and crawl to the new angle for
             * minutes. */
            if (t->gated_ms[i] > c->gate_release_ms) t->wide[i] = 1;
            t->trusted[i] = 0;
        } else {
            t->gated_ms[i] = 0;
            if (iabs(err) <= c->gate_mdeg) t->wide[i] = 0;
            t->trusted[i] = 1;
            /* q8 weight: trust * dt / (tau + dt) */
            w = (int32_t)(((int64_t)trust * dt_ms) / (c->tau_ms + dt_ms));
        }
        t->angle[i] += (int32_t)(((int64_t)err * w) / 256);
    }
}
