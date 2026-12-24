/* SPDX-License-Identifier: Apache-2.0 */
/* shoot_gate_demo — the shooter gate picture (PLAT-009 / PLAT-010 / PLAT-011).
 *
 * 240 frames at 320x240, 60 fps, in a corridor the r3d renderer draws:
 *   f 0..59    first person, hip
 *   f 60..119  third person (ms_view_toggle; own soldier as a billboard)
 *   f 120..179 first person, hip
 *   f 180..239 first person, ADS (narrower lens)
 * Eight hostiles stand down the hall (bobbing, some behind pillars), the
 * player walks the corridor and weaves the aim (so the weapon sways), and five
 * shots are fired: recoil kick + muzzle flash, with the hit resolved through
 * ms_view_shot.
 *
 *   shoot_gate_demo <outdir> [frames]
 *
 * Prints per-view fill (the r3d counters + weapon pixels) and host wall time
 * (advisory: the sandbox, not the P4). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mosaic/ms_view.h"

#define W MS_R3D_W
#define H MS_R3D_H
#define GW 16
#define GH 64
#define NTEX 8
#define NENE 8

static uint8_t  tex[NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t pal[256];
static ms_r3d_world_t w;
static ms_r3d_t R;
static uint16_t fb[W * H];
static const uint16_t fogc = 0x0841;

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const uint16_t c = fb[i];
        const uint8_t p[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* the corridor: stone walls, a tiled floor, ceiling beams, and blocks to walk
 * around (camera pull-in has something to pull in against) */
static void build_world(void)
{
    for (int i = 0; i < 256; i++) {
        const int r = (i * 5) & 31, g = (i * 3) & 63, b = (i * 7 + 6) & 31;
        pal[i] = col(r, g, b);
    }
    pal[1] = col(9, 11, 18); pal[2] = col(18, 21, 32); pal[3] = col(27, 30, 42); pal[4] = col(12, 15, 24);
    pal[5] = col(22, 18, 12); pal[6] = col(30, 14, 10); pal[7] = col(31, 26, 20); pal[8] = col(14, 26, 18);
    for (int id = 0; id < NTEX; id++) {
        uint8_t *t = tex + (size_t)id * MS_R3D_TEXDIM * MS_R3D_TEXDIM;
        for (int y = 0; y < MS_R3D_TEXDIM; y++)
            for (int x = 0; x < MS_R3D_TEXDIM; x++) {
                uint8_t v;
                if (id == 0) v = (uint8_t)(((x / 8 + y / 8) & 1) ? 1 : 4);           /* floor */
                else if (id == 1) v = (uint8_t)((y % 16 < 2) ? 3 : 2);               /* ceiling */
                else if (id <= 3) v = (uint8_t)((((y / 8) & 1) ? 5 : 4) + ((x + y) % 5 == 0 ? 1 : 0)); /* walls */
                else {
                    /* figures: a 64x64 card, index 0 transparent */
                    const int cx = x - 32, cy = y - 32;
                    v = 0;
                    if (cy >= -26 && cy <= 30 && cx >= -8 && cx <= 8) v = 6;         /* body */
                    if (cy >= -32 && cy < -22 && cx >= -5 && cx <= 5) v = 7;         /* head */
                    if (cy >= -10 && cy <= 4 && (cx <= -6 || cx >= 6) && cx >= -16 && cx <= 16) v = 8; /* arms */
                }
                t[y * MS_R3D_TEXDIM + x] = v;
            }
    }
    memset(&w, 0, sizeof w);
    w.w = GW; w.h = GH;
    w.n_wall = 4;
    w.floor_id = 0; w.ceil_id = 1;
    w.wall_h = MS_FIX(56); w.eye_h = MS_FIX(24);
    w.n_tex = NTEX; w.tex = tex; w.pal = pal; w.n_pal = 1;
    for (int z = 0; z < GH; z++)
        for (int x = 0; x < GW; x++) {
            if (x == 0 || x == GW - 1) w.cell[z * GW + x] = 1;
            else if (z == GH - 1 || z == 0) w.cell[z * GW + x] = 1;
        }
    for (int z = 24; z <= 25; z++) for (int x = 12; x <= 13; x++) w.cell[z * GW + x] = 1;
    for (int z = 36; z <= 37; z++) for (int x = 2; x <= 3; x++) w.cell[z * GW + x] = 1;
    for (int z = 48; z <= 49; z++) for (int x = 11; x <= 12; x++) w.cell[z * GW + x] = 1;
    ms_r3d_init(&R, &w);
}

/* ---- the viewmodel art ----------------------------------------------------- */
static uint8_t  wpx[64 * 36], fpx[24 * 24];
static uint16_t wpal[256], fpal[256], spal[256];
static ms_weapon_art_t wart;

