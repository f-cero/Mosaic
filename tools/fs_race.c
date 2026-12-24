/* fs_race.c -- Full Send, roadside pass: sky backdrop, ground plane, seven
 * opponents at seven different depths.
 *
 * This is the demo for PLAT-071 (sky backdrop) and the thing PLAT-065 is the gate
 * on: an outdoor frame at 320x240 with a perspective ground plane, a horizon, and
 * figures that shrink because of where they are rather than because someone scaled
 * them.
 *
 * The camera does not translate. On a road whose surface is uniform along its
 * length, a static camera over a world that scrolls is *exactly* a moving camera
 * over a still world -- the ground pattern advances by an integer number of texels
 * per frame, so the scroll is exact rather than resampled, and the clip loops.
 * What it buys is that `MS_R3D_MAXDIM` does not have to grow into a 1200 px track
 * to shoot 300 frames of driving. What it costs is that nothing demonstrates
 * camera-motion parallax on the *walls*; the props' changing depth does that.
 *
 *   ./fs_race out/ [frames] [--sky-half] [--nosky]
 *
 * --sky-half stores the same panorama in 32 rows instead of 64, stretched over the
 * same elevation arc: the vertical-scale knob from PLAT-071, rendered rather than
 * argued about. --nosky leaves the backdrop NULL, which is the control: the old
 * behaviour, where a row that looks up draws nothing at all.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "mosaic/ms_types.h"
#include "mosaic/ms_cam.h"
#include "mosaic/ms_cull.h"
#include "mosaic/ms_mat.h"
#include "mosaic/ms_r3d.h"
#include "fs_art.h"

#define CELL    8
#define GW      24                      /* 192 px across: rails at 0 and 23   */
#define GH      MS_R3D_MAXDIM
#define CAMZ    MS_FIX(32)              /* the eye, four cells in            */
#define CAMX    MS_FIX(96)

#define NKART   7
#define NPROP   11

/* texture ids, matching the asset order art2tex.py emits */
enum { T_ROAD, T_RAIL, T_KRED, T_KBLU, T_TRUCK, T_PALM, T_SIGN, T_LAMP };

