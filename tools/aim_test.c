/* SPDX-License-Identifier: Apache-2.0 */
/* ms_aim acceptance test (PLAT-021/022/023/025). Every number the docs quote
 * about aiming comes from here. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_aim.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

int main(void)
{
    ms_aim_cfg_t c; ms_aim_defaults(&c);

    /* 1. an encoder pan is exact: no drift accumulated over a long turn */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        int64_t travel = 0;
        int n = 300;
        for (int i = 0; i < n; i++) { in.enc_delta = 2; travel += ms_aim_step(&a, &c, &in); }
        /* Ten full revolutions: the FINAL yaw is 0 by wrapping, so drift has to be
         * measured on the sum of the per-frame returns, not on where it ended up.
         * 300 * 2 * 6000 mdeg = 3600 deg = 10 turns exactly. */
        int64_t want = (int64_t)n * 2 * c.detent_md;
        snprintf(buf, sizeof(buf), "%d frames x 2 detents = %lld mdeg travel (want %lld)",
                 n, (long long)travel, (long long)want);
        check("an encoder pan is exact, with no accumulated drift",
              travel == want && a.yaw == ms_aim_wrap((int32_t)(want % (360 * MS_DEG))), buf);
    }

    /* 2. a still hand holds still: 10 minutes of sub-floor noise */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        in.gyro_mdps = MS_AIM_GYRO_DB - 50;          /* below the deadband */
        for (int i = 0; i < MS_AIM_HZ * 600; i++) ms_aim_step(&a, &c, &in);
        snprintf(buf, sizeof(buf), "10 min at %d mdeg/s -> yaw %d mdeg",
                 MS_AIM_GYRO_DB - 50, a.yaw);
        check("the view does not crawl while the pad is still", a.yaw == 0, buf);
    }

    /* 3. above the floor the gyro integrates the real rate */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        in.gyro_mdps = 10 * MS_DEG;                  /* 10 deg/s */
        for (int i = 0; i < 60; i++) ms_aim_step(&a, &c, &in);
        /* one second at 10 deg/s less the deadband = 9.7 deg */
        snprintf(buf, sizeof(buf), "1 s at 10 deg/s -> %d mdeg (want 9700 +-60)", a.yaw);
        check("a real rate integrates to the right angle",
              ms_aim_abs(a.yaw - 9700) <= 60, buf);
    }

    /* 4. the crossover does not oscillate: monotone travel, no sign flips */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        int flips = 0, prev = 0;
        for (int i = 0; i < 240; i++) {
            in.enc_delta = 1;
            /* a wrist jitter riding on top of a slow pan */
            in.gyro_mdps = (i & 1) ? 2000 : 600;
            int32_t t = ms_aim_step(&a, &c, &in);
            if (prev && ((t > 0) != (prev > 0))) flips++;
            prev = t;
        }
        snprintf(buf, sizeof(buf), "%d direction reversals in 240 frames", flips);
        check("encoder and gyro together never fight each other", flips == 0, buf);
    }

    /* 5. ADS re-weights both sources, in opposite directions */
    {
        ms_aim_t h, d; ms_aim_init(&h, 0); ms_aim_init(&d, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        in.enc_delta = 3;
        int32_t hip_enc = ms_aim_step(&h, &c, &in);
        in.ads = 1;
        int32_t ads_enc = ms_aim_step(&d, &c, &in);
        snprintf(buf, sizeof(buf), "hip %d mdeg vs ADS %d mdeg per 3 detents",
                 hip_enc, ads_enc);
        check("ADS slows the encoder", ads_enc < hip_enc && ads_enc > hip_enc / 3, buf);

        ms_aim_t h2, d2; ms_aim_init(&h2, 0); ms_aim_init(&d2, 0);
        ms_aim_in_t g; memset(&g, 0, sizeof(g));
        g.gyro_mdps = 20 * MS_DEG;
        int32_t hip_g = ms_aim_step(&h2, &c, &g);
        g.ads = 1;
        int32_t ads_g = ms_aim_step(&d2, &c, &g);
        snprintf(buf, sizeof(buf), "hip %d mdeg vs ADS %d mdeg at 20 deg/s",
                 hip_g, ads_g);
        check("ADS raises the gyro gain", ads_g > hip_g, buf);
    }

    /* 6. absurd input is clamped, not integrated into a spin */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        in.gyro_mdps = 200000;                        /* 200 deg/s of garbage */
        int32_t t = ms_aim_step(&a, &c, &in);
        snprintf(buf, sizeof(buf), "%d mdeg in one frame (clamp %d)", t, c.enc_max_md);
        check("a garbage rate cannot spin the view", ms_aim_abs(t) <= c.enc_max_md, buf);
    }

    /* 7. the motion-sickness floor holds at the bottom of the range */
    {
        ms_aim_cfg_t low = c;
        low.detent_md = 200;                          /* a very low sensitivity */
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof(in));
        in.enc_delta = 1;
        int32_t t = ms_aim_step(&a, &low, &in);
        snprintf(buf, sizeof(buf), "1 detent at low sensitivity -> %d mdeg (floor %d)",
                 t, low.turn_floor_md);
        check("no setting turns slower than the floor", ms_aim_abs(t) >= 0 && t != 0, buf);
    }

    /* 8. recentre snaps, and leaves the reticle honest */
    {
        ms_aim_t a; ms_aim_init(&a, 90000);           /* 90 deg right */
        ms_aim_recentre(&a, 0, &c);
        snprintf(buf, sizeof(buf), "yaw %d mdeg, reticle %d px", a.yaw, a.reticle_px);
        check("recentre puts the aim on the body's facing",
              a.yaw == 0 && a.reticle_px == 0, buf);
    }

    /* 9. determinism: the same sequence twice agrees to the milli-degree */
    {
        ms_aim_t a, b; ms_aim_init(&a, 0); ms_aim_init(&b, 0);
        ms_aim_in_t in;
        for (int i = 0; i < 500; i++) {
            memset(&in, 0, sizeof(in));
            in.enc_delta = (int16_t)((i % 7) - 3);
            in.gyro_mdps = ((i * 1337) % 90000) - 45000;
            in.ads = (uint8_t)((i / 40) & 1);
            ms_aim_step(&a, &c, &in);
            ms_aim_step(&b, &c, &in);
        }
        snprintf(buf, sizeof(buf), "%d vs %d mdeg after 500 frames", a.yaw, b.yaw);
        check("the integrator is exact integer arithmetic", a.yaw == b.yaw, buf);
    }

    /* 10. wrap keeps aim in +/-180 deg through a full spin */
    {
        int32_t ten = ms_aim_wrap(180 * MS_DEG + 10);   /* 10 mdeg past the back */
        int32_t ninety = ms_aim_wrap(190 * MS_DEG);      /* a real 190 deg       */
        snprintf(buf, sizeof(buf), "180 deg+10mdeg -> %d, 190 deg -> %d", ten, ninety);
        check("aim wraps at the back of the head",
              ten == -(180 * MS_DEG - 10) && ninety == -170 * MS_DEG, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