static void build_weapon(void)
{
    memset(wpx, 0, sizeof wpx);
    for (int y = 0; y < 36; y++)
        for (int x = 0; x < 64; x++) {
            uint8_t v = 0;
            if (y >= 4 && y <= 8 && x >= 2 && x <= 62) v = 1;                 /* barrel */
            if (y >= 10 && y <= 24 && x >= 10 && x <= 54) v = 2;              /* receiver */
            if (y >= 24 && y <= 34 && x >= 22 && x <= 30) v = 3;              /* magazine */
            if (y >= 10 && y <= 20 && x >= 0 && x <= 12) v = 4;               /* stock */
            if (y >= 0 && y <= 4 && x >= 30 && x <= 34) v = 5;                /* sight */
            if (y >= 24 && y <= 34 && x >= 36 && x <= 52) v = 6;              /* foregrip / hand */
            if (y >= 12 && y <= 16 && x >= 10 && x <= 54 && (x % 8) == 0) v = 5; /* rivets */
            if (v) wpx[y * 64 + x] = v;
        }
    memset(fpx, 0, sizeof fpx);
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 24; x++) {
            const int dx = x - 12, dy = y - 12;
            const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            uint8_t v = 0;
            if (ax + ay <= 6) v = 1;
            else if (ax + ay <= 11 && (ax <= 2 || ay <= 2)) v = 2;
            if (v) fpx[y * 24 + x] = v;
        }
    memset(wpal, 0, sizeof wpal); memset(fpal, 0, sizeof fpal); memset(spal, 0, sizeof spal);
    wpal[1] = col(10, 10, 12); wpal[2] = col(15, 15, 19); wpal[3] = col(8, 8, 10);
    wpal[4] = col(19, 13, 7);  wpal[5] = col(6, 6, 8);    wpal[6] = col(25, 19, 13);
    fpal[1] = col(31, 31, 22); fpal[2] = col(31, 22, 8);
    memset(&wart, 0, sizeof wart);
    wart.x = 320 - 64 - 14; wart.y = 240 - 36 - 4;
    wart.w = 64; wart.h = 36; wart.px = wpx; wart.pal = wpal;
    wart.muzzle_x = 62; wart.muzzle_y = 6;
    wart.fw = 24; wart.fh = 24; wart.fpx = fpx; wart.fpal = fpal;
}

static int count_solid(const uint8_t *px, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++) if (px[i]) c++;
    return c;
}

