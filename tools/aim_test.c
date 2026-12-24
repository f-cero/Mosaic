/* SPDX-License-Identifier: Apache-2.0 */
/* ms_aim acceptance test (PLAT-021/022/023/025/062). Every number the docs
 * quote about aiming comes from here.
 *
 * The model (docs/33, docs/60): an encoder click is a TARGET the view pays off
 * with a bounded ramp (accelerate, brake, land); the gyro is a RATE whose
 * per-frame delta is added to that step. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_aim.h"
#include "mosaic/ms_vm.h"
#include "mosaic/ms_game.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

/* Idle frames until the debt is paid; returns the angle those frames turned and
 * how many frames it took (0 = already paid). */
static int32_t settle(ms_aim_t *a, const ms_aim_cfg_t *c, int n, int *frames)
{
    ms_aim_in_t in; memset(&in, 0, sizeof in);
    int32_t total = 0; int used = 0;
    for (int i = 0; i < n; i++) {
        int32_t t = ms_aim_step(a, c, &in);
        total += t;
        if (t != 0) used = i + 1;
        if (a->enc_debt_md == 0 && a->enc_step_md == 0) break;
    }
    if (frames) *frames = used;
    return total;
}

int main(void)
{
    ms_aim_cfg_t c; ms_aim_defaults(&c);

    /* 1. one click is a target: paid exactly, landed on, not snapped to */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 1;
        int32_t t1 = ms_aim_step(&a, &c, &in);
        int frames = 0;
        int32_t rest = settle(&a, &c, 600, &frames);
        snprintf(buf, sizeof buf, "first frame %d md of %d; landed in %d more, debt %d, yaw %d",
                 t1, c.detent_md, frames, a.enc_debt_md, a.yaw);
        check("one click lands exactly on detent_md and leaves no debt",
              t1 + rest == c.detent_md && a.enc_debt_md == 0 && a.enc_step_md == 0 &&
              a.yaw == c.detent_md, buf);
        snprintf(buf, sizeof buf, "first frame %d md of a %d md click (%d frames to land)",
                 t1, c.detent_md, frames);
        check("a click is not a snap: the first frame is a fraction of it",
              t1 > 0 && t1 < c.detent_md, buf);
    }

    /* 2. the ramp is bounded: no frame changes the turn by more than enc_accel_md */
    {
        ms_aim_cfg_t t = c;
        int bad = 0, maxd = 0; int32_t prev = 0;
        /* a single click, three quick clicks, a flick and a reversal, in one run */
        ms_aim_t a; ms_aim_init(&a, 0);
        for (int f = 0; f < 400; f++) {
            ms_aim_in_t in; memset(&in, 0, sizeof in);
            if (f == 0) in.enc_delta = 1;
            if (f >= 60 && f < 63) in.enc_delta = 3;
            if (f >= 120 && f < 126) in.enc_delta = 1;      /* six-frame flick */
            if (f >= 200 && f < 203) in.enc_delta = -2;     /* reverse         */
            int32_t turn = ms_aim_step(&a, &t, &in);
            int d = ms_aim_abs(turn - prev);
            if (d > maxd) maxd = d;
            if (d > t.enc_accel_md) bad++;
            prev = turn;
        }
        snprintf(buf, sizeof buf, "%d frames over enc_accel_md (%d), largest change %d md",
                 bad, (int)t.enc_accel_md, maxd);
        check("the turn never changes by more than enc_accel_md in a frame", bad == 0, buf);
    }

    /* 3. clicks stack: a six-frame flick pays six detents and climbs past a click */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        int32_t peak = 0, total = 0;
        for (int i = 0; i < 6; i++) {
            in.enc_delta = 1;
            int32_t t = ms_aim_step(&a, &c, &in);
            total += t;
            if (ms_aim_abs(t) > peak) peak = ms_aim_abs(t);
        }
        int32_t rest = settle(&a, &c, 600, NULL);
        snprintf(buf, sizeof buf, "flick peak %d md/frame (cap %d); total %d of %d",
                 peak, (int)c.enc_max_md, total + rest, 6 * c.detent_md);
        check("a flick climbs toward the cap and stays under it",
              peak > c.turn_floor_md && peak <= c.enc_max_md, buf);
        check("a flick pays exactly six detents", total + rest == 6 * c.detent_md, buf);
    }

    /* 4. a still hand holds still: 10 minutes of sub-floor noise */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.gyro_mdps = MS_AIM_GYRO_DB - 50;          /* below the deadband */
        for (int i = 0; i < MS_AIM_HZ * 600; i++) ms_aim_step(&a, &c, &in);
        snprintf(buf, sizeof buf, "10 min at %d mdeg/s -> yaw %d mdeg",
                 MS_AIM_GYRO_DB - 50, a.yaw);
        check("the view does not crawl while the pad is still", a.yaw == 0, buf);
    }

    /* 5. above the floor the gyro integrates the real rate */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.gyro_mdps = 10 * MS_DEG;                  /* 10 deg/s */
        for (int i = 0; i < 60; i++) ms_aim_step(&a, &c, &in);
        /* one second at 10 deg/s less the deadband = 9.7 deg */
        snprintf(buf, sizeof buf, "1 s at 10 deg/s -> %d mdeg (want 9700 +-60)", a.yaw);
        check("a real rate integrates to the right angle",
              ms_aim_abs(a.yaw - 9700) <= 60, buf);
    }

    /* 6. the gyro's per-frame delta is ADDED to the encoder's step, per frame */
    {
        ms_aim_t e, g, both; ms_aim_init(&e, 0); ms_aim_init(&g, 0); ms_aim_init(&both, 0);
        ms_aim_in_t ie, ig, ib;
        memset(&ie, 0, sizeof ie); memset(&ig, 0, sizeof ig); memset(&ib, 0, sizeof ib);
        ie.enc_delta = 1; ib.enc_delta = 1;
        ig.gyro_mdps = 15 * MS_DEG; ib.gyro_mdps = 15 * MS_DEG;
        int bad = 0; int32_t sum = 0;
        for (int i = 0; i < 120; i++) {
            int32_t te = ms_aim_step(&e, &c, &ie);
            int32_t tg = ms_aim_step(&g, &c, &ig);
            int32_t tb = ms_aim_step(&both, &c, &ib);
            if (tb != te + tg) bad++;
            sum += tb;
        }
        snprintf(buf, sizeof buf, "%d of 120 frames differ from enc + gyro; 120-frame sum %d md",
                 bad, sum);
        check("the gyro delta is added to the encoder step frame by frame, not blended",
              bad == 0, buf);
    }

    /* 7. a reversal turns round without a jump and still totals exactly zero */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 2;
        int32_t tot = ms_aim_step(&a, &c, &in);
        in.enc_delta = 0;
        for (int i = 0; i < 3; i++) tot += ms_aim_step(&a, &c, &in);
        in.enc_delta = -2;
        tot += ms_aim_step(&a, &c, &in);
        in.enc_delta = 0;
        tot += settle(&a, &c, 600, NULL);
        snprintf(buf, sizeof buf, "2 detents, 3 frames, 2 detents back -> total %d md, yaw %d",
                 tot, a.yaw);
        check("a reversal cancels the debt exactly and leaves the view where it was",
              tot == 0 && a.yaw == 0 && a.enc_debt_md == 0, buf);
    }

    /* 8. ADS scales the detent down and the gyro up, in opposite directions */
    {
        ms_aim_t h, d; ms_aim_init(&h, 0); ms_aim_init(&d, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 3;
        int32_t hip = ms_aim_step(&h, &c, &in) + settle(&h, &c, 600, NULL);
        in.ads = 1;
        int32_t ads = ms_aim_step(&d, &c, &in) + settle(&d, &c, 600, NULL);
        snprintf(buf, sizeof buf, "hip %d md vs ADS %d md per 3 detents", hip, ads);
        check("ADS slows the encoder", ads < hip && ads > hip / 3, buf);

        ms_aim_t h2, d2; ms_aim_init(&h2, 0); ms_aim_init(&d2, 0);
        ms_aim_in_t g; memset(&g, 0, sizeof g);
        g.gyro_mdps = 20 * MS_DEG;
        int32_t hip_g = ms_aim_step(&h2, &c, &g);
        g.ads = 1;
        int32_t ads_g = ms_aim_step(&d2, &c, &g);
        snprintf(buf, sizeof buf, "hip %d mdeg vs ADS %d mdeg in one frame at 20 deg/s",
                 hip_g, ads_g);
        check("ADS raises the gyro gain", ads_g > hip_g, buf);
    }

    /* 9. absurd input is clamped, not integrated into a spin */
    {
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.gyro_mdps = 200000;                        /* 200 deg/s of garbage */
        int32_t t = ms_aim_step(&a, &c, &in);
        snprintf(buf, sizeof buf, "%d mdeg in one frame (clamp %d)", t, c.enc_max_md);
        check("a garbage rate cannot spin the view", ms_aim_abs(t) <= c.enc_max_md, buf);
    }

    /* 10. the motion-sickness floor holds at the bottom of the range */
    {
        ms_aim_cfg_t low = c;
        low.detent_md = 200;                          /* a very low sensitivity */
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 1;
        int32_t t1 = ms_aim_step(&a, &low, &in);
        snprintf(buf, sizeof buf, "1 detent of %d md at low sensitivity -> %d md in one frame (floor %d)",
                 low.detent_md, t1, low.turn_floor_md);
        check("no setting is slower than the floor: a sub-floor click is paid at once",
              t1 == low.detent_md && a.enc_debt_md == 0, buf);
    }

    /* 11. recentre snaps, drops the debt, and leaves the reticle honest */
    {
        ms_aim_t a; ms_aim_init(&a, 90000);           /* 90 deg right */
        ms_aim_recentre(&a, 0, &c);
        snprintf(buf, sizeof buf, "yaw %d mdeg, reticle %d px", a.yaw, a.reticle_px);
        check("recentre puts the aim on the body's facing",
              a.yaw == 0 && a.reticle_px == 0, buf);

        ms_aim_t b; ms_aim_init(&b, 0);
        ms_aim_in_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 4;
        ms_aim_step(&b, &c, &in);                     /* leaves a debt in flight */
        ms_aim_recentre(&b, 45000, &c);
        in.enc_delta = 0;                             /* the knob is not moving any more */
        int32_t after = 0; int left = 0;
        for (int i = 0; i < 300; i++) after += ms_aim_step(&b, &c, &in), left |= (b.enc_debt_md != 0);
        snprintf(buf, sizeof buf, "yaw %d mdeg, debt %d, moved %d mdeg in 300 idle frames",
                 b.yaw, b.enc_debt_md, after);
        check("recentre drops the debt in flight: nothing arrives late",
              b.yaw == 45000 && b.enc_debt_md == 0 && after == 0 && !left, buf);
    }

    /* 12. determinism: the same sequence twice agrees to the milli-degree */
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
        snprintf(buf, sizeof buf, "%d vs %d mdeg after 500 frames (debt %d vs %d)",
                 a.yaw, b.yaw, a.enc_debt_md, b.enc_debt_md);
        check("the integrator is exact integer arithmetic",
              a.yaw == b.yaw && a.enc_debt_md == b.enc_debt_md, buf);
    }

    /* 13. wrap keeps aim in +/-180 deg through a full spin */
    {
        int32_t past = ms_aim_wrap(180 * MS_DEG + 10);   /* 10 mdeg past the back */
        int32_t ninety = ms_aim_wrap(190 * MS_DEG);      /* a real 190 deg       */
        snprintf(buf, sizeof buf, "180 deg+10mdeg -> %d, 190 deg -> %d", past, ninety);
        check("aim wraps at the back of the head",
              past == -(180 * MS_DEG - 10) && ninety == -170 * MS_DEG, buf);
    }

    /* 14. the opcode seam: a cart steps the aim with AIMSTP (PLAT-062) -------- */
    {
        static ms_game_t gm;
        memset(&gm, 0, sizeof gm);
        ms_aim_defaults(&gm.aim_cfg);
        ms_aim_init(&gm.aim, 0);
        gm.aim_ready = 1;

        uint8_t img[32 + 16 + 32];
        memset(img, 0, sizeof img);
        ms_wr32(img, MS_PROG_MAGIC); ms_wr32(img + 4, 1);
        ms_wr32(img + 8, 16); ms_wr32(img + 12, 32 + 16);
        ms_wr16(img + 16, 1);                       /* one entity */
        img[32] = MSOP_AIMSTP; img[33] = 0; img[34] = 1; img[35] = 0;   /* dst r0, axis Y */
        img[36] = MSOP_RET;
        ms_wr16(img + 32 + 16 + 0, 0xFFFF);         /* start_pc: none */
        ms_wr16(img + 32 + 16 + 2, 0);              /* update_pc = 0 */
        memcpy(img + 32 + 16 + 16, "aim", 3);

        ms_program_t pr; ms_vm_t vm;
        const int prc = ms_program_parse(&pr, img, sizeof img);
        ms_vm_init(&vm, &pr, &gm);
        ms_input_t in; memset(&in, 0, sizeof in);
        in.enc_delta = 1;                           /* one click  */
        in.gyro_dps[1] = 12 * 65536;                /* 12 deg/s on the yaw axis */
        ms_vm_update(&vm, &in);
        const int32_t t1 = (int32_t)vm.ents[0].reg[0];
        in.enc_delta = 0;                           /* the knob clicked once */
        ms_vm_update(&vm, &in);
        const int32_t t2 = (int32_t)vm.ents[0].reg[0];
        /* frame 1: 1500 md of ramp + (12 deg/s - 0.3 deadband)/60 = 195 md gyro */
        const int32_t e1 = (int32_t)((int64_t)(1500 + 195) * 65536 / 1000);
        const int32_t e2 = (int32_t)((int64_t)(3000 + 195) * 65536 / 1000);
        snprintf(buf, sizeof buf, "parse %d; AIMSTP frame 1 -> %d (want %d), frame 2 -> %d (want %d)",
                 prc, (int)t1, (int)e1, (int)t2, (int)e2);
        check("AIMSTP steps the game's aim and returns the turn in 16.16 degrees",
              prc == 0 && t1 == e1 && t2 == e2, buf);
        check("AIMSTP moved the game's own aim state, not just a register",
              gm.aim.yaw == 1500 + 195 + 3000 + 195 && gm.aim.enc_debt_md == 1500, buf);
    }

    /* 15. the `aim=` record: a cart tunes the ramp, token by token ---------- */
    {
        ms_aim_cfg_t t;
        int rc = ms_aim_cfg_parse(&t, "detent=10 accel=2.0 cap=15 ads_enc=0.5 ads_gyro=2 gyro=0.5 gyro_max=250");
        snprintf(buf, sizeof buf, "rc %d: detent %d accel %d cap %d gyro %d, ads %d/%d, max %d",
                 rc, (int)t.detent_md, (int)t.enc_accel_md, (int)t.enc_max_md, (int)t.gyro_gain_q8,
                 (int)t.ads_enc_q8, (int)t.ads_gyro_q8, (int)t.gyro_max_mdps);
        check("aim= sets every key it names, in degrees",
              rc == 0 && t.detent_md == 10000 && t.enc_accel_md == 2000 && t.enc_max_md == 15000 &&
              t.gyro_gain_q8 == 128 && t.ads_enc_q8 == 128 && t.ads_gyro_q8 == 512 &&
              t.gyro_max_mdps == 250000, buf);

        rc = ms_aim_cfg_parse(&t, "detent=4.5");
        snprintf(buf, sizeof buf, "rc %d: detent %d, accel %d, cap %d (defaults 1500 / 12000)",
                 rc, (int)t.detent_md, (int)t.enc_accel_md, (int)t.enc_max_md);
        check("aim= changes only the keys it names",
              rc == 0 && t.detent_md == 4500 && t.enc_accel_md == 1500 && t.enc_max_md == 12000, buf);

        const ms_aim_cfg_t before = t;            /* t holds the detent=4.5 cfg */
        rc = ms_aim_cfg_parse(&t, "detent=6 wobble=3");
        snprintf(buf, sizeof buf, "rc %d, detent %d (was %d) and cap %d (was %d)",
                 rc, (int)t.detent_md, (int)before.detent_md, (int)t.enc_max_md, (int)before.enc_max_md);
        check("aim= refuses an unknown key and changes nothing",
              rc < 0 && t.detent_md == before.detent_md && t.enc_max_md == before.enc_max_md, buf);

        rc = ms_aim_cfg_parse(&t, "detent=0 accel=0 cap=1");
        snprintf(buf, sizeof buf, "rc %d: detent %d accel %d cap %d",
                 rc, (int)t.detent_md, (int)t.enc_accel_md, (int)t.enc_max_md);
        check("aim= clamps: no zero detent, no zero accel, cap never below accel",
              rc == 0 && t.detent_md >= 500 && t.enc_accel_md >= 100 && t.enc_max_md >= t.enc_accel_md, buf);

        rc = ms_aim_cfg_parse(&t, "detent=6x");
        snprintf(buf, sizeof buf, "rc %d", rc);
        check("aim= refuses a value with trailing junk", rc < 0, buf);
    }

    /* 16. the record travels in the manifest and parses from it ----------- */
    {
        ms_manifest_t m;
        const char *txt = "title=T\nmode=rich\nvoices=16\naim=detent=9 accel=3 cap=14\n";
        const int prc = ms_manifest_parse(&m, txt, strlen(txt));
        ms_aim_cfg_t t; ms_aim_defaults(&t);
        const int rc = prc == 0 ? ms_aim_cfg_parse(&t, m.aim) : -1;
        snprintf(buf, sizeof buf, "manifest rc %d, aim=`%s` -> detent %d accel %d cap %d",
                 prc, m.aim, (int)t.detent_md, (int)t.enc_accel_md, (int)t.enc_max_md);
        check("the manifest keeps the aim= record and it parses back",
              prc == 0 && !strcmp(m.aim, "detent=9 accel=3 cap=14") && rc == 0 &&
              t.detent_md == 9000 && t.enc_accel_md == 3000 && t.enc_max_md == 14000, buf);
    }

    /* 17. the player's sensitivity reaches the aim model (PLAT-024/062) ------ */
    {
        ms_aim_cfg_t base; ms_aim_defaults(&base);
        ms_prefs_t p; ms_prefs_default(&p);
        p.sens_q8[MS_USE_AIM] = 384;                 /* 1.5x */
        ms_aim_cfg_t c = base;
        ms_aim_apply_prefs(&c, &p);
        snprintf(buf, sizeof buf, "sens 384: detent %d gyro %d ads_gyro %d; accel %d cap %d ads_enc %d",
                 (int)c.detent_md, (int)c.gyro_gain_q8, (int)c.ads_gyro_q8,
                 (int)c.enc_accel_md, (int)c.enc_max_md, (int)c.ads_enc_q8);
        check("player sens 1.5x scales detent and both gyro gains, not the ramp",
              c.detent_md == 9000 && c.gyro_gain_q8 == 384 && c.ads_gyro_q8 == 615 &&
              c.enc_accel_md == base.enc_accel_md && c.enc_max_md == base.enc_max_md &&
              c.ads_enc_q8 == base.ads_enc_q8, buf);

        p.sens_q8[MS_USE_AIM] = 128;
        c = base; ms_aim_apply_prefs(&c, &p);
        snprintf(buf, sizeof buf, "sens 0.5x: detent %d gyro %d", (int)c.detent_md, (int)c.gyro_gain_q8);
        check("player sens 0.5x halves the travel", c.detent_md == 3000 && c.gyro_gain_q8 == 128, buf);

        ms_prefs_default(&p);
        p.flags |= MS_PREFS_F_MOTION_OFF;
        c = base; ms_aim_apply_prefs(&c, &p);
        snprintf(buf, sizeof buf, "motion off: detent %d, gyro %d / %d",
                 (int)c.detent_md, (int)c.gyro_gain_q8, (int)c.ads_gyro_q8);
        check("motion off zeroes the gyro gains and leaves the knob alone",
              c.detent_md == base.detent_md && c.gyro_gain_q8 == 0 && c.ads_gyro_q8 == 0, buf);

        /* the game binds prefs over the cart's own tuning; binding twice must not compound */
        static ms_game_t g;
        memset(&g, 0, sizeof g);
        g.aim_base = base; g.aim_cfg = base; g.aim_ready = 1;
        ms_prefs_default(&p); p.sens_q8[MS_USE_AIM] = 384;
        ms_game_bind_prefs(&g, &p);
        ms_game_bind_prefs(&g, &p);
        snprintf(buf, sizeof buf, "bound twice: detent %d (want 9000, not 13500), gyro %d",
                 (int)g.aim_cfg.detent_md, (int)g.aim_cfg.gyro_gain_q8);
        check("binding prefs twice does not compound",
              g.aim_cfg.detent_md == 9000 && g.aim_cfg.gyro_gain_q8 == 384, buf);
        ms_game_bind_prefs(&g, NULL);
        snprintf(buf, sizeof buf, "unbound: detent %d gyro %d", (int)g.aim_cfg.detent_md, (int)g.aim_cfg.gyro_gain_q8);
        check("unbinding returns the cart's own tuning",
              g.aim_cfg.detent_md == base.detent_md && g.aim_cfg.gyro_gain_q8 == base.gyro_gain_q8, buf);

        /* end to end through ms_aim_step: the same click travels 1.5x farther */
        ms_aim_t a; ms_aim_init(&a, 0);
        ms_prefs_default(&p); p.sens_q8[MS_USE_AIM] = 384;
        c = base; ms_aim_apply_prefs(&c, &p);
        int32_t total = 0;
        for (int f = 0; f < 20; f++) {
            ms_aim_in_t ai; memset(&ai, 0, sizeof ai);
            ai.enc_delta = (f == 0) ? 1 : 0;
            total += ms_aim_step(&a, &c, &ai);
        }
        snprintf(buf, sizeof buf, "one click at 1.5x: total %d md (default 6000, want 9000), yaw %d",
                 (int)total, (int)a.yaw);
        check("a click at 1.5x travels 9 degrees instead of 6", total == 9000 && a.yaw == 9000, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
