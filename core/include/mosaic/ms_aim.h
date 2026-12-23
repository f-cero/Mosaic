/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_aim.h: merged aim integrator (PLAT-021/022/023/025).
 *
 * The aiming problem, from docs/33: one encoder for fast turning, one gyroscope
 * for fine aim, and both of them wanting to move the same yaw. Summing two
 * independent rate systems is what makes a view oscillate at the crossover —
 * each one spends the other's correction — so this is ONE integrator with a
 * dominant-source rule instead of two systems added together.
 *
 * Units are milli-degrees and milli-degrees per second so the module is exact
 * integer arithmetic: the same input sequence gives the same yaw on the host and
 * on the device, which is what lets a test hold a number to the milli-degree.
 *
 * Nothing here touches hardware. A driver's only job is to fill
 * ms_aim_in_t once per frame; that is deliberate, because the driver is the part
 * that cannot be written without a board.
 */
#ifndef MOSAIC_MS_AIM_H
#define MOSAIC_MS_AIM_H
#include <stdint.h>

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
    uint8_t  ads;           /* the state the frame was resolved in                 */
    int16_t  reticle_px;    /* horizontal reticle offset, whole pixels             */
} ms_aim_t;

typedef struct {
    int32_t  detent_md;         /* yaw per encoder detent, mdeg                    */
    int32_t  enc_max_md;        /* per-frame clamp on encoder travel               */
    int32_t  gyro_gain_q8;      /* 256 = unity                                     */
    int32_t  gyro_max_mdps;     /* clamp on the measured rate before it is used    */
    int32_t  turn_floor_md;     /* motion-sickness floor for ONE frame (PLAT-025)  */
    int32_t  ads_enc_q8;        /* encoder scale in ADS, 256 = unity (x0.45)       */
    int32_t  ads_gyro_q8;       /* gyro scale in ADS (x1.6)                        */
} ms_aim_cfg_t;

/* The tuning docs/33 publishes, in the units this module works in. */
void ms_aim_defaults(ms_aim_cfg_t *c);

void ms_aim_init(ms_aim_t *a, int32_t yaw_md);

/* Step one frame. Returns the signed yaw change in milli-degrees. */
int32_t ms_aim_step(ms_aim_t *a, const ms_aim_cfg_t *c, const ms_aim_in_t *in);

/* Recentre on the body's facing (PLAT-023): a button, not a slow crawl back. */
void ms_aim_recentre(ms_aim_t *a, int32_t facing_md, const ms_aim_cfg_t *c);

/* Wrap any angle into +/-180000 mdeg. Exposed because cart code will need it. */
int32_t ms_aim_wrap(int32_t md);

int32_t ms_aim_abs(int32_t v);
#endif
