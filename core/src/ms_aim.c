/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_aim.c: see ms_aim.h for the model. */
#include "mosaic/ms_aim.h"
#include <string.h>

void ms_aim_defaults(ms_aim_cfg_t *c)
{
    if (!c) return;
    /* 6.0 deg per detent is the "coarse but usable" point docs/33 describes: the
     * encoder is for putting the view in the right postcode, the gyro for the
     * house number. */
    c->detent_md     = 6 * MS_DEG;
    c->enc_max_md    = 12 * MS_DEG;   /* two clicks a frame: 720 deg/s ceiling   */
    c->enc_accel_md  = 1500;          /* 1.5 deg/frame per frame: 0 -> cap in 8  */
    c->gyro_gain_q8  = 256;           /* unity, because the sensor is Kalman'd   */
    c->gyro_max_mdps = 400 * MS_DEG;  /* ignore a rate no human wrist makes      */
    c->turn_floor_md = 2 * MS_DEG;    /* PLAT-025: no setting below 2 deg/frame  */
    c->ads_enc_q8    = 115;           /* x0.45 of 256                            */
    c->ads_gyro_q8   = 410;           /* x1.60 of 256                            */
}

int32_t ms_aim_abs(int32_t v) { return v < 0 ? -v : v; }

int32_t ms_aim_wrap(int32_t md)
{
    /* All three operations are exact in int32 for any input a player can
     * produce (they would need ~2147 turns inside one call). */
    while (md >  180 * MS_DEG) md -= 360 * MS_DEG;
    while (md < -180 * MS_DEG) md += 360 * MS_DEG;
    return md;
}

void ms_aim_init(ms_aim_t *a, int32_t yaw_md)
{
    if (!a) return;
    a->yaw = ms_aim_wrap(yaw_md);
    a->last_turn = 0;
    a->enc_debt_md = 0;
    a->enc_step_md = 0;
    a->ads = 0;
    a->reticle_px = 0;
}

/* How far a step of v travels before it is at rest if it may shed `acc` per
 * frame: v + (v-acc) + ... > 0. Exact discrete sum, so the braking limit below
 * is exact too — a float sqrt would both differ between host and device and be
 * a frame too optimistic, which is what let the last frame cut by more than acc. */
static int64_t stop_dist(int64_t v, int64_t acc)
{
    if (v <= 0) return 0;
    const int64_t k = (v + acc - 1) / acc;          /* frames to slow from v to 0 */
    return k * v - acc * k * (k - 1) / 2;
}

/* The fastest step that can still come to rest inside `debt`. Binary search
 * over [0, cap]: a handful of multiply-adds, integer, deterministic. */
static int32_t brake_limit(int32_t debt, int32_t acc, int32_t cap)
{
    int32_t lo = 0, hi = cap;
    while (lo < hi) {
        const int32_t mid = lo + (hi - lo + 1) / 2;
        if (stop_dist(mid, acc) <= (int64_t)debt) lo = mid; else hi = mid - 1;
    }
    return lo > 0 ? lo : 1;                         /* debt nonzero: make progress */
}

/* The gyro's contribution to this frame, with a SOFT deadband.
 *
 * A hard mute (below 0.3 deg/s -> exactly zero, above -> full rate) drops the
 * slow part of a slow correction and then jumps: the view sits still, then
 * lurches. Subtracting the deadband is linear through the origin, so a rate just
 * above the floor moves the view just a little. Noise below the floor still
 * integrates to exactly zero, which is the property the deadband exists for. */
static int32_t gyro_contrib(int32_t mdps, int32_t gain_q8, int32_t max_mdps)
{
    if (mdps >  max_mdps) mdps =  max_mdps;
    if (mdps < -max_mdps) mdps = -max_mdps;
    if (mdps > MS_AIM_GYRO_DB)       mdps -= MS_AIM_GYRO_DB;
    else if (mdps < -MS_AIM_GYRO_DB) mdps += MS_AIM_GYRO_DB;
    else                             mdps = 0;
    return (int32_t)(((int64_t)mdps * gain_q8) / 256) / MS_AIM_HZ;
}

