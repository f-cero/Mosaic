/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_prefs.h: what a player's feel settings are, and only that
 * (PLAT-024, docs/46).
 *
 * The rule this file exists to enforce: something that survives a power cycle
 * has exactly two homes, and there is no third.
 *
 *   the SAVE      per-cart, per-save-id preferences: how sensitive this game's
 *                 steering is, whether this game's flight axis is inverted.
 *                 They travel with the save, because they are about the game.
 *   the FIRMWARE  the console's own configuration (device.conf): "motion is
 *     CONFIG    off on this machine". Comfort is a property of the person and
 *                 the device, so a cart must not be able to override it.
 *
 * A preference is not a secret and not a save game: it is 16 bytes with a
 * version, and it is read back after a reboot or not at all. Anything that
 * wants more than this — a whole options menu with 40 sliders — is a save body
 * with the game's own format, which is why core keeps this one small.
 *
 * Precedence, in one line: the cart's save sets feel, the device config can
 * veto motion entirely, and motion is on only when neither says off.
 */
#ifndef MOSAIC_MS_PREFS_H
#define MOSAIC_MS_PREFS_H
#include "mosaic/ms_motion.h"
#include <stdint.h>
#include <stddef.h>

#define MS_PREFS_BYTES   16u
#define MS_PREFS_VER     1u

/* 256 = 1.0. A player who wants half the travel gets 128; a quarter gets 64.
 * The floor and ceiling are wide but finite: 0 would divide by zero and 4096
 * would make the axis a switch. */
#define MS_PREFS_SENS_MIN 32
#define MS_PREFS_SENS_MAX 1024

/* flags */
#define MS_PREFS_F_MOTION_OFF 0x01u   /* the player turned motion off here */

typedef struct {
    uint8_t flags;
    int16_t sens_q8[MS_USE_COUNT];    /* 256 = the game's own tuning          */
    int16_t expo_q8[MS_USE_COUNT];    /* 0 = keep the game's preset expo      */
    uint8_t invert_mask;              /* bit n inverts use n                  */
} ms_prefs_t;

void ms_prefs_default(ms_prefs_t *p);
/* Clamp everything into range. Call after decoding, and after a game has
 * edited a copy it read — a value out of range is a bug in the writer, not a
 * reason to refuse the whole record. */
void ms_prefs_clamp(ms_prefs_t *p);

/* 16 bytes, little-endian, version first. decode returns 0, or -1 for a body
 * this build does not understand — the caller keeps its defaults rather than
 * guessing at a layout from the future. */
int  ms_prefs_encode(const ms_prefs_t *p, uint8_t out[MS_PREFS_BYTES]);
int  ms_prefs_decode(ms_prefs_t *p, const uint8_t *in, size_t n);

/* 1 when motion may be used: the cart has not turned it off AND the console
 * has not turned it off. Either NULL counts as "no opinion". */
int  ms_prefs_motion_on(const ms_prefs_t *cart, const ms_prefs_t *device);

/* Fold a player's preference into a preset the game already chose. Sensitivity
 * scales RANGE, not output: twice as sensitive reaches full lock in half the
 * travel, which is what a player means, instead of scaling the axis and making
 * the last half of the travel do nothing. */
void ms_prefs_apply(const ms_prefs_t *p, ms_use_t use, ms_axis_cfg_t *cfg);

/* One readable line, for `mosaic save prefs` and the run summary. */
const char *ms_prefs_str(const ms_prefs_t *p, char *buf, size_t cap);

#endif
