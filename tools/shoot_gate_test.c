/* SPDX-License-Identifier: Apache-2.0 */
/* shoot_gate_test — the shooter view (PLAT-009 / PLAT-010 / PLAT-011).
 *
 *   1. 1P places the camera at the eye; 3P places it behind and to the right
 *      of the same aim point.
 *   2. 1P and 3P aim along a bit-identical ray (ms_cam_ray_centre), and a shot
 *      resolved along it hits the same thing at the same distance and point.
 *   3. The switch is one frame: the toggle frame does the same renderer work
 *      as the steady frame after it.
 *   4. 3P pulls in when a wall is behind the player and never closer than
 *      pull_min.
 *   5. ADS narrows the lens (proj grows) without moving the authority ray.
 *   6. The viewmodel: rest position, transparency, sway, recoil, muzzle flash,
 *      decay, clamp, clipped at the screen edge, drawn with no depth test.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_view.h"

#define W MS_R3D_W
#define H MS_R3D_H
#define GW 16
#define GH 24
#define NTEX 8

static int fails, passes;
static char buf[512];

static void check(const char *name, int ok, const char *detail)
{
    if (ok) { passes++; printf("  PASS %s  [%s]\n", name, detail); }
    else { fails++; printf("  FAIL %s  [%s]\n", name, detail); }
}

static uint8_t  tex[NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t pal[256];
static ms_r3d_world_t w;
static ms_r3d_t R;
static uint16_t fb[W * H];

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

static void build_world(void)
{
    memset(tex, 5, sizeof tex);            /* index 5 everywhere: opaque */
    for (int i = 0; i < 256; i++) pal[i] = col((i * 3) & 31, (i * 5) & 63, (i * 7) & 31);
    memset(&w, 0, sizeof w);
    w.w = GW; w.h = GH;
    w.n_wall = 4;
    w.floor_id = 2; w.ceil_id = 3;
    w.wall_h = MS_FIX(56);
    w.eye_h  = MS_FIX(24);
    w.n_tex = NTEX; w.tex = tex; w.pal = pal; w.n_pal = 1;
    for (int z = 0; z < GH; z++)
        for (int x = 0; x < GW; x++) {
            if (x == 0 || x == GW - 1) w.cell[z * GW + x] = 1;
            else if (z == GH - 1 || z == 0) w.cell[z * GW + x] = 1;
        }
    ms_r3d_init(&R, &w);
}

static ms_view_cfg_t cfg;        /* orbit 48, shoulder 8, eye_up 24, fov 90, ads 45, min 8 */
static ms_view_t V;
static ms_view_pose_t pose_open; /* x 64, z 120, looking +Z */

static void setup_view(void)
{
    memset(&cfg, 0, sizeof cfg);
    cfg.orbit = MS_FIX(48); cfg.shoulder = MS_FIX(8); cfg.eye_up = MS_FIX(24);
    cfg.fov = 16384; cfg.ads_fov = 8192; cfg.pull_min = MS_FIX(8);
    ms_view_reset(&V, &cfg);
    memset(&pose_open, 0, sizeof pose_open);
    pose_open.x = MS_FIX(64); pose_open.z = MS_FIX(120);
}

static int near_px(ms_fix a, ms_fix b, int tol_px)
{
    int64_t d = (int64_t)a - b;
    if (d < 0) d = -d;
    return d <= ((int64_t)tol_px << 16);
}

static int hit_eq(const ms_view_hit_t *a, const ms_view_hit_t *b)
{
    return a->kind == b->kind && a->actor == b->actor && a->dist == b->dist &&
           a->x == b->x && a->y == b->y && a->z == b->z;
}

