/* SPDX-License-Identifier: Apache-2.0 */
/* ms_pal.c — palettes as data (PLAT-057). See ms_mat.h. */
#include "mosaic/ms_mat.h"
#include <string.h>

static unsigned clampu(unsigned v, unsigned hi) { return v > hi ? hi : v; }

uint16_t ms_mat_rgb(unsigned r, unsigned g, unsigned b)
{
    return (uint16_t)((clampu(r, 31) << 11) | (clampu(g, 63) << 5) | clampu(b, 31));
}

void ms_mat_rgb8(uint16_t *dst, int i, unsigned r, unsigned g, unsigned b)
{
    if (!dst || i < 0 || i >= MS_MAT_N) return;
    dst[i] = ms_mat_rgb(r * 31u / 255u, g * 63u / 255u, b * 31u / 255u);
}

/* A ramp is interpolated in 8-bit-equivalent space (5/6/5 scaled up by 8), then
 * repacked. Doing it per channel in the packed domain would bias the middle of
 * the ramp toward whichever channel has the coarser field. */
void ms_mat_ramp(uint16_t *dst, int first, int count, uint16_t a, uint16_t b)
{
    if (!dst || count <= 0 || first < 0) return;
    const int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
    const int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
    for (int k = 0; k < count; k++) {
        const int i = first + k;
        if (i >= MS_MAT_N) break;
        const int t = (count == 1) ? 0 : (k * 256) / (count - 1);
        const int r = ar + ((br - ar) * t + 128) / 256;
        const int g = ag + ((bg - ag) * t + 128) / 256;
        const int bl = ab + ((bb - ab) * t + 128) / 256;
        dst[i] = ms_mat_rgb((unsigned)r, (unsigned)g, (unsigned)bl);
    }
}

void ms_mat_hue(uint16_t *dst, const uint16_t *src, int r, int g, int b)
{
    if (!dst || !src) return;
    for (int i = 1; i < MS_MAT_N; i++) {          /* 0 stays transparent */
        const unsigned cr = ((src[i] >> 11) & 31), cg = ((src[i] >> 5) & 63), cb = src[i] & 31;
        dst[i] = ms_mat_rgb((unsigned)((int)cr + r), (unsigned)((int)cg + g),
                            (unsigned)((int)cb + b));
    }
    dst[0] = 0;
}

unsigned ms_mat_chroma(uint16_t c)
{
    const unsigned r = ((c >> 11) & 31), g = ((c >> 5) & 63) >> 1, b = c & 31;
    unsigned hi = r, lo = r;
    if (g > hi) hi = g;
    if (b > hi) hi = b;
    if (g < lo) lo = g;
    if (b < lo) lo = b;
    return hi - lo;
}

unsigned ms_mat_dist(uint16_t a, uint16_t b)
{
    const int ar = (a >> 11) & 31, ag = ((a >> 5) & 63) >> 1, ab = a & 31;
    const int br = (b >> 11) & 31, bg = ((b >> 5) & 63) >> 1, bb = b & 31;
    const int dr = ar > br ? ar - br : br - ar;
    const int dg = ag > bg ? ag - bg : bg - ag;
    const int db = ab > bb ? ab - bb : bb - ab;
    /* 3/5/2 weights over a 0..31 span: a full-scale difference is 310, scaled to
     * 0..255 by *255/310. */
    return (unsigned)((3 * dr + 5 * dg + 2 * db) * 255u / 310u);
}

int ms_mat_bank_add(ms_mat_bank_t *b, const uint16_t *pal)
{
    if (!b || !pal || b->n >= MS_MAT_MAX) return -1;
    memcpy(b->rgb[b->n], pal, sizeof b->rgb[0]);
    return b->n++;
}

const uint16_t *ms_mat_bank_at(const ms_mat_bank_t *b, int i)
{
    if (!b || i < 0 || i >= b->n) return NULL;
    return b->rgb[i];
}
