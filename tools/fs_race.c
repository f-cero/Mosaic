/* fs_race.c -- Full Send, roadside pass: sky backdrop, a curving ground plane,
 * seven opponents at seven depths, and a gyro steering the view.
 *
 * This is the demo for PLAT-071 (sky backdrop), PLAT-072 (segment walls) and the
 * thing PLAT-065 is the gate on: an outdoor frame at 320x240 with a perspective
 * ground plane, a horizon, and figures that shrink because of where they are
 * rather than because someone scaled them.
 *
 * The camera does not translate along the road. On a surface that is uniform
 * along its length, a camera that stays where it is over a world that scrolls is
 * *exactly* a camera driving over a still world -- the ground pattern advances by
 * an integer number of texels per frame, so the scroll is exact rather than
 * resampled, and the clip loops. What it buys is that `MS_R3D_MAXDIM` does not
 * have to grow into a 1200 px track to shoot 300 frames of driving.
 *
 *   ./fs_race out/ [frames] [--sky-half] [--nosky] [--grid-walls]
 *
 * --sky-half stores the same panorama in 32 rows instead of 64, stretched over the
 * same elevation arc: the vertical-scale knob from PLAT-071, rendered rather than
 * argued about. --nosky leaves the backdrop NULL, which is the control.
 * --grid-walls is the other control, and the reason PLAT-072 exists: it builds the
 * barriers out of grid cells instead of segments, which is exactly the staircase
 * that used to be the last visible defect.
 *
 * TWO THINGS REPLACED A SINE WAVE ON THE LENS.
 *
 * Pitch bob was there to prove the horizon follows geometry rather than an
 * offset. It proves it, and it also looks like a kart with a flat tyre -- so the
 * proof moved to the parts of the picture that should produce it: the road
 * CURVES, and the camera yaws to follow the tangent of the curve. The horizon
 * then moves because the world bends, which is the way it moves in a real game.
 *
 * Steering is a gyro, through the real modules: ms_gyro conditions the rate (bias
 * established by an explicit calibration, which this runs the same way a shell
 * would), ms_tilt turns that rate into an angle with the accelerometer pinning
 * the integral down, and the bank angle steers. Nothing here reaches into the
 * filter's state; if the tilt output is wrong the kart does not turn, which is
 * what the check in the CSV is for.
 *
 * THE BARRIERS ARE SEGMENTS, NOT CELLS. That is the whole of PLAT-072 and the
 * reason it matters: a curved barrier made of cells jumps 8 px sideways every
 * time the curve crosses a cell boundary, and the jump is in world space, so it
 * cannot be interpolated away -- it is a staircase. Mode 7's tracks never had
 * this because the road was a texture: the course was a grid for the game logic
 * and the picture was paint with diagonal edges. Same split here: the grid is
 * empty and exists only for the DDA's bounds test, and the barriers are two-point
 * segments re-derived from the analytic curve each frame. The karts and props ride
 * the same curve, because they are billboards and have no reason to be quantised.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(d, m) _mkdir(d)
#endif
#include "mosaic/ms_types.h"
#include "mosaic/ms_cam.h"
#include "mosaic/ms_cull.h"
#include "mosaic/ms_mat.h"
#include "mosaic/ms_r3d.h"
#include "mosaic/ms_gyro.h"
#include "mosaic/ms_tilt.h"
#include "fs_art.h"

#define CELL    8
#define GW      24                      /* 192 px across, for TAIL only      */
#define GH      MS_R3D_MAXDIM
#define NKART   7
#define NPROP   11
#define NSEG    24                      /* barrier chords per side           */

/* The road, in world px. A gentle sweep: A=24 px over a 512 px period is a
 * tangent of at most 0.29, which is 16 degrees of yaw at the eye -- enough that
 * the horizon visibly swings, small enough that the far end of the track stays
 * on the grid. */
static const double CENTRE = 92.0, AMP = 24.0, LEN = 512.0;
static const double HALF = 56.0;        /* road half width, px               */
static const double CAMZ = 32.0;        /* the eye, four cells in            */
static const double TAIL = (double)(GH * CELL - 16);
static const double SCROLL = 2.0;       /* world px per frame, toward the eye */

/* texture ids, matching the asset order art2tex.py emits */
enum { T_ROAD, T_RAIL, T_KRED, T_KBLU, T_TRUCK, T_PALM, T_SIGN, T_LAMP };

