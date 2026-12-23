/* SPDX-License-Identifier: Apache-2.0
 * r3d_shot.c — render the 3D layer, measure it, and write frames to look at.
 *
 *   r3d_shot out_prefix
 *
 * Produces <prefix>-corridor.ppm, <prefix>-look.ppm, <prefix>-arena.ppm and a
 * table on stdout. The images exist because a renderer that is "correct" by
 * counters and wrong by picture is the normal failure mode of a renderer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mosaic/ms_r3d.h"

#define DIM 24
#define NTEX 8
#define NSPR 10
#define FOG  0x4A69   /* slate horizon; the backdrop IS the fog colour */

static uint8_t tex[NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t pal[256];
static ms_r3d_world_t w;
static ms_r3d_t R;
static uint16_t fb[MS_R3D_W * MS_R3D_H];

static void make_palette(void)
{
    pal[0] = 0;
    for (int i = 1; i < 256; i++) {
        /* a warm stone ramp: enough range to see texture detail through fog */
        const unsigned v = 40 + (unsigned)(i * 150) / 255u;
        pal[i] = (uint16_t)(((v * 31 / 255) << 11) | (((v * 60 / 255) & 63) << 5) |
                            ((v * 20 / 255) & 31));
    }
    /* index 1 is the figure's dark outline, kept distinct from transparent 0 */
    pal[1] = 0x18C3;
}

static void make_tex(int id, int kind)
{
    uint8_t *t = tex + (size_t)id * MS_R3D_TEXDIM * MS_R3D_TEXDIM;
    for (int y = 0; y < MS_R3D_TEXDIM; y++) {
        for (int x = 0; x < MS_R3D_TEXDIM; x++) {
            unsigned v;
            switch (kind) {
            case 0:  /* brick, 32x16 courses with a mortar line */
                v = ((y % 16) < 2 || ((x + ((y / 16) & 1) * 16) % 32) < 2) ? 60 : 150 + (y & 31);
                break;
            case 1:  /* panel: a bevel and a bolt */
                v = (x < 2 || y < 2 || x > 61 || y > 61) ? 70
                  : ((x - 30) * (x - 30) + (y - 30) * (y - 30) < 12 ? 220 : 120 + ((x ^ y) & 15));
                break;
            case 2:  /* floor: a checker of 8 px tiles */
                v = (((x / 8) + (y / 8)) & 1) ? 105 : 85;
                break;
            case 4:  /* a crude figure, so a billboard can be judged as one */
                v = 0;
                if (y >= 10 && y < 22 && x >= 12 && x < 20) v = 210;           /* torso */
                if (y >= 5 && y < 10 && x >= 13 && x < 19) v = 240;            /* head  */
                if (y >= 22 && y < 30 && (x == 13 || x == 14 || x == 17 || x == 18)) v = 170;
                if (y >= 12 && y < 16 && (x == 10 || x == 11 || x == 20 || x == 21)) v = 190;
                break;
            default: /* ceiling: a plain grid */
                v = ((x % 16) < 1 || (y % 16) < 1) ? 70 : 96;
                break;
            }
            t[y * MS_R3D_TEXDIM + x] = (uint8_t)(v & 0xFF);
        }
    }
}

static void build_room(int sparse)
{
    memset(&w, 0, sizeof w);
    w.w = DIM; w.h = DIM;
    w.n_wall = 4;
    w.floor_id = 2; w.ceil_id = 3;
    w.wall_h = MS_FIX(48);          /* three cells tall */
    w.eye_h = MS_FIX(26);
    w.n_tex = NTEX; w.tex = tex; w.pal = pal;
    for (int z = 0; z < DIM; z++)
        for (int x = 0; x < DIM; x++) {
            const int edge = (x == 0 || z == 0 || x == DIM - 1 || z == DIM - 1);
            int pillar = 0;
            if (!sparse)
                pillar = (x % 6 == 3 && z % 6 == 3 && x > 1 && z > 1 && x < DIM - 2 && z < DIM - 2);
            if (edge) w.cell[z * DIM + x] = 1;
            else if (pillar) w.cell[z * DIM + x] = 2;
        }
    ms_r3d_init(&R, &w);
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", MS_R3D_W, MS_R3D_H);
    for (int i = 0; i < MS_R3D_W * MS_R3D_H; i++) {
        const uint16_t c = fb[i];
        const uint8_t px[3] = { (uint8_t)(((c >> 11) & 31) * 255 / 31),
                                (uint8_t)(((c >> 5) & 63) * 255 / 63),
                                (uint8_t)((c & 31) * 255 / 31) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void run(const char *label, const char *path, ms_r3d_sprite_t *spr, int nspr,
                ms_fix px, ms_fix pz, uint16_t yaw, uint16_t pitch, uint16_t items,
                ms_fix wall_h_note)
{
    (void)wall_h_note;
    ms_r3d_cfg_t cfg = { items, 400000u, MS_CULL_FADE, MS_FIX(400) };
    ms_cam_t cam;
    ms_cam_init(&cam, MS_R3D_W / 2, MS_R3D_H / 2, 16384);
    ms_cam_look(&cam, px, w.eye_h, pz, yaw, pitch);
    ms_cull_res_t cu, first;
    memset(&first, 0, sizeof first);
    const double t0 = now_ms();
    const int N = 60;
    for (int i = 0; i < N; i++) {
        ms_r3d_stat_reset(&R);            /* per frame, so the counters are one frame */
        ms_r3d_frame(&R, &cam, &cfg, spr, nspr, fb, FOG, &cu);
        if (i == 0) first = cu;
    }
    const double t1 = now_ms();
    ms_fix drawnmax = 0;
    for (int i = 0; i < MS_R3D_W; i++) if (R.depth[i] != 0x7FFFFFFF && R.depth[i] > drawnmax) drawnmax = R.depth[i];
    if (getenv("R3D_DEBUG"))
        fprintf(stderr, "  %s: deepest drawn wall %.0f px\n", label, (double)drawnmax / 65536.0);
    if (getenv("R3D_DEBUG"))
        fprintf(stderr, "  %s: frame0 far %.0f n %u lim %u | last far %.0f n %u lim %u px %u\n",
                label, (double)first.far / 65536.0, first.n, first.limited,
                (double)cu.far / 65536.0, cu.n, cu.limited, cu.px);
    write_ppm(path);
    printf("| %-9s | %6.0f | %5.2f | %3u | %4u | %5u | %5u | %4u |\n",
           label, (double)cu.far / 65536.0, (t1 - t0) / N, cu.n, R.st.cols,
           R.st.planes, R.st.sprite_px, ms_r3d_overdraw(&R));
}

int main(int argc, char **argv)
{
    const char *pre = argc > 1 ? argv[1] : "/tmp/r3d";
    char p1[256], p2[256], p3[256];
    snprintf(p1, sizeof p1, "%s-corridor.ppm", pre);
    snprintf(p2, sizeof p2, "%s-look.ppm", pre);
    snprintf(p3, sizeof p3, "%s-arena.ppm", pre);

    make_palette();
    make_tex(0, 0); make_tex(1, 0); make_tex(2, 2); make_tex(3, 3);
    make_tex(4, 4); make_tex(5, 4); make_tex(6, 0); make_tex(7, 1);

    printf("| scene     | far px | ms/f | obj | cols | floor | spr px | fill%% |\n");
    printf("|-----------|--------|------|-----|------|-------|--------|-------|\n");

    /* corridor: a pillared hall, eight billboards receding */
    build_room(0);
    ms_r3d_sprite_t spr[NSPR];
    for (int i = 0; i < NSPR; i++) {
        spr[i].x = MS_FIX(24) + (i % 3) * MS_FIX(40);
        spr[i].y = MS_FIX(24);
        spr[i].z = MS_FIX(36) + i * MS_FIX(15);
        spr[i].size = MS_FIX(20);
        spr[i].tex = 4 + (uint8_t)(i & 1);
    }
    run("corridor", p1, spr, NSPR, MS_FIX(28), MS_FIX(12), 0, 0, 96, 0);


    /* arena: sparse, four walls far away and the same billboards. The far plane
     * should push out on its own, because the frame is not full yet. */
    build_room(1);
    for (int i = 0; i < NSPR; i++) {
        spr[i].x = MS_FIX(20) + (i % 4) * MS_FIX(36);
        spr[i].y = MS_FIX(24);
        spr[i].z = MS_FIX(40) + (i / 4) * MS_FIX(60);
        spr[i].size = MS_FIX(18);
        spr[i].tex = 4 + (uint8_t)(i & 1);
    }
    run("arena", p3, spr, NSPR, MS_FIX(96), MS_FIX(40), 0, 0, 96, 0);
    run("pitched", p2, spr, NSPR, MS_FIX(96), MS_FIX(40), 3000, 4500, 96, 0);

    printf("\ncopy of the corridor frame's cull result is in the table above; "
           "images: %s\n", p1);
    return 0;
}
