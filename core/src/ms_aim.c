/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_aim.c: see ms_aim.h for why this is one integrator, not two. */
#include "mosaic/ms_aim.h"

void ms_aim_defaults(ms_aim_cfg_t *c)
{
    if (!c) return;
    /* 6.0 deg per detent is the "coarse but usable" point docs/33 describes: the
     * encoder is for putting the view in the right postcode, the gyro for the
     * house number. */
    c->detent_md       = 6 * MS_DEG;
    c->enc_max_md      = 24 * MS_DEG;    /* 24 deg/frame ~ 1440 deg/s ceiling    */
    c->gyro_gain_q8    = 256;            /* unity, because the sensor is Kalman'd */
    c->gyro_max_mdps   = 400 * MS_DEG;   /* ignore a rate no human wrist makes   */
    c->turn_floor_md   = 2 * MS_DEG;     /* PLAT-025: no setting below 2 deg/f   */
    c->ads_enc_q8      = 115;            /* x0.45 of 256                         */
    c->ads_gyro_q8     = 410;            /* x1.60 of 256                         */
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
    a->ads = 0;
    a->reticle_px = 0;
}

/* The gyro's contribution, with a SOFT deadband.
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

    /* --- encoder: rate-based, so it is scaled for ADS ---------------------- */
    int32_t enc = (int32_t)in->enc_delta * c->detent_md;
    if (a->ads) enc = (enc * c->ads_enc_q8) / 256;
    if (enc >  c->enc_max_md) enc =  c->enc_max_md;
    if (enc < -c->enc_max_md) enc = -c->enc_max_md;

    /* --- gyro: delta-based, so it is integrated and gained ------------------ */
    int32_t gyro = gyro_contrib(in->gyro_mdps, a->ads ? c->ads_gyro_q8
                                                      : c->gyro_gain_q8,
                                c->gyro_max_mdps);

    /* --- dominant source ---------------------------------------------------
     * While the wrist is working, the encoder's authority is progressively
     * handed over. Two systems each correcting the other is exactly the
     * oscillation docs/33 warns about; a graded handover keeps the encoder from
     * fighting a correction in progress without cutting it off dead, which
     * would make a fast turn feel like it hit a wall the moment the gyro moved.
     */
    if (gyro != 0) {
        int32_t g = ms_aim_abs(gyro);
        int32_t full = c->detent_md;           /* one detent of gyro = full handover */
        if (full < 1) full = 1;
        if (g > full) g = full;
        /* 256 (encoder untouched) down to 64 (a quarter) at full handover. */
        enc = (enc * (256 - (192 * g) / full)) / 256;
    }

    int32_t turn = enc + gyro;

    /* --- motion-sickness floor (PLAT-025) ---------------------------------
     * The floor applies to a turn the player is DRIVING, not to a correction the
     * gyro reports: forcing a minimum on gyro motion would make the view keep
     * travelling after the wrist stopped. */
    if (enc != 0 && ms_aim_abs(turn) < c->turn_floor_md) {
        turn = (enc > 0 || gyro > 0) ? c->turn_floor_md : -c->turn_floor_md;
    }

    if (turn >  c->enc_max_md) turn =  c->enc_max_md;
    if (turn < -c->enc_max_md) turn = -c->enc_max_md;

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
    a->reticle_px = (int16_t)(((int64_t)a->yaw * 60) / (90 * MS_DEG));
}