static uint8_t  texbuf[FS_NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint8_t  road_base[MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t fb[MS_R3D_W * MS_R3D_H];
static ms_r3d_t R;
static ms_r3d_world_t w;
static uint16_t fog_col;

static ms_r3d_seg_t segs[2 * NSEG];

static ms_gyro_t gyro;
static ms_gyro_cfg_t gyro_cfg;
static ms_tilt_t tilt;
static ms_tilt_cfg_t tilt_cfg;

typedef struct { double z, lane, size, vz; uint8_t tex; } obj_t;

static obj_t karts[NKART];
static obj_t props[NPROP];

static ms_fix X(double v) { return (ms_fix)(v * 65536.0); }

static double centre_at(double wz, double phase)
{
    return CENTRE + AMP * sin(2.0 * M_PI * (wz + phase) / LEN);
}

static double slope_at(double wz, double phase)
{
    return AMP * (2.0 * M_PI / LEN) * cos(2.0 * M_PI * (wz + phase) / LEN);
}

/* The barriers as chords of the analytic curve. Each chord is 32 px of z, over
 * which the curve deviates from its chord by under half a pixel, so 24 of them
 * cover the whole track and no join is visible. u0 carries the texel coordinate
 * forward so the rail texture runs continuously across the joins instead of
 * restarting at each one. */
static void build_segs(double phase)
{
    const double z0 = 4.0, step = (TAIL - z0) / (double)NSEG;
    for (int i = 0; i < NSEG; i++) {
        const double za = z0 + step * i, zb = za + step;
        const double ca = centre_at(za, phase), cb = centre_at(zb, phase);
        for (int side = 0; side < 2; side++) {
            const double o = side ? HALF : -HALF;
            ms_r3d_seg_t *s = &segs[i * 2 + side];
            s->x0 = X(ca + o); s->z0 = X(za);
            s->x1 = X(cb + o); s->z1 = X(zb);
            s->h = MS_FIX(14);
            s->tex = T_RAIL;
            s->u0 = X(za);
        }
    }
}

/* The control: the same barriers, snapped to the cell grid, which is the
 * staircase PLAT-072 removes. Two ids would let left and right differ; one is
 * enough and keeps the face grouping cheap. */
static void build_grid(double phase)
{
    uint8_t *g = R.w.cell;
    memset(g, 0, (size_t)GW * GH);
    for (int z = 0; z < GH; z++) {
        const double c = centre_at((double)z * CELL, phase);
        int lx = (int)floor((c - HALF) / CELL);
        int rx = (int)floor((c + HALF) / CELL);
        if (lx < 0) lx = 0;
        if (rx > GW - 1) rx = GW - 1;
        g[z * GW + lx] = 1;
        if (rx != lx && rx >= 0) g[z * GW + rx] = 1;
    }
}

static void init_karts(void)
{
    static const double lane[3] = { -30.0, 0.0, 30.0 };
    static const uint8_t tx[3] = { T_KRED, T_KBLU, T_TRUCK };
    for (int i = 0; i < NKART; i++) {
        karts[i].z = TAIL * (double)(2 + i) / 9.0;
        karts[i].lane = lane[i % 3];
        karts[i].tex = tx[i % 3];
        karts[i].size = (i % 3 == 2) ? 34.0 : 23.0;
        /* the world streams at SCROLL; a kart with its own speed in front of that
         * is closing, one behind it recedes */
        karts[i].vz = -SCROLL + (1.2 + (double)((i * 7) % 22) / 10.0);
    }
}

static void init_props(void)
{
    for (int i = 0; i < NPROP; i++) {
        props[i].z = TAIL * (double)(1 + i) / (double)(NPROP + 1);
        props[i].lane = ((i & 1) == 0) ? -40.0 : 40.0;   /* clear of the rail */
        props[i].vz = -SCROLL;
        switch (i % 4) {
        case 0: props[i].tex = T_PALM; props[i].size = 52.0; break;
        case 1: props[i].tex = T_LAMP; props[i].size = 40.0; break;
        case 2: props[i].tex = T_SIGN; props[i].size = 34.0; break;
        default: props[i].tex = T_PALM; props[i].size = 44.0; break;
        }
    }
}

static void scroll(void)
{
    for (int i = 0; i < NKART; i++) {
        karts[i].z += karts[i].vz;
        if (karts[i].z < 56.0) karts[i].z += TAIL;
    }
    for (int i = 0; i < NPROP; i++) {
        props[i].z += props[i].vz;
        if (props[i].z < 56.0) props[i].z += TAIL;
    }
}

/* One exact integer row rotation of the ground texture. The world advances two
 * pixels a frame, so the pattern at a fixed world z must come from two rows
 * further along the tile: new[v] = base[(v + phase) & 63], no resampling. */
static void roll_road(int phase)
{
    for (int v = 0; v < MS_R3D_TEXDIM; v++)
        memcpy(texbuf + v * MS_R3D_TEXDIM,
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

/* The player's hands, as a bank angle in degrees and its rate in deg/s. Two
 * sines: a slow steering input, and a faster correction riding on it. */
static void hands(double t, double *deg, double *dps)
{
    const double a1 = 2.0 * M_PI * 0.34, a2 = 2.0 * M_PI * 1.60;
    *deg = 18.0 * sin(a1 * t) + 2.5 * sin(a2 * t);
    *dps = 18.0 * a1 * cos(a1 * t) + 2.5 * a2 * cos(a2 * t);
}

/* Calibrate exactly as a shell would: the routine is explicit, and a refusal is
 * reported rather than worked around. */
static void gyro_setup(void)
{
    ms_gyro_defaults(&gyro_cfg);
    ms_gyro_init(&gyro);
    ms_tilt_defaults(&tilt_cfg);
    ms_tilt_init(&tilt, 0, 0);

    ms_gyro_cal_begin(&gyro);
    for (int i = 0; i < 2048; i++) {
        /* the part's own bias, sitting still on a table */
        const int32_t raw[3] = { 120, -80, 45 };
        ms_gyro_cal_sample(&gyro, raw, 25000);
    }
    char why[64] = "";
    if (!ms_gyro_cal_end(&gyro, &gyro_cfg, why, sizeof why))
        printf("gyro calibration REFUSED: %s\n", why);
    else
        printf("gyro calibrated: bias %d %d %d mdeg/s\n",
               gyro.bias[0], gyro.bias[1], gyro.bias[2]);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "fs";
    int frames = argc > 2 ? atoi(argv[2]) : 300;
    int half = 0, nosky = 0, grid = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--sky-half")) half = 1;
        if (!strcmp(argv[i], "--nosky")) nosky = 1;
        if (!strcmp(argv[i], "--grid-walls")) grid = 1;
    }
    if (frames <= 0) frames = 300;
    mkdir(dir, 0777);

    memcpy(texbuf, FS_TEX, sizeof texbuf);
    memcpy(road_base, FS_TEX, sizeof road_base);

    init_karts();
    init_props();
    gyro_setup();

    fog_col = FS_FOG;
    /* The grid is the simulation model. This demo's geometry is segments, so the
     * grid is empty; it keeps its bounds because the DDA uses them to stop. */
    w.w = grid ? GW : 1;
    w.h = grid ? (uint16_t)GH : 1;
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
    w.n_seg = grid ? 0 : (uint8_t)(2 * NSEG);
    w.seg = segs;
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
    fprintf(csv, "frame,far_px,objects,cols,planes,sprite_px,occluded,culled,fill,"
                 "deepest,roll_mdeg,roll_ref_mdeg,rail_top\n");

    unsigned long sum_cols = 0, sum_fill = 0, sum_spr = 0, sum_occ = 0;
    double far_lo = 1e9, far_hi = -1e9, err_max = 0.0, bank_max = 0.0;
    int top_prev = -1, top_jump = 0, top_min = 9999, top_max = -1;

    for (int f = 0; f < frames; f++) {
        const double t = (double)f / 30.0;
        const double phase = f * SCROLL;

        scroll();
        if (grid) build_grid(phase); else build_segs(phase);
        roll_road((f * 2) & (MS_R3D_TEXDIM - 1));

        /* --- the sensor path, in the order a shell runs it ------------------ */
        double bank_deg, bank_dps;
        hands(t, &bank_deg, &bank_dps);
        const int32_t rate_mdps = (int32_t)(bank_dps * 1000.0);
        for (int k = 0; k < 33; k++) {          /* ~33 ms of samples at 1 kHz */
            const int32_t raw[3] = { 120, -80 + rate_mdps, 45 };
            ms_gyro_sample(&gyro, raw);
        }
        ms_gyro_frame(&gyro, &gyro_cfg, 25000);

        const double rad = bank_deg * M_PI / 180.0;
        const int32_t acc_mg[3] = { (int32_t)(1000.0 * sin(rad)), 0,
                                    (int32_t)(1000.0 * cos(rad)) };
        ms_tilt_step(&tilt, &tilt_cfg, gyro.rate, acc_mg, 33);
        const double steer_deg = (double)tilt.angle[1] / 1000.0;

        /* --- the camera: on the centreline, along the tangent, banked ------- */
        const double cx = centre_at(CAMZ, phase) + (steer_deg / 18.0) * 40.0;
        const double tan_yaw = atan2(slope_at(CAMZ, phase), 1.0) / (2.0 * M_PI);
        const double yaw_turns = tan_yaw + (steer_deg / 360.0) * 0.55;
        const uint16_t yaw = (uint16_t)(int32_t)lround(yaw_turns * 65536.0);
        ms_cam_look(&cam, X(cx), w.eye_h, X(CAMZ), yaw, 0);

        /* --- the world ---------------------------------------------------- */
        ms_r3d_sprite_t spr[NKART + NPROP];
        int n = 0;
        for (int i = 0; i < NKART; i++, n++) {
            spr[n].x = X(centre_at(karts[i].z, phase) + karts[i].lane);
            spr[n].y = X(karts[i].size * 0.5);
            spr[n].z = X(karts[i].z);
            spr[n].size = X(karts[i].size);
            spr[n].tex = karts[i].tex;
            spr[n].alpha = 0;
        }
        for (int i = 0; i < NPROP; i++, n++) {
            spr[n].x = X(centre_at(props[i].z, phase) + props[i].lane);
            spr[n].y = X(props[i].size * 0.5);
            spr[n].z = X(props[i].z);
            spr[n].size = X(props[i].size);
            spr[n].tex = props[i].tex;
            spr[n].alpha = 0;
        }

        ms_r3d_stat_reset(&R);
        ms_cull_res_t cu;
        ms_r3d_frame(&R, &cam, &cfg, spr, n, fb, fog_col, &cu);

        ms_fix deepest = 0;
        for (int i = 0; i < MS_R3D_W; i++)
            if (R.depth[i] != 0x7FFFFFFF && R.depth[i] > deepest) deepest = R.depth[i];

        /* The top row of the near barrier in the middle column: the staircase
         * shows up here as a jump of several rows between frames, and a smooth
         * barrier as one row or none. */
        const int rtop = grid ? 0 : (int)R.wtop[MS_R3D_W - 40];
        if (top_prev >= 0 && rtop > 0) {
            const int j = rtop > top_prev ? rtop - top_prev : top_prev - rtop;
            if (j > top_jump) top_jump = j;
        }
        if (rtop > 0) {
            top_prev = rtop;
            if (rtop < top_min) top_min = rtop;
            if (rtop > top_max) top_max = rtop;
        }

        if (f == frames - 1) {
            /* The top edge as a function of column: the decisive measurement for
             * "is it a staircase". A cell wall reports one top row for a whole
             * face, so equal-value runs are tens of columns long and the step
             * between them is many rows. A segment is exact per column, so runs
             * are one or two columns and the step is one row. */
            snprintf(path, sizeof path, "%s/tops.csv", dir);
            FILE *tf = fopen(path, "w");
            for (int i = 0; i < MS_R3D_W; i++) fprintf(tf, "%d\n", (int)R.wtop[i]);
            fclose(tf);
        }
        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
        fprintf(csv, "%d,%.0f,%u,%u,%u,%u,%u,%u,%u,%.0f,%.0f,%.0f,%d\n", f,
                (double)cu.far / 65536.0, cu.n, R.st.cols, R.st.planes,
                R.st.sprite_px, R.st.occluded, R.st.spr_culled, R.st.fill,
                (double)deepest / 65536.0, steer_deg, bank_deg, rtop);

        sum_cols += R.st.cols; sum_fill += R.st.fill;
        sum_spr += R.st.sprite_px; sum_occ += R.st.occluded;
        if ((double)cu.far / 65536.0 < far_lo) far_lo = (double)cu.far / 65536.0;
        if ((double)cu.far / 65536.0 > far_hi) far_hi = (double)cu.far / 65536.0;
        if (fabs(steer_deg - bank_deg) > err_max) err_max = fabs(steer_deg - bank_deg);
        if (fabs(bank_deg) > bank_max) bank_max = fabs(bank_deg);
    }
    fclose(csv);

    printf("%d frames, %dx%d, %s\n", frames, MS_R3D_W, MS_R3D_H,
           nosky ? "NO SKY (control)"
                 : grid ? "GRID WALLS (staircase control)"
                        : half ? "sky 32 rows, segment walls" : "sky 64 rows, segment walls");
    printf("far plane  %.0f .. %.0f px\n", far_lo, far_hi);
    printf("per frame  %lu wall cols, fill %lu px (%.0f%% of the frame, overdraw incl.)\n",
           sum_cols / frames, sum_fill / frames,
           100.0 * (double)sum_fill / frames / (MS_R3D_W * MS_R3D_H));
    printf("           %lu sprite px, %lu occluded by a wall\n",
           sum_spr / frames, sum_occ / frames);
    printf("           %u sky px in the last frame (%.0f%% of it)\n",
           R.st.sky, 100.0 * (double)R.st.sky / (MS_R3D_W * MS_R3D_H));
    printf("gyro       bank %.1f deg commanded, worst tracking error %.1f deg\n",
           bank_max, err_max);
    if (top_max >= 0)
        printf("rail top   row %d..%d in column %d, worst per-frame jump %d px\n",
               top_min, top_max, MS_R3D_W - 40, top_jump);
    return 0;
}