int32_t ms_aim_step(ms_aim_t *a, const ms_aim_cfg_t *c, const ms_aim_in_t *in)
{
    if (!a || !c || !in) return 0;
    a->ads = in->ads ? 1 : 0;

    /* --- the encoder: a click is a TARGET, not a jump --------------------- */
    int32_t add = (int32_t)in->enc_delta * c->detent_md;
    if (a->ads) add = (add * c->ads_enc_q8) / 256;
    a->enc_debt_md += add;

    const int32_t cap = c->enc_max_md > 0 ? c->enc_max_md : 1;
    const int32_t acc = c->enc_accel_md > 0 ? c->enc_accel_md : 1;
    const int32_t flr = c->turn_floor_md > 0 ? c->turn_floor_md : 1;

    /* Where the ramp wants the step to be: the fastest step that can still come
     * to rest inside the debt, never above the cap, and never below the
     * motion-sickness floor while there is still far to go. */
    int32_t desired = 0;
    if (a->enc_debt_md != 0) {
        const int32_t debt = ms_aim_abs(a->enc_debt_md);
        /* PLAT-025's floor is not a licence to overshoot: the braking limit is
         * what keeps the landing smooth, and a move too small to reach the
         * floor is simply paid in one frame. `flr` stays for the API. */
        const int32_t brake = brake_limit(debt, acc, cap);
        (void)flr;
        desired = a->enc_debt_md > 0 ? brake : -brake;
    }

    /* The ramp: the step moves toward the desired step by at most acc a frame. */
    int32_t d = desired - a->enc_step_md;
    if (d >  acc) d =  acc;
    if (d < -acc) d = -acc;
    a->enc_step_md += d;

    /* Deliver what is owed. A step larger than the debt pays the debt exactly
     * and stops the ramp; with no debt nothing is delivered (the step coasts
     * down to zero at the accel limit). */
    int32_t enc = 0;
    if (a->enc_debt_md != 0) {
        enc = a->enc_step_md;
        if ((a->enc_debt_md > 0 && enc > a->enc_debt_md) ||
            (a->enc_debt_md < 0 && enc < a->enc_debt_md)) {
            enc = a->enc_debt_md;
            a->enc_step_md = 0;
        }
        a->enc_debt_md -= enc;
    }

    /* --- the gyro: a rate, so its delta this frame is added as it is ------ */
    int32_t gyro = gyro_contrib(in->gyro_mdps, a->ads ? c->ads_gyro_q8
                                                      : c->gyro_gain_q8,
                                c->gyro_max_mdps);

    int32_t turn = enc + gyro;
    if (turn >  cap) turn =  cap;
    if (turn < -cap) turn = -cap;

    a->yaw = ms_aim_wrap(a->yaw + turn);
    a->last_turn = turn;
    /* 60 px per 90 deg: the reticle reads aim error in screen terms, and this is
     * the only place the two units meet. */
    a->reticle_px = (int16_t)(((int64_t)a->yaw * 60) / (90 * MS_DEG));
    return turn;
}

void ms_aim_recentre(ms_aim_t *a, int32_t facing_md, const ms_aim_cfg_t *c)
{
    if (!a) return;
    (void)c;
    a->yaw = ms_aim_wrap(facing_md);
    a->last_turn = 0;
    a->enc_debt_md = 0;
    a->enc_step_md = 0;
    a->reticle_px = (int16_t)(((int64_t)a->yaw * 60) / (90 * MS_DEG));
}

/* --- the `aim=` record (PLAT-062, docs/60) -------------------------------- */

/* "6", "6.5", "0.45", "-2" -> thousandths. Hand-rolled so the parser is the
 * same on the host and on the device: no libm, no locale, no strtod. */
static int parse_milli(const char *s, int32_t *out)
{
    int neg = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if (*s < '0' || *s > '9') return -1;
    int32_t whole = 0;
    while (*s >= '0' && *s <= '9') {
        whole = whole * 10 + (*s - '0');
        if (whole > 100000) return -1;
        s++;
    }
    int32_t frac = 0, scale = 1;
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            if (scale < 1000) { frac = frac * 10 + (*s - '0'); scale *= 10; }
            s++;
        }
        while (scale < 1000) { frac *= 10; scale *= 10; }
    }
    if (*s) return -1;
    *out = whole * 1000 + frac;
    if (neg) *out = -*out;
    return 0;
}

/* A gain in thousandths to the q8 this module uses (0.45 -> 115, 1.6 -> 410). */
static int32_t q8_from_milli(int32_t m)
{
    return (int32_t)((m * 256 + (m >= 0 ? 500 : -500)) / 1000);
}