typedef struct { int n; double fill, cols, planes, spr; double ms; } cls_t;
static void acc(cls_t *c, const ms_r3d_stat_t *s, double ms)
{
    c->n++; c->fill += s->fill; c->cols += s->cols; c->planes += s->planes;
    c->spr += s->sprite_px; c->ms += ms;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "shframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 240;
    char path[512];

    build_world();
    build_weapon();

    ms_view_cfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.orbit = MS_FIX(48); cfg.shoulder = MS_FIX(8); cfg.eye_up = MS_FIX(24);
    cfg.fov = 16384; cfg.ads_fov = 8192; cfg.pull_min = MS_FIX(8);
    ms_view_t V;
    ms_view_reset(&V, &cfg);
    ms_weapon_state_t ws;
    memset(&ws, 0, sizeof ws);

    ms_r3d_cfg_t rc;
    memset(&rc, 0, sizeof rc);
    rc.max_items = 32; rc.max_px = 400000; rc.fade = 1;

    static const ms_fix ene_x[NENE] = { 64, 64, 60, 68, 64, 60, 68, 64 };
    static const ms_fix ene_z[NENE] = { 110, 140, 176, 212, 250, 292, 336, 380 };
    static const ms_fix ene_s[NENE] = { 28, 26, 26, 24, 24, 22, 22, 20 };

    const int weapon_px = count_solid(wpx, 64 * 36);
    const int flash_px = count_solid(fpx, 24 * 24);
    uint16_t prev_yaw = 0, prev_pitch = 0;
    cls_t c1p = {0}, c3p = {0}, cads = {0};
    int shots = 0, hits = 0, actor_hits = 0, pulls = 0;
    double t0 = now_ms();

    for (int f = 0; f < nframes; f++) {
        const double tf = now_ms();
        const int want_third = (f >= 10 && f < 70);
        const int want_ads = (f >= 180);
        if ((int)V.third != want_third) ms_view_toggle(&V);
        if ((int)V.ads != want_ads) ms_view_ads(&V, want_ads);

        ms_view_pose_t p;
        memset(&p, 0, sizeof p);
        p.y = 0;
        p.z = MS_FIX(16) + (ms_fix)((int64_t)f * 65536);            /* 1 px/frame; 16 px from the rear wall */
        {
            const ms_fix sw = ms_sin((ms_fix)(((int64_t)(f % 120) << 16) / 120));  /* Q15 */
            p.x = MS_FIX(64) + ((ms_fix)((int64_t)sw * (6 << 16)) >> 15);
            p.yaw = (uint16_t)((int)V.third ? 1280 : 983);                        /* weave, turns q16 */
            p.yaw = (uint16_t)(((int64_t)sw * p.yaw) >> 15);
            const ms_fix sw2 = ms_sin((ms_fix)(((int64_t)((f % 90) << 16)) / 90));
            p.pitch = (uint16_t)(((int64_t)sw2 * 200) >> 15);       /* near-level: the reticle walks the hall */
        }
        p.ads = (uint8_t)want_ads;
        ms_view_cam(&V, &cfg, &p, &w);
        if (V.pulled) pulls++;

        /* sway from the aim's own motion this frame, in screen px (1280 px / turn) */
        {
            const int32_t dyaw = (int16_t)(uint16_t)(p.yaw - prev_yaw);
            const int32_t dpit = (int16_t)(uint16_t)(p.pitch - prev_pitch);
            ms_weapon_sway(&ws, dyaw * 1280, dpit * 1280);
            prev_yaw = p.yaw; prev_pitch = p.pitch;
        }
        ms_weapon_tick(&ws);

        /* enemy billboards: bob and drift toward the player a touch */
        ms_r3d_sprite_t sr[NENE + 1];
        int ns = 0;
        for (int i = 0; i < NENE; i++) {
            ms_r3d_sprite_t *s = &sr[ns++];
            memset(s, 0, sizeof *s);
            const ms_fix bob = ms_sin((ms_fix)(((int64_t)((f * 2 + i * 17) % 90) << 16) / 90)) >> 6;
            s->x = MS_FIX(ene_x[i]);
            s->y = MS_FIX(16) + bob;
            s->z = MS_FIX(ene_z[i]);
            s->size = (ms_fix)(ene_s[i] << 16);
            s->tex = (uint8_t)(4 + (i & 3));
            s->shadow = 16;
        }
        if (V.third) {
            /* the player's own soldier, seen from behind (CC-003) */
            ms_r3d_sprite_t *s = &sr[ns++];
            memset(s, 0, sizeof *s);
            s->x = p.x; s->y = MS_FIX(10); s->z = p.z + MS_FIX(6);
            s->size = MS_FIX(20);
            s->tex = 4; s->shadow = 16;
        }

        /* shots at fixed frames: resolve first, then kick the weapon */
        int fired = 0;
        if (f == 40 || f == 100 || f == 150 || f == 200 || f == 232) {
            ms_view_hit_t h;
            const int hit = ms_view_shot(&V, &w, sr, ns, &h);
            shots++;
            if (hit && h.kind == MS_VIEW_ACTOR) { hits++; actor_hits++; }
            else if (hit) hits++;
            ms_weapon_fire(&ws, 7);
            fired = 1;
            printf("  shot f=%d kind %d actor %d dist %.1f px\n", f, h.kind, h.actor, (double)h.dist / 65536.0);
        }

        ms_r3d_stat_reset(&R);
        ms_r3d_frame(&R, &V.cam, &rc, sr, ns, fb, fogc, NULL);
        ms_weapon_draw(fb, W, H, &wart, &ws);
        snprintf(path, sizeof path, "%s/f%04d.ppm", out, f);
        write_ppm(path);

        const double ms = now_ms() - tf;
        if (want_ads) acc(&cads, &R.st, ms);
        else if (want_third) acc(&c3p, &R.st, ms);
        else acc(&c1p, &R.st, ms);
        (void)fired;
    }
    const double total = now_ms() - t0;

    printf("shoot_gate_demo: %d frames, %dx%d, corridor %dx%d cells%s\n", nframes, W, H, GW, GH,
           " (r3d)");
    printf("  viewmodel: %d weapon px (+%d flash px while flashing); drawn last, no depth test\n",
           weapon_px, flash_px);
    printf("  shots %d, hits %d, actor hits %d | 3P frames with pull-in: %d\n", shots, hits, actor_hits, pulls);
    printf("  %-12s %5s %9s %8s %8s %9s %9s\n", "view", "n", "fill px/f", "cols/f", "planes/f", "sprites/f", "host ms/f");
    printf("  %-12s %5d %9.0f %8.0f %8.0f %9.0f %9.2f\n", "1P hip", c1p.n, c1p.n ? c1p.fill / c1p.n : 0,
           c1p.n ? c1p.cols / c1p.n : 0, c1p.n ? c1p.planes / c1p.n : 0, c1p.n ? c1p.spr / c1p.n : 0,
           c1p.n ? c1p.ms / c1p.n : 0);
    printf("  %-12s %5d %9.0f %8.0f %8.0f %9.0f %9.2f\n", "3P hip", c3p.n, c3p.n ? c3p.fill / c3p.n : 0,
           c3p.n ? c3p.cols / c3p.n : 0, c3p.n ? c3p.planes / c3p.n : 0, c3p.n ? c3p.spr / c3p.n : 0,
           c3p.n ? c3p.ms / c3p.n : 0);
    printf("  %-12s %5d %9.0f %8.0f %8.0f %9.0f %9.2f\n", "1P ADS", cads.n, cads.n ? cads.fill / cads.n : 0,
           cads.n ? cads.cols / cads.n : 0, cads.n ? cads.planes / cads.n : 0, cads.n ? cads.spr / cads.n : 0,
           cads.n ? cads.ms / cads.n : 0);
    printf("  host wall time, advisory only: %.3f ms/frame (%d frames in %.1f ms)\n",
           total / (double)nframes, nframes, total);
    return 0;
}
