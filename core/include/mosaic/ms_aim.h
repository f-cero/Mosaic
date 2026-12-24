/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_aim.h: the shooter's aim model — a stepped encoder and a gyro
 * (PLAT-021/022/023/025/062, docs/33, docs/60).
 *
 * The encoder is a DETENT KNOB. Every click is a fixed chunk of yaw (detent_md)
 * and every click is a TARGET, not a jump: the click is added to a debt and the
 * view pays that debt with a bounded ramp. The per-frame step accelerates at
 * enc_accel_md per frame, is capped at enc_max_md, and is never faster than the
 * distance left lets it stop — so a click eases the view to the new direction
 * instead of snapping to it.
 *
 * Clicks stack. A fast flick raises the debt faster than it is paid, the step
 * climbs toward the cap, and the view turns as fast as the knob was turned.
 *
 * The gyro is a RATE. Its delta for this frame (conditioned upstream by
 * ms_motion, deadbanded here) is added to the step the encoder's ramp produced:
 * a wrist nudge moves the view by the angle the wrist moved it, on top of the
 * pan the knob asked for. The two never share a gain, so they cannot fight.
 *
 * Units: milli-degrees (md), md/s for rates, md per frame for steps. Every
 * operation is integer, so the host and the device agree to the milli-degree
 * and a test can hold a number.
 *
 * Driving and flying do not use this: they ramp a turn from the D-pad (a held
 * direction is a rate, not a click) and read the gyro through ms_motion.
 */
#ifndef MOSAIC_MS_AIM_H
#define MOSAIC_MS_AIM_H
#include <stdint.h>
#include "mosaic/ms_prefs.h"

#ifndef MS_DEG
#define MS_DEG          1000            /* milli-degrees in a degree            */
#endif
#define MS_AIM_HZ       60

/* The gyro deadband. docs/33: it must sit ABOVE the sensor's zero-rate noise
 * (0.01 deg/s/sqrt(Hz), so ~0.3 deg/s of wander once integrated over a frame)
 * or the view crawls while the player holds still. */
#define MS_AIM_GYRO_DB  300             /* mdeg/s                               */

/* One frame of device input. The encoder reports detents this frame, the gyro
 * reports its measured rate; neither is a "stick axis", and converting them to
 * one is explicitly excluded (docs/24). */
typedef struct {
    int16_t  enc_delta;     /* detents turned this frame, signed                  */
    int32_t  gyro_mdps;     /* measured yaw rate, mdeg/s, signed (+ = right)       */
    uint8_t  ads;           /* 1 while aim-down-sights is held                     */
} ms_aim_in_t;

typedef struct {
    int32_t  yaw;           /* absolute aim, milli-degrees, wrapped to +/-180000   */
    int32_t  last_turn;     /* what this frame actually moved: mdeg (for the shell) */
    int32_t  enc_debt_md;   /* encoder angle still owed (the knob's target), md    */
    int32_t  enc_step_md;   /* the encoder ramp's current per-frame step, md       */
    uint8_t  ads;           /* the state the frame was resolved in                 */
    int16_t  reticle_px;    /* horizontal reticle offset, whole pixels             */
} ms_aim_t;

typedef struct {
    int32_t  detent_md;         /* yaw per encoder detent, mdeg                    */
    int32_t  enc_max_md;        /* ceiling on one frame's encoder step, md         */
    int32_t  enc_accel_md;      /* most the step may change in one frame, md       */
    int32_t  gyro_gain_q8;      /* 256 = unity                                     */
    int32_t  gyro_max_mdps;     /* clamp on the measured rate before it is used    */
    int32_t  turn_floor_md;     /* motion-sickness floor for ONE frame (PLAT-025)  */
    int32_t  ads_enc_q8;        /* encoder scale in ADS, 256 = unity (x0.45)       */
    int32_t  ads_gyro_q8;       /* gyro scale in ADS (x1.6)                        */
} ms_aim_cfg_t;

/* The tuning docs/33 publishes, in the units this module works in. */
void ms_aim_defaults(ms_aim_cfg_t *c);

/* The `aim=` manifest record (PLAT-062, docs/60): space-separated key=value
 * tokens in degrees, starting from ms_aim_defaults:
 *
 *   detent=6.0 accel=1.5 cap=12.0 gyro=1.0 gyro_max=400 ads_enc=0.45 ads_gyro=1.6
 *
 * Any subset may appear; unset keys keep their default. Returns 0 and writes
 * `c`; an unknown key, a missing `=` or a non-numeric value returns -1 and
 * leaves `c` untouched. Values are clamped (ms_aim_clamp) after parsing. */
int  ms_aim_cfg_parse(ms_aim_cfg_t *c, const char *record);
void ms_aim_clamp(ms_aim_cfg_t *c);

/* PLAT-024/062: the player's feel settings multiply the cart's tuning. The
 * MS_USE_AIM sensitivity scales the TRAVEL the cart asked for — the detent and
 * both gyro gains — and leaves the ramp (accel, cap) alone: sens 384 (1.5x)
 * reaches the same 12 deg/frame ceiling, it just covers 1.5x the angle per
 * click. 256 (the default) is unity. The console's `motion off` zeroes the gyro
 * gains. The invert bit is not applied: the aim model has one axis (yaw), and
 * there is no pitch for a player to invert yet. Call ms_aim_clamp's work in
 * here; the caller's cfg should be the cart's own (untouched) tuning. */
void ms_aim_apply_prefs(ms_aim_cfg_t *c, const ms_prefs_t *p);

void ms_aim_init(ms_aim_t *a, int32_t yaw_md);

/* Step one frame. Returns the signed yaw change in milli-degrees. */
int32_t ms_aim_step(ms_aim_t *a, const ms_aim_cfg_t *c, const ms_aim_in_t *in);

/* Recentre on the body's facing (PLAT-023): a button, not a slow crawl back.
 * It also drops any debt the encoder is still paying off — a recentre is a
 * decision to be at the facing now, not to arrive there. */
void ms_aim_recentre(ms_aim_t *a, int32_t facing_md, const ms_aim_cfg_t *c);

/* Wrap any angle into +/-180000 mdeg. Exposed because cart code will need it. */
int32_t ms_aim_wrap(int32_t md);

int32_t ms_aim_abs(int32_t v);
#endif
