/* SPDX-License-Identifier: Apache-2.0
 * r3d_fly.c — a camera walk through a corridor, in colour, with a palette bank.
 *
 *   r3d_fly out_dir [frames] [--mono]
 *
 * Eight palettes: cool stone walls, warm sand pillars, a teal floor, an indigo
 * ceiling, and figures in orange, cyan and magenta. The figure masks are ONE
 * 64x64 texture used three times through three palettes -- that is the argument
 * for a palette bank, and it costs 4 KiB of colour instead of 12 KiB of art.
 *
 * `--mono` renders the identical scene with every surface on palette 0, which is
 * the old single-ramp look. That is the control: same geometry, same textures,
 * same camera, one palette. The two runs write the same frames, so the difference
 * in the picture is the only thing that differs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(d, m) _mkdir(d)
#endif
#include "mosaic/ms_r3d.h"

#define GW      16                      /* grid, cells                      */
#define GH      96
#define CELLW   8
#define NSLOT   20
#define NTEX    8

static uint8_t  tex[NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static ms_mat_bank_t bank;
static ms_r3d_world_t w;
static ms_r3d_t R;
static uint16_t fb[MS_R3D_W * MS_R3D_H];
static uint16_t fog_col;

/* ---- palettes -------------------------------------------------------------- */
static void build_palettes(void)
{
    static uint16_t p[MS_MAT_N];
    memset(&bank, 0, sizeof bank);

    /* 0: stone. Cool and grey on purpose: a wall is scenery, not a subject. */
    memset(p, 0, sizeof p);
    ms_mat_ramp(p, 1, 20, ms_mat_rgb(24, 28, 38), ms_mat_rgb(124, 136, 156));
    ms_mat_bank_add(&bank, p);

    /* 1: sand. Successfully warm, or it is just dirt. Big hue step from stone. */
    memset(p, 0, sizeof p);
    ms_mat_ramp(p, 1, 20, ms_mat_rgb(48, 34, 22), ms_mat_rgb(206, 170, 118));
    ms_mat_bank_add(&bank, p);

    /* 2: floor. Dark teal, low value, so it holds the frame down and everything
     * standing on it reads against it. */
    memset(p, 0, sizeof p);
    ms_mat_ramp(p, 1, 16, ms_mat_rgb(10, 26, 30), ms_mat_rgb(64, 116, 102));
    ms_mat_bank_add(&bank, p);

    /* 3: ceiling. Indigo, darker than any wall, so the top of the frame closes. */
    memset(p, 0, sizeof p);
    ms_mat_ramp(p, 1, 12, ms_mat_rgb(10, 12, 28), ms_mat_rgb(44, 48, 92));
    ms_mat_bank_add(&bank, p);

    /* 4,5,6: the figures. Same four indices, three hues, all high chroma and all
     * far from every wall shade -- that distance is what stops them blending in. */
    memset(p, 0, sizeof p);
    ms_mat_rgb8(p, 1, 70, 50, 0);      ms_mat_rgb8(p, 2, 250, 200, 40);
    ms_mat_rgb8(p, 3, 255, 236, 170);  ms_mat_rgb8(p, 4, 240, 180, 30);
    ms_mat_bank_add(&bank, p);

    memset(p, 0, sizeof p);
    ms_mat_rgb8(p, 1, 8, 40, 52);      ms_mat_rgb8(p, 2, 64, 214, 224);
    ms_mat_rgb8(p, 3, 210, 252, 255);  ms_mat_rgb8(p, 4, 36, 160, 178);
    ms_mat_bank_add(&bank, p);

    memset(p, 0, sizeof p);
    ms_mat_rgb8(p, 1, 60, 10, 44);     ms_mat_rgb8(p, 2, 228, 72, 150);
    ms_mat_rgb8(p, 3, 255, 190, 222);  ms_mat_rgb8(p, 4, 168, 42, 108);
    ms_mat_bank_add(&bank, p);

    /* 7: accent. Reserved for things the player must see: doors, pickups,
     * the thing that is about to hurt them. */
    memset(p, 0, sizeof p);
    ms_mat_rgb8(p, 1, 40, 40, 52);     ms_mat_rgb8(p, 2, 248, 248, 255);
    ms_mat_rgb8(p, 3, 255, 255, 255);  ms_mat_rgb8(p, 4, 196, 196, 214);
    ms_mat_bank_add(&bank, p);

    fog_col = ms_mat_rgb(10, 22, 15);   /* dusty violet-blue horizon */
}

/* ---- textures: 8bpp indices, which palette they read through --------------- */
static void make_tex(int id, int kind)
{
    uint8_t *t = tex + (size_t)id * MS_R3D_TEXDIM * MS_R3D_TEXDIM;
    for (int y = 0; y < MS_R3D_TEXDIM; y++) {
        for (int x = 0; x < MS_R3D_TEXDIM; x++) {
            unsigned v = 0;
            switch (kind) {
            case 0:  /* brick: mortar lines, and courses offset every other row */
                v = ((y % 16) < 2 || ((x + ((y / 16) & 1) * 16) % 32) < 2)
                      ? 3 : (unsigned)(5 + ((y * 3 + x) & 7));
                break;
            case 1:  /* pillar: banded, with a dark edge to catch the silhouette */
                v = (x < 1 || x > 62) ? 3 : (unsigned)((((y / 8) & 1) ? 11 : 6));
                break;
            case 2:  /* floor: a checker with grout, strong value split */
                v = (x % 8 == 0 || y % 8 == 0) ? 4 : (unsigned)((((x / 8) + (y / 8)) & 1) ? 2 : 8);
                break;
            case 4:  /* the figure mask: 1 outline, 2 body, 3 head, 4 limbs */
                if (y >= 5 && y < 10 && x >= 13 && x < 19) v = 3;            /* head  */
                else if (y >= 10 && y < 24 && x >= 12 && x < 20) v = 2;      /* torso */
                else if (y >= 24 && y < 32 && (x == 13 || x == 14 ||
                                               x == 17 || x == 18)) v = 4;   /* legs  */
                else if (y >= 13 && y < 19 && (x == 10 || x == 11 ||
                                               x == 20 || x == 21)) v = 4;   /* arms  */
                break;
            default: /* ceiling: a plain coffered grid */
                v = ((x % 16) < 1 || (y % 16) < 1) ? 2 : 5;
                break;
            }
            t[y * MS_R3D_TEXDIM + x] = (uint8_t)v;
        }
    }
}

static void build_hall(void)
{
    memset(&w, 0, sizeof w);
    w.w = GW; w.h = GH;
    w.n_wall = 4;
    w.floor_id = 2; w.ceil_id = 3;
    w.wall_h = MS_FIX(56);
    w.eye_h = MS_FIX(24);
    w.n_tex = NTEX;
    w.tex = tex;
    w.pal = &bank.rgb[0][0];
    w.n_pal = bank.n;
    /* texture -> palette: two walls, two planes, three figure hues, accent */
    static const uint8_t tp[NTEX] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    memcpy(w.tex_pal, tp, sizeof tp);
    for (int z = 0; z < GH; z++) {
        for (int x = 0; x < GW; x++) {
            if (x == 2 || x == 13) w.cell[z * GW + x] = 1;
            else if (z == 1 || z == GH - 2) w.cell[z * GW + x] = 1;
            else if ((x == 5 || x == 10) && (z % 6) == 0) w.cell[z * GW + x] = 2;
        }
    }
    ms_r3d_init(&R, &w);
}

/* ---- actors ---------------------------------------------------------------- */
typedef struct {
    ms_fix x, z, speed, lane, phase;
    ms_fix x0;          /* the lane it walks in, px                         */
    uint8_t tex;        /* 4, 5 or 6 -- one mask, three palettes            */
    int    crowd;
} actor_t;

static actor_t act[NSLOT];

static void actors_init(void)
{
    static const int lane_px[5] = { 31, 36, 55, 67, 95 };
    memset(act, 0, sizeof act);
    for (int i = 0; i < NSLOT; i++) {
        act[i].x0 = MS_FIX(lane_px[i % 5]);
        act[i].x = act[i].x0;
        act[i].z = MS_FIX(60) + (ms_fix)(i / 5) * MS_FIX(38) + (ms_fix)(i % 5) * MS_FIX(9);
        act[i].speed = -MS_FIX(1) - (ms_fix)(i % 3) * (MS_FIX_ONE / 3);
        act[i].lane = MS_FIX(3) + (ms_fix)(i % 2);
        act[i].phase = (ms_fix)((i * 7919) & 65535);
        act[i].tex = (uint8_t)(4 + (i % 3));
        act[i].crowd = (i >= 8);
    }
}

static void actors_step(ms_fix cam_z, int frame)
{
    for (int i = 0; i < NSLOT; i++) {
        actor_t *a = &act[i];
        a->z += a->speed;
        a->phase = (uint16_t)(a->phase + 1400);
        const ms_fix sway = (ms_fix)(((int32_t)ms_sin((uint16_t)a->phase) * a->lane) >> 15);
        a->x = a->x0 + sway;
        if (a->x < MS_FIX(27)) a->x = MS_FIX(27);
        if (a->x > MS_FIX(101)) a->x = MS_FIX(101);
        /* recycle well in front of the lens, so nobody's face is the frame */
        if (a->z < cam_z + MS_FIX(56)) {
            a->z = cam_z + MS_FIX(280) + (ms_fix)((frame * 37 + i * 91) % 200);
        }
        if (a->crowd && frame > 260)
            a->z = cam_z + MS_FIX(96) + (ms_fix)((i * 13) % 40);
    }
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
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

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "fly";
    const int frames = argc > 2 ? atoi(argv[2]) : 300;
    int mono = 0;
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], "--mono")) mono = 1;
    mkdir(dir, 0777);

    build_palettes();
    if (mono) {
        /* the control: one warm stone ramp for the whole world, which is what a
         * single-palette renderer gives you and what "everything blends in" means */
        ms_mat_ramp(bank.rgb[0], 1, 32, ms_mat_rgb(14, 15, 16), ms_mat_rgb(60, 62, 44));
        fog_col = ms_mat_rgb(9, 10, 9);
    }
    make_tex(0, 0); make_tex(1, 1); make_tex(2, 2); make_tex(3, 3);
    make_tex(4, 4); make_tex(5, 4); make_tex(6, 4); make_tex(7, 1);
    build_hall();
    /* ms_r3d_init COPIES the world, so a change made after it is invisible to
     * the renderer. The control has to be re-applied and re-inited. */
    if (mono) { memset(w.tex_pal, 0, sizeof w.tex_pal); ms_r3d_init(&R, &w); }
    actors_init();

    char path[512];
    snprintf(path, sizeof path, "%s/stats.csv", dir);
    FILE *csv = fopen(path, "w");
    fprintf(csv, "frame,z_px,far_px,objects,cols,fill_pct,deepest_wall_px,"
                 "mean_chroma,max_chroma\n");

    ms_r3d_cfg_t cfg = { 96, 400000u, MS_CULL_FADE, MS_FIX(832) };
    ms_cam_t cam;
    ms_cam_init(&cam, MS_R3D_W / 2, MS_R3D_H / 2, 16384);

    double far_lo = 1e9, far_hi = -1e9, chroma_sum = 0;
    unsigned long sum_spr = 0, sum_occ = 0, sum_cull = 0, sum_cols = 0, sum_fill = 0;
    int chroma_max = 0;

    for (int f = 0; f < frames; f++) {
        const double t = (double)f / (double)frames;
        const ms_fix cz = MS_FIX(8 * CELLW) + (ms_fix)((double)f * 2.13 * 65536.0);
        const ms_fix cx = MS_FIX(7 * CELLW + 4) +
                          (ms_fix)((double)ms_sin((uint16_t)(t * 65536.0 * 2.0)) * 6.0 * 65536.0 / 32768.0);
        double yaw_t = 0.010 * (double)ms_sin((uint16_t)(t * 65536.0 * 6.0)) / 32768.0;
        if (t > 0.42 && t < 0.62) {
            const double u = (t - 0.42) / 0.20;
            yaw_t += 0.055 * (u < 0.5 ? u * 2 : (1 - u) * 2);
        }
        const uint16_t yaw = (uint16_t)(int32_t)(yaw_t * 65536.0);
        const uint16_t pitch = (uint16_t)(int32_t)((0.006 * (double)ms_sin(
                                   (uint16_t)(t * 65536.0 * 9.0)) / 32768.0) * 65536.0);

        ms_cam_look(&cam, cx, w.eye_h, cz, yaw, pitch);
        actors_step(cz, f);

        ms_r3d_sprite_t spr[NSLOT];
        for (int i = 0; i < NSLOT; i++) {
            spr[i].x = act[i].x;
            spr[i].y = MS_FIX(15);              /* centre: half a 30 px body up */
            spr[i].z = act[i].z;
            spr[i].size = MS_FIX(30);
            spr[i].tex = act[i].tex;
            spr[i].alpha = 0;                   /* 0 = unset = opaque */
        }

        ms_r3d_stat_reset(&R);
        ms_cull_res_t cu;
        ms_r3d_frame(&R, &cam, &cfg, spr, NSLOT, fb, fog_col, &cu);

        ms_fix deepest = 0;
        unsigned chr_sum = 0; unsigned chr_max = 0;
        for (int i = 0; i < MS_R3D_W * MS_R3D_H; i++) {
            const unsigned c = ms_mat_chroma(fb[i]);
            chr_sum += c;
            if (c > chr_max) chr_max = c;
        }
        for (int i = 0; i < MS_R3D_W; i++)
            if (R.depth[i] != 0x7FFFFFFF && R.depth[i] > deepest) deepest = R.depth[i];

        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
        fprintf(csv, "%d,%.1f,%.1f,%u,%u,%u,%.1f,%.2f,%u\n", f,
                (double)cz / 65536.0, (double)cu.far / 65536.0, cu.n, R.st.cols,
                ms_r3d_overdraw(&R), (double)deepest / 65536.0,
                (double)chr_sum / (MS_R3D_W * MS_R3D_H), chr_max);
        chroma_sum += (double)chr_sum / (MS_R3D_W * MS_R3D_H);
        sum_spr += R.st.sprite_px; sum_occ += R.st.occluded; sum_cull += R.st.spr_culled;
        sum_cols += R.st.cols; sum_fill += R.st.fill;
        if ((int)chr_max > chroma_max) chroma_max = (int)chr_max;
        if ((double)cu.far / 65536.0 < far_lo) far_lo = (double)cu.far / 65536.0;
        if ((double)cu.far / 65536.0 > far_hi) far_hi = (double)cu.far / 65536.0;
    }
    fclose(csv);
    printf("%d frames, %dx%d, %s\n", frames, MS_R3D_W, MS_R3D_H, mono ? "MONO control" : "8 palettes");
    printf("far plane  %.0f .. %.0f px\n", far_lo, far_hi);
    printf("chroma     mean %.2f, peak %d (of 31)\n", chroma_sum / frames, chroma_max);
    printf("per frame  %lu cols, fill %lu px (%.0f%%), %lu sprite px, %lu occluded, %lu culled\n",
           sum_cols / (unsigned long)frames, sum_fill / (unsigned long)frames,
           100.0 * (double)sum_fill / (double)frames / (MS_R3D_W * MS_R3D_H),
           sum_spr / (unsigned long)frames, sum_occ / (unsigned long)frames,
           sum_cull / (unsigned long)frames);
    return 0;
}
