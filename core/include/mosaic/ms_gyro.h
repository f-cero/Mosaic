/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_gyro.h: the sensor layer, before any game decides what a rate
 * MEANS (PLAT-017/018/019, docs/45).
 *
 * Three jobs, and deliberately only three:
 *
 *   BIAS          established once, by an explicit calibration the player
 *                 triggers (PLAT-019), and never touched again. The anti-drift
 *                 rule from docs/33 is "never re-zero off a measurement": a
 *                 module that quietly decides "the last second looked quiet" is
 *                 how a view starts crawling, and the player cannot see it
 *                 start.
 *   TEMPERATURE   bias is a function of die temperature, so the correction is
 *                 cancelled there instead of widening the deadband (PLAT-018).
 *   TRUST         a `still` flag the shell can use for "put the console down"
 *                 prompts, and the peak rate of the frame.
 *
 * What it does NOT do is decide what a deadband is. A view wants a soft floor
 * (ms_aim subtracts it, so noise integrates to zero without a lurch); a steering
 * axis wants a hard one (a kart must not creep while the player holds the device
 * level). A deadband in here would be the wrong shape for one of them, so the
 * sensor publishes a clean rate and each consumer floors it its own way.
 *
 * Averaging is the reason for the sample/frame split, mirroring ms_enc: the
 * ICM-42688-P runs at 1 kHz or more and a frame is 16.7 ms, so ~17 samples
 * arrive per frame. Averaging them cuts zero-mean noise by up to 4x for free —
 * at 0.01 deg/s/sqrt(Hz) that is the difference between a deadband that sits
 * above the noise and one that sits in it.
 */
#ifndef MOSAIC_MS_GYRO_H
#define MOSAIC_MS_GYRO_H
#include <stdint.h>
#include <stddef.h>

#ifndef MS_DEG
#define MS_DEG           1000    /* milli-degrees per degree; ms_aim.h agrees */
#endif

#define MS_GYRO_AXES     3
#define MS_GYRO_MAX_SAMPLES 64      /* per frame; 64 * 62.5 Hz = 4 kHz ceiling */

/* Axis order is the device's, not a screen's: 0 = X (right), 1 = Y (up),
 * 2 = Z (out of the screen). Which one is yaw depends on how the player holds
 * it, so the mapping is the game's business (ms_motion). */
typedef enum { MS_GYRO_X = 0, MS_GYRO_Y = 1, MS_GYRO_Z = 2 } ms_gyro_axis_t;

typedef struct {
    int32_t max_mdps;          /* clamp after conditioning, default 250 deg/s  */
    int32_t still_mdps;        /* peak rate below this = the device is still   */
    int32_t cal_spread_mdps;   /* allowed peak-to-peak while calibrating       */
    int32_t cal_max_mdps;      /* mean above this = "put it down"              */
    /* PLAT-018: measured bias drift per degree C. Zero means "not measured on
     * this part yet", which is the honest default — a made-up coefficient is
     * worse than none, because it moves the view in a way nobody can debug. */
    int32_t tco_mdps_c[MS_GYRO_AXES];
} ms_gyro_cfg_t;

typedef struct {
    /* --- calibration output, and the only copy of the truth ---------------- */
    int32_t bias[MS_GYRO_AXES];    /* mdeg/s                                    */
    int32_t temp_c0;               /* milli-degC at calibration                 */

    /* --- frame accumulation ------------------------------------------------ */
    int32_t acc[MS_GYRO_AXES];
    uint16_t n;

    /* --- published this frame ---------------------------------------------- */
    int32_t rate[MS_GYRO_AXES];    /* conditioned mdeg/s                        */
    int32_t peak;                  /* peak |rate| of the frame                  */
    uint8_t still;

    /* --- calibration in progress ------------------------------------------- */
    int32_t cal_n;
    int32_t cal_sum[MS_GYRO_AXES];
    int32_t cal_lo[MS_GYRO_AXES], cal_hi[MS_GYRO_AXES];
    int32_t cal_temp;      /* milli-degC of the last calibration sample  */
    uint8_t cal_active;
    uint8_t calibrated;   /* set only by ms_gyro_cal_end */
    uint8_t res;
} ms_gyro_t;

void ms_gyro_defaults(ms_gyro_cfg_t *c);

/* Starts uncalibrated: bias 0. That is not "trust the raw sensor", it is
 * "the player has not run the routine yet" — ms_gyro_calibrated() says so and a
 * game can refuse gyro play until it is true. */
void ms_gyro_init(ms_gyro_t *g);
int  ms_gyro_calibrated(const ms_gyro_t *g);

/* --- PLAT-019: the calibration routine, in samples -------------------------
 * The shell calls begin, feeds samples for ~2 s while the console sits on a
 * table, then calls end. `end` decides; the shell only reports `why`. */
void ms_gyro_cal_begin(ms_gyro_t *g);
int  ms_gyro_cal_sample(ms_gyro_t *g, const int32_t raw_mdps[MS_GYRO_AXES],
                        int32_t temp_mc);
/* 1 = accepted (bias stored), 0 = refused, nothing changed. `why` gets a short
 * reason on refusal, so a device can say "hold still" instead of "failed". */
int  ms_gyro_cal_end(ms_gyro_t *g, const ms_gyro_cfg_t *c, char *why, size_t cap);

/* --- one frame ------------------------------------------------------------ */
/* Feed as many samples as the driver got; extra samples past the ceiling are
 * dropped rather than corrupting the average. */
void ms_gyro_sample(ms_gyro_t *g, const int32_t raw_mdps[MS_GYRO_AXES]);
/* Close the frame: average, subtract bias + temperature, clamp, publish. */
void ms_gyro_frame(ms_gyro_t *g, const ms_gyro_cfg_t *c, int32_t temp_mc);

#endif