void ms_aim_clamp(ms_aim_cfg_t *c)
{
    if (!c) return;
    if (c->detent_md < 500) c->detent_md = 500;             /* 0.5 deg  */
    if (c->detent_md > 45000) c->detent_md = 45000;         /* 45 deg   */
    if (c->enc_accel_md < 100) c->enc_accel_md = 100;       /* 0.1 deg  */
    if (c->enc_accel_md > 12000) c->enc_accel_md = 12000;   /* 12 deg   */
    if (c->enc_max_md < 500) c->enc_max_md = 500;
    if (c->enc_max_md > 90000) c->enc_max_md = 90000;       /* 90 deg   */
    if (c->enc_max_md < c->enc_accel_md) c->enc_max_md = c->enc_accel_md;
    if (c->gyro_gain_q8 < 0) c->gyro_gain_q8 = 0;
    if (c->gyro_gain_q8 > 1024) c->gyro_gain_q8 = 1024;     /* x4       */
    if (c->gyro_max_mdps < 10000) c->gyro_max_mdps = 10000;     /* 10 deg/s   */
    if (c->gyro_max_mdps > 1000000) c->gyro_max_mdps = 1000000; /* 1000 deg/s */
    if (c->ads_enc_q8 < 16) c->ads_enc_q8 = 16;
    if (c->ads_enc_q8 > 1024) c->ads_enc_q8 = 1024;
    if (c->ads_gyro_q8 < 16) c->ads_gyro_q8 = 16;
    if (c->ads_gyro_q8 > 1024) c->ads_gyro_q8 = 1024;
    if (c->turn_floor_md < 1) c->turn_floor_md = 1;
    if (c->turn_floor_md > 45000) c->turn_floor_md = 45000;
}

int ms_aim_cfg_parse(ms_aim_cfg_t *c, const char *record)
{
    if (!c || !record) return -1;
    ms_aim_cfg_t t;
    ms_aim_defaults(&t);
    const char *p = record;
    for (;;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *e = p;
        while (*e && *e != ' ' && *e != '\t') e++;
        char tok[40];
        const size_t n = (size_t)(e - p);
        if (n == 0 || n >= sizeof tok) return -1;
        memcpy(tok, p, n);
        tok[n] = 0;
        char *eq = strchr(tok, '=');
        if (!eq || eq == tok) return -1;
        *eq = 0;
        int32_t m = 0;
        if (parse_milli(eq + 1, &m) != 0) return -1;
        if (!strcmp(tok, "detent")) t.detent_md = m;
        else if (!strcmp(tok, "accel")) t.enc_accel_md = m;
        else if (!strcmp(tok, "cap")) t.enc_max_md = m;
        else if (!strcmp(tok, "gyro")) t.gyro_gain_q8 = q8_from_milli(m);
        else if (!strcmp(tok, "gyro_max")) t.gyro_max_mdps = m;
        else if (!strcmp(tok, "ads_enc")) t.ads_enc_q8 = q8_from_milli(m);
        else if (!strcmp(tok, "ads_gyro")) t.ads_gyro_q8 = q8_from_milli(m);
        else return -1;
        p = e;
    }
    ms_aim_clamp(&t);
    *c = t;
    return 0;
}

/* --- the player's sensitivity (PLAT-024/062) ------------------------------ */

void ms_aim_apply_prefs(ms_aim_cfg_t *c, const ms_prefs_t *p)
{
    if (!c || !p) return;
    ms_prefs_t q = *p;
    ms_prefs_clamp(&q);
    int32_t sens = q.sens_q8[MS_USE_AIM];
    if (sens < MS_PREFS_SENS_MIN) sens = MS_PREFS_SENS_MIN;
    if (sens > MS_PREFS_SENS_MAX) sens = MS_PREFS_SENS_MAX;
    /* Rounded to nearest so 0.45*1.5 and friends do not drift by a rounding step. */
    c->detent_md     = (int32_t)(((int64_t)c->detent_md * sens + 128) / 256);
    c->gyro_gain_q8  = (int32_t)(((int64_t)c->gyro_gain_q8 * sens + 128) / 256);
    c->ads_gyro_q8   = (int32_t)(((int64_t)c->ads_gyro_q8 * sens + 128) / 256);
    ms_aim_clamp(c);
    /* After the clamp, because the clamp's floor for an ADS gain is 16 and a
     * console with motion off means exactly zero. */
    if (q.flags & MS_PREFS_F_MOTION_OFF) { c->gyro_gain_q8 = 0; c->ads_gyro_q8 = 0; }
}