int main(void)
{
    build_world();
    setup_view();
    printf("shoot_gate_test\n");

    /* ---- 1. 1P is at the eye, 3P is behind and right of the aim ----------- */
    {
        ms_view_pose_t p = pose_open;
        ms_view_cam(&V, &cfg, &p, &w);
        snprintf(buf, sizeof buf, "cam (%.0f %.0f %.0f) fwd[2] %d orbit %d third %d",
                 (double)V.cam.x / 65536.0, (double)V.cam.y / 65536.0, (double)V.cam.z / 65536.0,
                 (int)V.cam.fwd[2], (int)V.orbit, V.third);
        check("1P: the camera is the eye (aim point), looking +Z, orbit 0",
              V.cam.x == p.x && V.cam.y == p.y + cfg.eye_up && V.cam.z == p.z &&
              V.cam.fwd[2] > 65500 && V.cam.fwd[2] <= 65536 && V.orbit == 0 && V.third == 0, buf);

        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        snprintf(buf, sizeof buf, "eye (%.0f %.0f %.0f) target (%.0f %.0f %.0f) pulled %d orbit %.1f",
                 (double)V.cam.x / 65536.0, (double)V.cam.y / 65536.0, (double)V.cam.z / 65536.0,
                 (double)V.aim[0] / 65536.0, (double)V.aim[1] / 65536.0, (double)V.aim[2] / 65536.0,
                 V.pulled, (double)V.orbit / 65536.0);
        check("3P: the eye is orbit behind and shoulder right of the same aim point",
              V.third == 1 && V.pulled == 0 && V.orbit == cfg.orbit &&
              near_px(V.cam.z, p.z - cfg.orbit, 1) && near_px(V.cam.x, p.x + cfg.shoulder, 1) &&
              near_px(V.cam.y, p.y + cfg.eye_up, 1) &&
              V.aim[0] == p.x && V.aim[1] == p.y + cfg.eye_up && V.aim[2] == p.z, buf);
    }

    /* ---- 2. the authority ray is identical in both views ------------------ */
    {
        ms_view_pose_t p = pose_open;
        p.yaw = 6554; p.pitch = 3277;      /* 0.1 turn right, 0.05 turn up */
        ms_view_reset(&V, &cfg);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_fix d1[3], d3[3];
        ms_cam_ray_centre(&V.cam, d1);
        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_cam_ray_centre(&V.cam, d3);
        snprintf(buf, sizeof buf, "1P (%d %d %d) 3P (%d %d %d)", (int)d1[0], (int)d1[1], (int)d1[2],
                 (int)d3[0], (int)d3[1], (int)d3[2]);
        check("1P and 3P aim along a bit-identical ray with a turned, pitched pose",
              d1[0] == d3[0] && d1[1] == d3[1] && d1[2] == d3[2], buf);
    }

    /* ---- 3. a shot resolves identically in both views --------------------- */
    {
        ms_view_pose_t p = pose_open;
        ms_r3d_sprite_t spr;
        memset(&spr, 0, sizeof spr);
        spr.x = MS_FIX(64); spr.y = MS_FIX(24); spr.z = MS_FIX(160); spr.size = MS_FIX(20);
        spr.tex = 4;

        ms_view_reset(&V, &cfg);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_view_hit_t h1, h3, ha1, ha3;
        ms_view_shot(&V, &w, &spr, 1, &ha1);

        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_view_shot(&V, &w, &spr, 1, &ha3);
        snprintf(buf, sizeof buf, "1P kind %d actor %d dist %.0f | 3P kind %d actor %d dist %.0f",
                 ha1.kind, ha1.actor, (double)ha1.dist / 65536.0,
                 ha3.kind, ha3.actor, (double)ha3.dist / 65536.0);
        check("a shot on an actor hits the same actor, at the same distance, from 1P and 3P",
              ha1.kind == MS_VIEW_ACTOR && ha1.actor == 0 && hit_eq(&ha1, &ha3) &&
              near_px(ha1.dist, MS_FIX(40), 1), buf);

        /* a wall at z = 23*8 = 184 px, 64 px ahead of z 120 */
        ms_view_hit_t hw1, hw3;
        ms_view_shot(&V, &w, NULL, 0, &hw3);
        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_view_shot(&V, &w, NULL, 0, &hw1);
        snprintf(buf, sizeof buf, "1P kind %d dist %.2f y %.0f | 3P kind %d dist %.2f y %.0f",
                 hw1.kind, (double)hw1.dist / 65536.0, (double)hw1.y / 65536.0,
                 hw3.kind, (double)hw3.dist / 65536.0, (double)hw3.y / 65536.0);
        check("a shot at the end wall hits the wall 64 px ahead, same hit from both views",
              hw1.kind == MS_VIEW_WALL && hit_eq(&hw1, &hw3) && near_px(hw1.dist, MS_FIX(64), 1) &&
              near_px(hw1.y, MS_FIX(24), 0), buf);
    }

    /* ---- 4. the switch is a byte: the toggle frame does steady-frame work -- */
    {
        ms_view_pose_t p = pose_open;
        ms_r3d_cfg_t rc;
        memset(&rc, 0, sizeof rc);
        rc.max_items = 64; rc.max_px = 400000; rc.fade = 1;
        ms_view_reset(&V, &cfg);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_r3d_stat_reset(&R);
        ms_r3d_frame(&R, &V.cam, &rc, NULL, 0, fb, col(1, 2, 3), NULL);
        const ms_r3d_stat_t s1 = R.st;

        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        ms_r3d_stat_reset(&R);
        ms_r3d_frame(&R, &V.cam, &rc, NULL, 0, fb, col(1, 2, 3), NULL);
        const ms_r3d_stat_t sw = R.st;       /* the frame the switch happens on */

        ms_r3d_stat_reset(&R);
        ms_r3d_frame(&R, &V.cam, &rc, NULL, 0, fb, col(1, 2, 3), NULL);
        const ms_r3d_stat_t st2 = R.st;      /* the next steady 3P frame */

        snprintf(buf, sizeof buf, "1P fill %u cols %u | switch-frame fill %u cols %u | steady 3P fill %u cols %u",
                 s1.fill, s1.cols, sw.fill, sw.cols, st2.fill, st2.cols);
        check("the toggle frame does exactly the renderer work of the steady frame after it",
              sw.fill == st2.fill && sw.cols == st2.cols && sw.planes == st2.planes && sw.sky == st2.sky, buf);
        check("1P and 3P are both real frames (the switch changed the picture, not a blank)",
              s1.fill > 0 && sw.fill > 0 && (s1.fill != sw.fill || s1.cols != sw.cols), buf);
    }

    /* ---- 5. pull-in -------------------------------------------------------- */
    {
        ms_view_pose_t p = pose_open;
        p.z = MS_FIX(40);                       /* 48 px behind is the z=0 wall */
        ms_view_reset(&V, &cfg);
        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &p, &w);
        const ms_fix eye_z = V.cam.z;
        snprintf(buf, sizeof buf, "pulled %d orbit %.2f px (full 48, min 8), eye z %.2f px",
                 V.pulled, (double)V.orbit / 65536.0, (double)eye_z / 65536.0);
        check("3P pulls in when a wall is behind the player, and the eye lands in a free cell",
              V.pulled == 1 && V.orbit >= cfg.pull_min && V.orbit < cfg.orbit &&
              eye_z >= MS_FIX(8) && eye_z <= MS_FIX(9), buf);

        ms_view_reset(&V, &cfg);
        ms_view_toggle(&V);
        ms_view_cam(&V, &cfg, &pose_open, &w);
        snprintf(buf, sizeof buf, "pulled %d orbit %.1f px", V.pulled, (double)V.orbit / 65536.0);
        check("with nothing behind the player the orbit is the full one",
              V.pulled == 0 && V.orbit == cfg.orbit, buf);
    }

    /* ---- 6. ADS narrows the lens, the aim is unchanged --------------------- */
    {
        ms_view_pose_t p = pose_open;
        ms_view_reset(&V, &cfg);
        ms_view_cam(&V, &cfg, &p, &w);
        const ms_fix hip_proj = V.cam.proj;
        ms_fix dhip[3], dads[3];
        ms_cam_ray_centre(&V.cam, dhip);

        ms_view_ads(&V, 1);
        ms_view_cam(&V, &cfg, &p, &w);
        const ms_fix ads_proj = V.cam.proj;
        ms_cam_ray_centre(&V.cam, dads);
        snprintf(buf, sizeof buf, "hip proj %.1f px fov %u -> ads proj %.1f px fov %u",
                 (double)hip_proj / 65536.0, V.cam.fov, (double)ads_proj / 65536.0, V.cam.fov);
        check("ADS narrows the lens: proj grows and the fov is ads_fov",
              ads_proj > hip_proj && V.cam.fov == cfg.ads_fov && V.ads == 1, buf);
        check("ADS does not move the authority ray",
              dhip[0] == dads[0] && dhip[1] == dads[1] && dhip[2] == dads[2], buf);
        ms_view_ads(&V, 0);
        ms_view_cam(&V, &cfg, &p, &w);
        check("releasing ADS restores the hip lens", V.cam.proj == hip_proj && V.cam.fov == cfg.fov, buf);
    }

    /* ---- 7. floor, ceiling, over-the-head, behind-a-wall ------------------- */
    {
        ms_view_pose_t p = pose_open;
        ms_view_reset(&V, &cfg);
        ms_view_hit_t h;

        p.pitch = 57344;                        /* -0.125 turn: 45 deg down */
        ms_view_cam(&V, &cfg, &p, &w);
        ms_view_shot(&V, &w, NULL, 0, &h);
        snprintf(buf, sizeof buf, "kind %d dist %.1f px y %.2f px", h.kind, (double)h.dist / 65536.0,
                 (double)h.y / 65536.0);
        check("aiming down hits the floor plane at y = 0",
              h.kind == MS_VIEW_FLOOR && near_px(h.dist, MS_FIX(34), 1) && h.y > -65536 && h.y < 65536, buf);

        p.pitch = 8192;                         /* +0.125 turn: 45 deg up */
        ms_view_cam(&V, &cfg, &p, &w);
        ms_view_shot(&V, &w, NULL, 0, &h);
        snprintf(buf, sizeof buf, "kind %d dist %.1f px y %.2f px", h.kind, (double)h.dist / 65536.0,
                 (double)h.y / 65536.0);
        check("aiming up hits the ceiling plane at y = wall_h",
              h.kind == MS_VIEW_CEIL && near_px(h.dist, MS_FIX(45), 1) &&
              h.y > MS_FIX(55) && h.y <= MS_FIX(56), buf);

        ms_r3d_sprite_t spr;
        memset(&spr, 0, sizeof spr);
        spr.x = MS_FIX(64); spr.y = MS_FIX(24); spr.z = MS_FIX(160); spr.size = MS_FIX(20);
        ms_view_hit_t h_up, h_far;
        ms_view_shot(&V, &w, &spr, 1, &h_up);       /* the sprite is at chest height, we look up */
        snprintf(buf, sizeof buf, "look-up shot kind %d actor %d", h_up.kind, h_up.actor);
        check("a look-up shot over the actor's head does not hit the actor",
              h_up.kind != MS_VIEW_ACTOR, buf);

        ms_view_reset(&V, &cfg);
        ms_view_cam(&V, &cfg, &pose_open, &w);
        spr.z = MS_FIX(200);                        /* beyond the z = 23 wall */
        ms_view_shot(&V, &w, &spr, 1, &h_far);
        snprintf(buf, sizeof buf, "kind %d actor %d dist %.1f px", h_far.kind, h_far.actor,
                 (double)h_far.dist / 65536.0);
        check("an actor behind the end wall is not hit: the wall stops the shot",
              h_far.kind == MS_VIEW_WALL && h_far.actor == -1 && near_px(h_far.dist, MS_FIX(64), 1), buf);

        ms_view_hit_t h_miss;
        int rc = ms_view_shot(&V, NULL, NULL, 0, &h_miss);
        check("in the open with nothing to hit the shot misses (returns 0)",
              rc == 0 && h_miss.kind == MS_VIEW_MISS && h_miss.actor == -1, "kind MISS");
    }

    /* ---- 8. the viewmodel -------------------------------------------------- */
    {
        static uint8_t px[4 * 4], fpx[2 * 2];
        static uint16_t wp[256], fp[256];
        const uint16_t BK = col(1, 2, 3), C1 = col(31, 0, 0), C2 = col(0, 31, 0);
        ms_weapon_art_t art;
        ms_weapon_state_t s;
        memset(&art, 0, sizeof art);
        memset(&s, 0, sizeof s);
        for (int i = 0; i < 16; i++) px[i] = 1;
        px[0] = 0;                                   /* one transparent pixel */
        for (int i = 0; i < 4; i++) fpx[i] = 1;
        for (int i = 0; i < 256; i++) { wp[i] = C1; fp[i] = C2; }
        art.x = 10; art.y = 10; art.w = 4; art.h = 4; art.px = px; art.pal = wp;
        art.muzzle_x = 2; art.muzzle_y = 2; art.fw = 2; art.fh = 2; art.fpx = fpx; art.fpal = fp;

        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        snprintf(buf, sizeof buf, "(10,10) %04x (13,13) %04x (14,10) %04x (10,14) %04x",
                 fb[10 * W + 10], fb[13 * W + 13], fb[14 * W + 10], fb[10 * W + 14]);
        check("at rest the weapon draws its box: transparent pixel left alone, outside untouched",
              fb[10 * W + 10] == BK && fb[11 * W + 11] == C1 && fb[13 * W + 13] == C1 &&
              fb[14 * W + 10] == BK && fb[10 * W + 14] == BK, buf);

        s.sway_x = 3; s.sway_y = -2;
        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        snprintf(buf, sizeof buf, "swayed box (14,8) %04x rest (10,10) %04x",
                 fb[8 * W + 14], fb[10 * W + 10]);
        check("sway moves the weapon by the sway offset",
              fb[8 * W + 14] == C1 && fb[10 * W + 10] == BK, buf);

        memset(&s, 0, sizeof s);
        s.recoil = 4;
        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        check("recoil lifts the weapon by `recoil` px", fb[6 * W + 11] == C1 && fb[10 * W + 11] == BK,
              "box at y 6, backdrop at 10");

        memset(&s, 0, sizeof s);
        ms_weapon_fire(&s, 4);
        snprintf(buf, sizeof buf, "flash %u recoil %d", s.flash, s.recoil);
        check("firing sets the muzzle flash and the recoil kick",
              s.flash == MS_WEAPON_FLASH_FRAMES && s.recoil == 4 &&
              MS_WEAPON_FLASH_FRAMES == 2, buf);
        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        snprintf(buf, sizeof buf, "flash pixel (11,7) %04x weapon (11,6) %04x", fb[7 * W + 11], fb[6 * W + 11]);
        check("a fired weapon draws its flash at the muzzle (over the recoiled weapon)",
              fb[7 * W + 11] == C2 && fb[6 * W + 11] == C1, buf);

        ms_weapon_tick(&s);
        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        snprintf(buf, sizeof buf, "after one tick flash %u recoil %d flash pixel (11,8) %04x",
                 s.flash, s.recoil, fb[8 * W + 11]);
        check("tick decays sway/recoil by 3/4 and burns one flash frame",
              s.flash == 1 && s.recoil == 3 && fb[8 * W + 11] == C2, buf);

        ms_weapon_tick(&s);
        for (int i = 0; i < W * H; i++) fb[i] = BK;
        ms_weapon_draw(fb, W, H, &art, &s);
        {
            int c2 = 0;
            for (int i = 0; i < W * H; i++) if (fb[i] == C2) c2++;
            snprintf(buf, sizeof buf, "after two ticks flash %u recoil %d, flash-coloured px %d, weapon (11,8) %04x",
                     s.flash, s.recoil, c2, fb[8 * W + 11]);
            check("after MS_WEAPON_FLASH_FRAMES ticks the flash is gone",
                  s.flash == 0 && c2 == 0 && s.recoil == 2 && fb[8 * W + 11] == C1, buf);
        }

        memset(&s, 0, sizeof s);
        ms_weapon_sway(&s, 1000 << 16, -(1000 << 16));
        snprintf(buf, sizeof buf, "sway_x %d sway_y %d", s.sway_x, s.sway_y);
        check("sway lags opposite the look and clamps at +/- MS_WEAPON_SWAY_MAX",
              s.sway_x == -MS_WEAPON_SWAY_MAX && s.sway_y == MS_WEAPON_SWAY_MAX, buf);

        /* no depth test: the weapon is over a pre-filled frame */
        for (int i = 0; i < W * H; i++) fb[i] = col(9, 9, 9);
        memset(&s, 0, sizeof s);
        ms_weapon_draw(fb, W, H, &art, &s);
        check("the weapon is drawn over the world with no depth test", fb[11 * W + 11] == C1,
              "wall colour 1 px under the muzzle replaced");
    }

    /* ---- 9. the weapon is clipped at the screen edge, never past it -------- */
    {
        static uint16_t guard[W * H + 128];
        static uint8_t px[4 * 4];
        static uint16_t wp[256];
        ms_weapon_art_t art;
        ms_weapon_state_t s;
        for (int i = 0; i < 16; i++) px[i] = 1;
        for (int i = 0; i < 256; i++) wp[i] = col(31, 0, 0);
        memset(&art, 0, sizeof art);
        memset(&s, 0, sizeof s);
        art.x = -2; art.y = H - 2; art.w = 4; art.h = 4; art.px = px; art.pal = wp;
        memset(guard, 0, sizeof guard);
        uint16_t *fb2 = guard + 64;
        ms_weapon_draw(fb2, W, H, &art, &s);
        int canary_ok = 1;
        for (int i = 0; i < 64; i++) if (guard[i] != 0) canary_ok = 0;
        for (int i = 64 + W * H; i < W * H + 128; i++) if (guard[i] != 0) canary_ok = 0;
        snprintf(buf, sizeof buf, "canary %s, (0,%d) %04x, (1,%d) %04x", canary_ok ? "clean" : "DIRTY",
                 H - 2, fb2[(H - 2) * W + 0], H - 1, fb2[(H - 1) * W + 1]);
        check("a weapon half off the corner draws the visible part and writes nothing past the frame",
              canary_ok && fb2[(H - 2) * W + 0] == col(31, 0, 0) && fb2[(H - 1) * W + 1] == col(31, 0, 0), buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    printf("%d checks\n", passes + fails);
    return fails ? 1 : 0;
}
