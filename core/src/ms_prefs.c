/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_prefs.c: the 16-byte preference record. See ms_prefs.h. */
#include "mosaic/ms_prefs.h"
#include "mosaic/ms_device.h"
#include <stdio.h>
#include <string.h>

static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)(v >> 8); }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }

void ms_prefs_default(ms_prefs_t *p)
{
    if (!p) return;
    memset(p, 0, sizeof *p);
    for (int i = 0; i < MS_USE_COUNT; i++) p->sens_q8[i] = 256;
}

void ms_prefs_clamp(ms_prefs_t *p)
{
    if (!p) return;
    for (int i = 0; i < MS_USE_COUNT; i++) {
        if (p->sens_q8[i] < MS_PREFS_SENS_MIN) p->sens_q8[i] = MS_PREFS_SENS_MIN;
        if (p->sens_q8[i] > MS_PREFS_SENS_MAX) p->sens_q8[i] = MS_PREFS_SENS_MAX;
        /* expo 0 is meaningful ("keep the preset"); anything else is a curve. */
        if (p->expo_q8[i] < 0) p->expo_q8[i] = 0;
        if (p->expo_q8[i] > 256) p->expo_q8[i] = 256;
    }
    p->invert_mask &= 0x07u;
    p->flags &= MS_PREFS_F_MOTION_OFF;
}

int ms_prefs_encode(const ms_prefs_t *p, uint8_t out[MS_PREFS_BYTES])
{
    if (!p || !out) return -1;
    ms_prefs_t c = *p;
    ms_prefs_clamp(&c);
    memset(out, 0, MS_PREFS_BYTES);
    out[0] = (uint8_t)MS_PREFS_VER;
    out[1] = c.flags;
    for (int i = 0; i < MS_USE_COUNT; i++) {
        wr16(out + 2 + i * 2, (uint16_t)c.sens_q8[i]);
        wr16(out + 8 + i * 2, (uint16_t)c.expo_q8[i]);
    }
    out[14] = c.invert_mask;
    out[15] = 0;                       /* reserved, always zero */
    return 0;
}

int ms_prefs_decode(ms_prefs_t *p, const uint8_t *in, size_t n)
{
    if (!p || !in || n < MS_PREFS_BYTES) return -1;
    if (in[0] != MS_PREFS_VER) return -1;      /* from a build that is not this one */
    /* Reserved bytes must be zero: if they are not, this is a record with a
     * meaning this build does not know, and guessing is how a settings screen
     * silently resets itself. */
    if (in[15] != 0) return -1;
    ms_prefs_default(p);
    p->flags = in[1];
    for (int i = 0; i < MS_USE_COUNT; i++) {
        p->sens_q8[i] = (int16_t)rd16(in + 2 + i * 2);
        p->expo_q8[i] = (int16_t)rd16(in + 8 + i * 2);
    }
    p->invert_mask = in[14];
    ms_prefs_clamp(p);
    return 0;
}

void ms_prefs_from_device(const ms_device_t *d, ms_prefs_t *p)
{
    if (!p) return;
    ms_prefs_default(p);
    if (!d) return;
    if (!d->motion_on) p->flags |= MS_PREFS_F_MOTION_OFF;
    int16_t s = (int16_t)d->motion_sens_q8;
    if (s < MS_PREFS_SENS_MIN) s = MS_PREFS_SENS_MIN;
    if (s > MS_PREFS_SENS_MAX) s = MS_PREFS_SENS_MAX;
    for (int i = 0; i < MS_USE_COUNT; i++) p->sens_q8[i] = s;
}

int ms_prefs_motion_on(const ms_prefs_t *cart, const ms_prefs_t *device)
{
    if (cart && (cart->flags & MS_PREFS_F_MOTION_OFF)) return 0;
    if (device && (device->flags & MS_PREFS_F_MOTION_OFF)) return 0;
    return 1;
}

void ms_prefs_apply(const ms_prefs_t *p, ms_use_t use, ms_axis_cfg_t *cfg)
{
    if (!p || !cfg || (unsigned)use >= (unsigned)MS_USE_COUNT) return;
    ms_prefs_t c = *p;
    ms_prefs_clamp(&c);
    const int32_t s = c.sens_q8[use];

    /* Range, not output: a bigger sens means full axis sooner. */
    cfg->full_mdps = (int32_t)(((int64_t)cfg->full_mdps * 256) / s);
    cfg->full_mdeg = (int32_t)(((int64_t)cfg->full_mdeg * 256) / s);
    /* Scaling the full range can push it under the deadband (sens 4x on a 4 deg
     * deadband with 8 deg full). The deadband wins: an axis that can never
     * leave zero is worse than one that is merely blunt. */
    if (cfg->full_mdps <= cfg->db_mdps) cfg->full_mdps = cfg->db_mdps + 1;
    if (cfg->full_mdeg <= cfg->db_mdeg) cfg->full_mdeg = cfg->db_mdeg + 1;
    if (c.expo_q8[use]) cfg->expo_q8 = c.expo_q8[use];
    cfg->invert = (int32_t)((c.invert_mask >> (unsigned)use) & 1u);
}

const char *ms_prefs_str(const ms_prefs_t *p, char *buf, size_t cap)
{
    if (!buf || !cap) return "";
    if (!p) { snprintf(buf, cap, "no prefs"); return buf; }
    char inv[4] = { '-', '-', '-', 0 };
    static const char *nm[MS_USE_COUNT] = { "aim", "steer", "fly" };
    for (int i = 0; i < MS_USE_COUNT; i++)
        if (p->invert_mask & (1u << i)) inv[i] = nm[i][0];
    snprintf(buf, cap, "motion %s, sens aim %d steer %d fly %d, invert %s",
             (p->flags & MS_PREFS_F_MOTION_OFF) ? "off" : "on",
             p->sens_q8[0], p->sens_q8[1], p->sens_q8[2], inv);
    return buf;
}
