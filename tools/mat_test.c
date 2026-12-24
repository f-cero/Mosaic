/* SPDX-License-Identifier: Apache-2.0
 * mat_test.c — the palette contract (PLAT-057).
 *
 * The claim being tested is not "colours exist". It is that a scene can put an
 * object on a surface and have the two stay distinguishable, and that the way it
 * does that is measurable: chroma and channel distance of the palette entries
 * themselves, before a single pixel is drawn. If a figure's palette is 40 units
 * away from every shade of the wall behind it, no amount of fog or dithering
 * brings them back together, and the check fails at authoring time rather than
 * during a playtest.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_mat.h"

static int fails;
static char det[224];
static void check(const char *n, int ok, const char *d)
{
    printf("  %-58s %s   %s\n", n, ok ? "PASS" : "FAIL", d);
    if (!ok) fails++;
}

int main(void)
{
    /* 1. packing clamps rather than wrapping */
    check("packing clamps instead of masking",
          ms_mat_rgb(31, 63, 31) == 0xFFFF && ms_mat_rgb(40, 70, 40) == 0xFFFF &&
          ms_mat_rgb(0, 0, 0) == 0, "31/63/31 -> FFFF, 40/70/40 -> FFFF");

    /* 2. a ramp is exact at both ends and monotone in luminance */
    {
        uint16_t p[MS_MAT_N];
        memset(p, 0, sizeof p);
        const uint16_t a = ms_mat_rgb(2, 4, 6), b = ms_mat_rgb(28, 56, 24);
        ms_mat_ramp(p, 1, 24, a, b);
        int mono = 1, prev = -1;
        for (int i = 1; i <= 24; i++) {
            const int lum = (((p[i] >> 11) & 31) * 3 + ((p[i] >> 5) & 63) + (p[i] & 31) * 2) / 6;
            if (lum < prev) mono = 0;
            prev = lum;
        }
        snprintf(det, sizeof det, "ends %04X/%04X, 24 entries monotone=%d", p[1], p[24], mono);
        check("a ramp hits both ends and never reverses", p[1] == a && p[24] == b && mono, det);
    }

    /* 3. a tint is additive with clamping, and never touches transparency */
    {
        uint16_t src[MS_MAT_N], dst[MS_MAT_N];
        memset(src, 0, sizeof src); memset(dst, 0xFF, sizeof dst);
        src[0] = ms_mat_rgb(20, 30, 20);
        src[5] = ms_mat_rgb(2, 4, 2);
        src[6] = ms_mat_rgb(30, 62, 30);
        ms_mat_hue(dst, src, 8, 4, 0);
        snprintf(det, sizeof det, "idx0 %04X, dark->%04X, bright->%04X", dst[0], dst[5], dst[6]);
        check("a tint clamps at the top and leaves index 0 transparent",
              dst[0] == 0 && dst[5] == ms_mat_rgb(10, 8, 2) && dst[6] == ms_mat_rgb(31, 63, 30), det);
    }

    /* 4. the actual materials, and the number that says they will not merge:
     *    a cool stone wall, a warm sand pillar, and a figure in front of both.
     *
     *    Authored in 8-bit, like a human picks colours. The first version of this
     *    test handed 8-bit numbers straight to the 5/6/5 packer, which clamped
     *    them to near-white and made every material identical -- the test was
     *    measuring its own bug, and passing for the wrong reason is exactly the
     *    failure mode a colour test is supposed to prevent. */
    {
        uint16_t stone[MS_MAT_N], sand[MS_MAT_N], fig[MS_MAT_N], e[2];
        memset(stone, 0, sizeof stone);
        memset(sand, 0, sizeof sand);
        memset(fig, 0, sizeof fig);

        ms_mat_rgb8(e, 0, 26, 30, 40);   ms_mat_rgb8(e, 1, 128, 140, 158);
        ms_mat_ramp(stone, 1, 24, e[0], e[1]);
        ms_mat_rgb8(e, 0, 52, 38, 24);   ms_mat_rgb8(e, 1, 204, 168, 116);
        ms_mat_ramp(sand, 1, 24, e[0], e[1]);

        ms_mat_rgb8(fig, 1, 70, 50, 0);      /* outline */
        ms_mat_rgb8(fig, 2, 250, 200, 40);   /* body    */
        ms_mat_rgb8(fig, 3, 255, 236, 170);  /* head    */
        ms_mat_rgb8(fig, 4, 240, 180, 30);    /* limbs   */

        unsigned stone_max = 0, fig_min = 99;
        for (int i = 1; i <= 24; i++) {
            const unsigned c = ms_mat_chroma(stone[i]);
            if (c > stone_max) stone_max = c;
        }
        for (int i = 2; i <= 4; i += 2) {          /* body, limbs: not the head */
            const unsigned c = ms_mat_chroma(fig[i]);
            if (c < fig_min) fig_min = c;
        }
        snprintf(det, sizeof det, "stone chroma <= %u, figure chroma >= %u", stone_max, fig_min);
        check("a wall is grey and a figure is saturated", stone_max <= 6 && fig_min >= 12, det);

        /* Measured against the shades a wall actually SHOWS. A ramp runs from
         * near-black to pale, and in 5/6/5 the dark end of every material is
         * within a few units of the dark end of every other -- which is exactly
         * why a figure's first palette entry is an outline (index 1) rather than
         * a colour: the silhouette does that work, not the fill. So the fill is
         * checked against the lit half of each ramp, entries 6..20. */
        unsigned near = 255, neari = 0, nearj = 0;
        for (int i = 2; i <= 4; i++) {
            for (int j = 6; j <= 20; j++) {
                const unsigned d1 = ms_mat_dist(fig[i], stone[j]);
                const unsigned d2 = ms_mat_dist(fig[i], sand[j]);
                if (d1 < near) { near = d1; neari = (unsigned)i; nearj = (unsigned)j; }
                if (d2 < near) { near = d2; neari = (unsigned)i; nearj = (unsigned)j; }
            }
        }
        snprintf(det, sizeof det, "closest figure/wall pair %u apart (fig[%u] vs mat[%u])",
                 near, neari, nearj);
        check("every figure fill is far from every lit wall shade", near >= 35, det);
    }

    /* 5. the bank fills to its capacity, contiguous, refuses one more, and a
     *    bad index returns NULL instead of reading someone else's colour. The
     *    count is MS_MAT_MAX (16 since the strip pass raised it from 8); the
     *    probe indices below are written against the constant, not a literal,
     *    because the first version hard-coded "ninth" and passed for the wrong
     *    reason once the bank grew. */
    {
        ms_mat_bank_t bank;
        memset(&bank, 0, sizeof bank);
        uint16_t p[MS_MAT_N];
        int ok = 1;
        for (int k = 0; k < MS_MAT_MAX; k++) {
            memset(p, 0, sizeof p);
            p[7] = (uint16_t)(0x1000 + k);
            if (ms_mat_bank_add(&bank, p) != k) ok = 0;
        }
        uint16_t extra[MS_MAT_N];
        memset(extra, 0, sizeof extra);
        const int full = ms_mat_bank_add(&bank, extra);   /* one past cap: refused */
        snprintf(det, sizeof det, "n=%u of %d, add past cap -> %d, bank[5][7]=%04X",
                 bank.n, MS_MAT_MAX, full, bank.rgb[5][7]);
        check("the bank fills to capacity, refuses one more, and indexes flat",
              ok && bank.n == MS_MAT_MAX && full == -1 && bank.rgb[5][7] == 0x1005 &&
              ms_mat_bank_at(&bank, MS_MAT_MAX - 1) != NULL &&
              ms_mat_bank_at(&bank, MS_MAT_MAX) == NULL &&
              ms_mat_bank_at(&bank, -1) == NULL, det);
    }

    /* 6. two palettes, one texture: the same eight bits become two materials.
     *    That is the point of the bank, stated as a test. */
    {
        uint16_t a[MS_MAT_N], b[MS_MAT_N];
        memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        ms_mat_ramp(a, 1, 8, ms_mat_rgb(10, 10, 10), ms_mat_rgb(30, 30, 30));
        ms_mat_ramp(b, 1, 8, ms_mat_rgb(30, 4, 4), ms_mat_rgb(4, 30, 8));
        const unsigned d = ms_mat_dist(a[5], b[5]);
        snprintf(det, sizeof det, "same index, two palettes: %u apart", d);
        check("one texture through two palettes is two different materials", d > 30, det);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails,
           fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