static uint8_t  cells[GW * GH];
static uint8_t  texbuf[FS_NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint8_t  road_base[MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t fb[MS_R3D_W * MS_R3D_H];
static ms_r3d_t R;
static ms_r3d_world_t w;
static uint16_t fog_col;

typedef struct { ms_fix x, z, size, vz; uint8_t tex; } obj_t;

static obj_t karts[NKART];
static obj_t props[NPROP];

static int tail_px(void) { return GH * CELL - 16; }

static void build_track(void)
{
    memset(cells, 0, sizeof cells);
    for (int z = 0; z < GH; z++)
        for (int x = 0; x < GW; x++)
            if (x == 0 || x == GW - 1) cells[z * GW + x] = 1;   /* rail */
}

static void init_karts(void)
{
    static const int lane[3] = { 58, 96, 134 };
    static const uint8_t tx[3] = { T_KRED, T_KBLU, T_TRUCK };
    const int tail = tail_px();
    for (int i = 0; i < NKART; i++) {
        karts[i].x = MS_FIX(lane[i % 3]);
        karts[i].z = MS_FIX(tail) * (2 + i) / 9;
        karts[i].tex = tx[i % 3];
        karts[i].size = MS_FIX(i % 3 == 2 ? 34 : 23);
        /* world scroll is 2 px/frame toward the eye; a kart with +1.2 of its own
         * is still closing, one with +2.4 holds station, one with +3.4 recedes */
        karts[i].vz = -MS_FIX(2) + MS_FIX_ONE * (ms_fix)(12 + (i * 7) % 22) / 10;
    }
}

static void init_props(void)
{
    const int tail = tail_px();
    for (int i = 0; i < NPROP; i++) {
        const int left = (i & 1) == 0;
        props[i].x = MS_FIX(left ? 13 : 179);
        props[i].z = MS_FIX(tail) * (1 + i) / (NPROP + 1);
        props[i].vz = -MS_FIX(2);
        switch (i % 4) {
        case 0: props[i].tex = T_PALM; props[i].size = MS_FIX(52); break;
        case 1: props[i].tex = T_LAMP; props[i].size = MS_FIX(40); break;
        case 2: props[i].tex = T_SIGN; props[i].size = MS_FIX(34); break;
        default: props[i].tex = T_PALM; props[i].size = MS_FIX(44); break;
        }
    }
}

static void scroll(void)
{
    const int tail = tail_px();
    for (int i = 0; i < NKART; i++) {
        karts[i].z += karts[i].vz;
        if (karts[i].z < MS_FIX(56)) karts[i].z += MS_FIX(tail);
    }
    for (int i = 0; i < NPROP; i++) {
        props[i].z += props[i].vz;
        if (props[i].z < MS_FIX(56)) props[i].z += MS_FIX(tail);
    }
}

/* One exact integer row rotation of the ground texture. The world advances two
 * pixels a frame, so the pattern at a fixed world z must come from two rows
 * further along the tile: new[v] = base[(v + phase) & 63], no resampling. */
static void roll_road(int phase)
{
    uint8_t *dst = texbuf;
    for (int v = 0; v < MS_R3D_TEXDIM; v++)
        memcpy(dst + v * MS_R3D_TEXDIM,
               road_base + ((v + phase) & (MS_R3D_TEXDIM - 1)) * MS_R3D_TEXDIM,
               MS_R3D_TEXDIM);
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
    const char *dir = argc > 1 ? argv[1] : "fs";
    int frames = argc > 2 ? atoi(argv[2]) : 300;
    int half = 0, nosky = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--sky-half")) half = 1;
        if (!strcmp(argv[i], "--nosky")) nosky = 1;
    }
    if (frames <= 0) frames = 300;
    mkdir(dir, 0777);

    memcpy(texbuf, FS_TEX, sizeof texbuf);
    memcpy(road_base, FS_TEX, sizeof road_base);

    build_track();
    init_karts();
    init_props();

    fog_col = FS_FOG;
    w.w = GW; w.h = (uint16_t)GH;
    memcpy(w.cell, cells, sizeof cells);
    w.n_wall = 2;
    w.floor_id = T_ROAD;
    w.ceil_id = 0;
    w.wall_h = MS_FIX(14);
    w.eye_h = MS_FIX(26);
    w.n_tex = FS_NTEX;
    w.tex = texbuf;
    w.pal = &FS_PAL[0][0];
    w.n_pal = FS_NTEX;
    memcpy(w.tex_pal, FS_TEXPAL, sizeof w.tex_pal);
    if (!nosky) {
        w.sky = half ? FS_SKY_HALF : FS_SKY;
        w.sky_w = FS_SKY_W;
        w.sky_h = half ? FS_SKY_HALF_H : FS_SKY_H;
        w.sky_lo = FS_SKY_LO;
        w.sky_hi = FS_SKY_HI;
    }
    ms_r3d_init(&R, &w);

    ms_cam_t cam;
    ms_cam_init(&cam, MS_R3D_W / 2, MS_R3D_H / 2, 14000);
    ms_r3d_cfg_t cfg = { 96, 400000u, MS_CULL_FADE, MS_FIX(832) };

    char path[512];
    snprintf(path, sizeof path, "%s/stats.csv", dir);
    FILE *csv = fopen(path, "w");
    fprintf(csv, "frame,far_px,objects,cols,planes,sprite_px,occluded,"
                 "culled,fill_pct,deepest_wall_px\n");

    unsigned long sum_cols = 0, sum_fill = 0, sum_spr = 0, sum_occ = 0;
    double far_lo = 1e9, far_hi = -1e9;

    for (int f = 0; f < frames; f++) {
        scroll();
        roll_road((f * 2) & (MS_R3D_TEXDIM - 1));

        /* a hand on the lens, not a drive: the panorama has to track a yaw that
         * moves, and the horizon has to move with a pitch that moves */
        const double t = (double)f / (double)frames;
        const double sy = (double)ms_sin((uint16_t)(t * 65536.0)) / 32768.0;
        const double sp = (double)ms_sin((uint16_t)(t * 65536.0 * 3.0)) / 32768.0;
        const uint16_t yaw = (uint16_t)(int32_t)(0.011 * sy * 65536.0);
        const uint16_t pitch = (uint16_t)(int32_t)(0.0083 * sp * 65536.0);
        ms_cam_look(&cam, CAMX, w.eye_h, CAMZ, yaw, pitch);

        ms_r3d_sprite_t spr[NKART + NPROP];
        int n = 0;
        for (int i = 0; i < NKART; i++, n++) {
            spr[n].x = karts[i].x;
            spr[n].y = karts[i].size >> 1;       /* feet on the road */
            spr[n].z = karts[i].z;
            spr[n].size = karts[i].size;
            spr[n].tex = karts[i].tex;
            spr[n].alpha = 0;
        }
        for (int i = 0; i < NPROP; i++, n++) {
            spr[n].x = props[i].x;
            spr[n].y = props[i].size >> 1;
            spr[n].z = props[i].z;
            spr[n].size = props[i].size;
            spr[n].tex = props[i].tex;
            spr[n].alpha = 0;
        }

        ms_r3d_stat_reset(&R);
        ms_cull_res_t cu;
        ms_r3d_frame(&R, &cam, &cfg, spr, n, fb, fog_col, &cu);

        ms_fix deepest = 0;
        for (int i = 0; i < MS_R3D_W; i++)
            if (R.depth[i] != 0x7FFFFFFF && R.depth[i] > deepest) deepest = R.depth[i];

        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
        fprintf(csv, "%d,%.0f,%u,%u,%u,%u,%u,%u,%u,%.0f\n", f,
                (double)cu.far / 65536.0, cu.n, R.st.cols, R.st.planes,
                R.st.sprite_px, R.st.occluded, R.st.spr_culled,
                ms_r3d_overdraw(&R), (double)deepest / 65536.0);

        sum_cols += R.st.cols; sum_fill += R.st.fill;
        sum_spr += R.st.sprite_px; sum_occ += R.st.occluded;
        if ((double)cu.far / 65536.0 < far_lo) far_lo = (double)cu.far / 65536.0;
        if ((double)cu.far / 65536.0 > far_hi) far_hi = (double)cu.far / 65536.0;
    }
    fclose(csv);

    printf("%d frames, %dx%d, grid %dx%d, %s\n", frames, MS_R3D_W, MS_R3D_H,
           GW, GH, nosky ? "NO SKY (control)" : half ? "sky 32 rows" : "sky 64 rows");
    printf("far plane  %.0f .. %.0f px\n", far_lo, far_hi);
    printf("per frame  %lu wall cols, fill %lu px (%.0f%% of the frame, overdraw incl.)\n",
           sum_cols / frames, sum_fill / frames,
           100.0 * (double)sum_fill / frames / (MS_R3D_W * MS_R3D_H));
    printf("           %lu sprite px, %lu occluded by a wall\n",
           sum_spr / frames, sum_occ / frames);
    printf("           %u sky px in the last frame (%.0f%% of it)\n",
           R.st.sky, 100.0 * (double)R.st.sky / (MS_R3D_W * MS_R3D_H));
    return 0;
}
