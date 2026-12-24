/* fs_gp.c -- Full Send, a circuit: the whole lap, driven by the gyro.
 *
 * The roadside demo proved the pieces. This is the thing the pieces are for: a
 * closed circuit with straights and corners, a camera that actually travels it,
 * and a steering loop where the gyro is in the circuit rather than decorating
 * it.
 *
 * WHY THE LAST DEMO FELT WRONG, precisely. The camera sat at a fixed z and slid
 * sideways to follow the curve while the ground texture advanced along z alone.
 * So the motion on screen was a straight line with a lateral wobble, under a set
 * of barriers that curved: the eye got "moving straight through a bent space",
 * which is exactly what it was. And because the ground was one isotropic tiling,
 * nothing on it could rotate with the camera -- there was no direction in the
 * floor to see the turn in.
 *
 * Three things fix it and none of them is a shader:
 *
 * 1. THE CAMERA TRAVELS. Position comes from the circuit's arc length table, in
 *    x and z, so a corner moves the eye through the world.
 * 2. THE GROUND IS A ROAD WITH A CROSS-SECTION. The track's texture is sampled
 *    with u ACROSS the road and v ALONG the arc, so the kerbs, the edge lines
 *    and the centre dashes bend with the circuit. The road itself is a ribbon of
 *    chords solved per screen row (ms_r3d's track pass), so its edges are exact
 *    at any angle -- the same separation of drawn model from simulation model
 *    that PLAT-072 made for the barriers.
 * 3. THE SPEED IS REAL. 300-430 px/s at 60 Hz on a 4190 px lap, and the target
 *    speed comes from the corner radius rather than from a sine wave.
 *
 * THE GYRO IS IN THE LOOP. A driver model looks at the cross-track error and the
 * heading error and commands a bank angle; the hands move to it at a finite rate;
 * the gyro measures that rate; ms_tilt turns rate and accelerometer into an
 * angle; and THAT angle is what turns the kart. So a gyro with a bias steers the
 * kart off the road and the error has to be driven out by the same loop that
 * produced it. `--no-gyro` replaces the measured angle with the commanded one,
 * which is the open-loop control: the lap is clean, and it proves the loop is
 * what the defects would show up in.
 *
 *   ./fs_gp out/ [frames] [--no-gyro]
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
#include "fs_track.h"
#include "fs_trackart.h"

#define NCHORD  112                /* 10 px each: 1120 px of window           */
#define CHLEN   10.0
#define BEHIND  120.0              /* the window starts behind the eye        */
#define HALF    ((double)FST_HALF)
#define RAIL    8.0                /* rail offset outside the white line      */
#define EYE     26.0
#define NKART   3
#define NPROP   12
#define FPS     60.0

/* texture ids: the eight from the roadside pass, then the two this one needs */
enum { T_OLDROAD, T_RAIL, T_KRED, T_KBLU, T_TRUCK, T_PALM, T_SIGN, T_LAMP,
       T_ROAD, T_GRASS, T_ROAD2, T_ROAD4, T_ROAD16, T_NTEX };

/* The driver. G is the kart's steering constant in deg*px: a bank of `b`
 * degrees turns on a radius of G/b pixels, so the bank that holds a corner of
 * radius R is G/R degrees, and the yaw rate is v*b/G. One number, and every
 * other quantity here is derived from it. */
#define STEER_G   1300.0
#define BANK_MAX  26.0
#define HAND_TAU  9.0              /* how fast a hand can move, 1/s            */
/* The driver reads the road ahead instead of correcting an error (PLAT-083).
 * PREVIEW_T is how many seconds of road the wheel looks down: the aim point is
 * the centre-line point that far ahead and the bank asked for is the curvature
 * of the arc through it. G_PX is gravity in the same px/s^2 A_LAT is measured
 * in; it is what lets the grade take speed and the bank give it. */
#define PREVIEW_T   0.40
#define PREVIEW_MIN 46.0
#define PREVIEW_MAX 150.0
#define G_PX        950.0          /* px/s^2 of gravity                        */
#define A_LAT       950.0          /* px/s^2 the tyres will take               */
#define A_BRAKE    850.0
#define V_MAX      430.0
#define V_MIN      120.0

static uint8_t  texbuf[T_NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t pal[16][MS_MAT_N];
static uint16_t fb[MS_R3D_W * MS_R3D_H];
static ms_r3d_t R;
static ms_r3d_world_t w;
static uint16_t fog_col;

static ms_r3d_chord_t chords[NCHORD];
static ms_r3d_seg_t   segs[2 * (NCHORD / 2)];
static ms_r3d_track_t track;

static ms_gyro_t gyro;
static ms_gyro_cfg_t gyro_cfg;
static ms_tilt_t tilt;
static ms_tilt_cfg_t tilt_cfg;

static double vprof[FST_N];        /* target speed per table entry, px/s        */
static double BANK_K = 0.0;        /* roll px per unit curvature: 0 = flat section */
static double H_SCALE = 0.0;       /* 0 = flat (the verified lap), 1 = with hills */

#define X(v) ((ms_fix)((v) * 65536.0))

/* ---- the circuit table ---------------------------------------------------- */

static double wrap_s(double s)
{
    if (s < 0) s += FST_LEN;
    if (s >= FST_LEN) s -= FST_LEN;
    return s;
}

static void track_at(double s, double *px, double *pz, double *yawt)
{
    s = wrap_s(s);
    int i = (int)(s / FST_STEP);
    if (i >= FST_N) i = FST_N - 1;
    const int j = (i + 1) % FST_N;
    const double f = s / FST_STEP - i;
    *px = FST_X[i] + (FST_X[j] - FST_X[i]) * f;
    *pz = FST_Z[i] + (FST_Z[j] - FST_Z[i]) * f;
    /* yaw is a 16-bit turn, so interpolate the short way round or the one place
     * the angle wraps (from 65535 to 0) would spin the camera a whole turn. */
    const int d = (int16_t)(FST_YAW[j] - FST_YAW[i]);
    *yawt = (double)((FST_YAW[i] + d * f) / 65536.0);
}

/* Ground height at an arc position, from the generated table. */
static double h_at(double s)
{
    s = wrap_s(s);
    int i = (int)(s / FST_STEP);
    if (i >= FST_N) i = FST_N - 1;
    const int j = (i + 1) % FST_N;
    const double f = s / FST_STEP - i;
    return H_SCALE * (FST_Y[i] + (FST_Y[j] - FST_Y[i]) * f);
}

static void track_dir(double s, double *tx, double *tz, double *nx, double *nz)
{
    double x, z, yawt;
    track_at(s, &x, &z, &yawt);
    const double a = yawt * 2.0 * M_PI;
    *tx = sin(a); *tz = cos(a);
    *nx = -*tz;  *nz = *tx;         /* left normal, the direction +lat */
}

/* Curvature in rad/px. The generator emits constant-radius corners, so this is
 * piecewise constant and the only smoothing it needs is a short box filter to
 * stop the speed profile stepping at every fillet join. */
static double curvature(double s)
{
    const double d = (double)FST_STEP;
    double acc = 0.0;
    for (int k = -2; k <= 2; k++) {
        double x, z, y0, y1;
        const double sa = wrap_s(s + k * d);
        track_at(sa, &x, &z, &y0);
        track_at(sa + d, &x, &z, &y1);
        /* yaw is an absolute turn count with no wrap, so the one step that
         * crosses 0/1 turn reads as 0.99 turns in one 4 px step -- k = 0.30,
         * a 3 px corner that is not there. Take the short way round: a turn
         * boundary is not a hairpin (docs/58). */
        double dt = y1 - y0;
        if (dt > 0.5) dt -= 1.0;
        if (dt < -0.5) dt += 1.0;
        acc += dt * 2.0 * M_PI / d;
    }
    return acc / 5.0;
}

/* ---- the driver's view of the track (PLAT-083) ----------------------------
 * Every quantity below is road geometry and nothing else: the cross-section
 * tilt, the slope along the road, and the curvature the bank supplies free.
 * The steering function reads these, which is what makes the same three calls
 * the steering wheel for a gyro AND the steering wheel for an NPC: a driver is
 * a controller over the road, not over an error born of its own last command. */

/* Heading convention reminder, because the sign of every term below depends on
 * it: +yaw is a RIGHT turn (dir = (sin a, cos a), a=0 north, +X east) and the
 * LEFT edge is the outside of one. */

/* The road's cross-section as an angle, radians, + = left edge high. */
static double bank_angle(double s)
{
    return atan(BANK_K * curvature(s));
}

/* Curvature the tilted surface supplies by itself at speed v: gravity's
 * component along the road is G_PX*sin(theta), and a lateral acceleration a is
 * a curvature a/v^2. */
static double k_bank(double s, double v)
{
    return v > 1.0 ? G_PX * sin(bank_angle(s)) / (v * v) : 0.0;
}

/* Slope along the road, dh/ds, averaged over +-6 px so a 4 px table step does
 * not step the pitch. */
static double grade_at(double s)
{
    return (h_at(s + 6.0) - h_at(s - 6.0)) / 12.0;
}

/* The road surface's height at a lateral offset: the centre line's height plus
 * the bank. */
static double road_h(double s, double lat)
{
    return h_at(s) + BANK_K * curvature(s) * lat;
}

/* PURE PURSUIT. Aim at the road's centre line PREVIEW_T seconds ahead and ask
 * for the curvature of the arc that reaches it: k = 2*sin(alpha)/d, alpha the
 * angle between the kart's heading and the aim point. Returns bank, degrees. */
static double drive_bank(double s, double v, double lat, double psi)
{
    double cx, cz, yawt, tx, tz, nx, nz;
    track_at(s, &cx, &cz, &yawt);
    track_dir(s, &tx, &tz, &nx, &nz);
    const double px = cx + nx * lat, pz = cz + nz * lat;

    double L = v * PREVIEW_T;
    if (L < PREVIEW_MIN) L = PREVIEW_MIN;
    if (L > PREVIEW_MAX) L = PREVIEW_MAX;
    double ax, az, ayaw;
    track_at(s + L, &ax, &az, &ayaw);
    const double vx = ax - px, vz = az - pz;
    const double d2 = vx * vx + vz * vz;
    const double a = (yawt + psi / (2.0 * M_PI)) * 2.0 * M_PI;
    const double hx = sin(a), hz = cos(a);
    /* sin of the heading-to-target angle, times d: >0 when the target lies to
     * the right (+yaw) */
    const double cr = vx * hz - vz * hx;
    const double k_path = d2 > 1.0 ? 2.0 * cr / d2 : 0.0;

    /* the bank does part of the turning, so the tyres are asked for the rest */
    return STEER_G * (k_path - k_bank(s, v));
}

/* Target speed: the tyre limit in the corner, then one backward pass so the kart
 * is already slow when it arrives. Two laps of the pass, because the table is a
 * closed loop and a single pass leaves the start of the lap unaware of the last
 * corner. */
static void speed_profile(void)
{
    for (int i = 0; i < FST_N; i++) {
        const double sp = (double)i * FST_STEP;
        const double k = fabs(curvature(sp));
        /* a banked corner carries more lateral acceleration: the same tyres on
         * a surface that leans into the turn */
        const double al = A_LAT + G_PX * fabs(sin(bank_angle(sp)));
        double v = k > 1e-6 ? sqrt(al / k) : V_MAX;
        vprof[i] = v < V_MIN ? V_MIN : (v > V_MAX ? V_MAX : v);
    }
    for (int pass = 0; pass < 2; pass++)
        for (int i = FST_N - 1; i >= 0; i--) {
            const int j = (i + 1) % FST_N;
            const double lim = sqrt(vprof[j] * vprof[j] + 2.0 * A_BRAKE * FST_STEP);
            if (vprof[i] > lim) vprof[i] = lim;
        }
}

static double speed_at(double s)
{
    s = wrap_s(s);
    int i = (int)(s / FST_STEP);
    if (i >= FST_N) i = FST_N - 1;
    const int j = (i + 1) % FST_N;
    const double f = s / FST_STEP - i;
    return vprof[i] + (vprof[j] - vprof[i]) * f;
}

/* ---- the window: chords for the road, segments for the rails -------------- */

static void build_window(double s)
{
    for (int i = 0; i < NCHORD; i++) {
        const double sa = s - BEHIND + CHLEN * i, sb = sa + CHLEN;
        double xa, za, yaw, xb, zb, yawb;
        track_at(sa, &xa, &za, &yaw);
        track_at(sb, &xb, &zb, &yawb);
        const double a = yaw * 2.0 * M_PI;
        const double tx = sin(a), tz = cos(a), nx = -tz, nz = tx;
        const double b = yawb * 2.0 * M_PI;
        const double txb = sin(b), tzb = cos(b), nxb = -tzb, nzb = txb;

        ms_r3d_chord_t *c = &chords[i];
        c->cx = X(xa);  c->cz = X(za);
        c->tx = X(tx);  c->tz = X(tz);
        c->s0 = X(sa);  c->len = X(CHLEN);
        c->cy  = X(h_at(sa));
        c->cy1 = X(h_at(sb));
        /* Banking: the outside of a corner stands higher than the inside. The
         * sign comes from the cross product of the two end tangents, which is
         * the signed curvature, so a left-hander and a right-hander tilt opposite
         * ways without a per-corner table. */
        {
            double txa, tza, nxa, nza, txb, tzb, nxb, nzb;
            track_dir(sa, &txa, &tza, &nxa, &nza);
            track_dir(sb, &txb, &tzb, &nxb, &nzb);
            /* +yaw is a right turn and the left edge is its OUTSIDE, so the
             * outside rises when this cross product is negative -- the sign
             * here was the wrong way round in the first pass and banked corners
             * INTO the turn (docs/58). */
            c->roll = X(-BANK_K * ((txa * tzb - tza * txb) / CHLEN) * HALF);
        }
        c->lx  = X(xa + nx * HALF);  c->lz  = X(za + nz * HALF);
        c->rx  = X(xa - nx * HALF);  c->rz  = X(za - nz * HALF);
        c->lx1 = X(xb + nxb * HALF); c->lz1 = X(zb + nzb * HALF);
        c->rx1 = X(xb - nxb * HALF); c->rz1 = X(zb - nzb * HALF);

        /* The rail stands outside the white line, on every SECOND chord: a rail
         * is a straight line and 10 px chords would double the wall pass's work
         * for geometry nobody can see. The road ladder is the part that needs the
         * resolution -- a 20 px chord on a 59 px radius sags 0.85 px, and that
         * sagitta steps the texture across the road at every join, which is the
         * banding the check found. */
        if ((i & 1) == 0) for (int side = 0; side < 2; side++) {
            const double o = side ? -(HALF + RAIL) : (HALF + RAIL);
            ms_r3d_seg_t *g = &segs[(i / 2) * 2 + side];
            g->x0 = X(xa + nx * o);  g->z0 = X(za + nz * o);
            g->x1 = X(xb + nxb * o); g->z1 = X(zb + nzb * o);
            g->h = MS_FIX(14);
            g->y0 = X(h_at(sa));
            g->tex = T_RAIL;
            g->u0 = X(sa);
        }
    }
}

/* ---- output --------------------------------------------------------------- */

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

static void gyro_setup(void)
{
    ms_gyro_defaults(&gyro_cfg);
    ms_gyro_init(&gyro);
    ms_tilt_defaults(&tilt_cfg);
    ms_tilt_init(&tilt, 0, 0);
    ms_gyro_cal_begin(&gyro);
    for (int i = 0; i < 2048; i++) {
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
    const char *dir = argc > 1 ? argv[1] : "gp";
    int frames = argc > 2 ? atoi(argv[2]) : 900;
    int closed = 0, hills = 0, bank = 0, noshadow = 0;
    double hscale = 0.0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-gyro")) closed = 1;
        if (!strcmp(argv[i], "--hills")) hills = 1;
        if (!strcmp(argv[i], "--bank")) bank = 1;
        if (!strcmp(argv[i], "--hills2")) hscale = 2.5;   /* amplitude test: 9 px -> 22 px */
        if (!strcmp(argv[i], "--noshadow")) noshadow = 1;
    }
    H_SCALE = hills ? 1.0 : 0.0;
    if (hscale > 0) { hills = 1; H_SCALE = hscale; }
    /* 7, not 34: at the tightest corner (radius 59 px) 34 banks the section by
     * 23 px across an 80 px road, which is 30 degrees. Real circuits bank 3-10,
     * and 23 px of roll also puts the plane's own horizon inside the frame,
     * which is where the first version tore. 7 gives about 5 px, ~7 degrees. */
    BANK_K = bank ? 7.0 : 0.0;
    if (frames <= 0) frames = 900;
    mkdir(dir, 0777);

    memcpy(texbuf, FS_TEX, (size_t)FS_NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(texbuf + (size_t)T_ROAD * MS_R3D_TEXDIM * MS_R3D_TEXDIM,
           FSTA_ROAD, MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(texbuf + (size_t)T_ROAD2 * MS_R3D_TEXDIM * MS_R3D_TEXDIM,
           FSTA_ROAD2, MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(texbuf + (size_t)T_ROAD4 * MS_R3D_TEXDIM * MS_R3D_TEXDIM,
           FSTA_ROAD4, MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(texbuf + (size_t)T_ROAD16 * MS_R3D_TEXDIM * MS_R3D_TEXDIM,
           FSTA_ROAD16, MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(texbuf + (size_t)T_GRASS * MS_R3D_TEXDIM * MS_R3D_TEXDIM,
           FSTA_GRASS, MS_R3D_TEXDIM * MS_R3D_TEXDIM);
    memcpy(pal, FS_PAL, (size_t)FS_NTEX * MS_MAT_N * sizeof(uint16_t));
    memcpy(pal[T_ROAD], FSTA_ROAD_PAL, MS_MAT_N * sizeof(uint16_t));
    memcpy(pal[T_ROAD2], FSTA_ROAD_PAL, MS_MAT_N * sizeof(uint16_t));
    memcpy(pal[T_ROAD4], FSTA_ROAD_PAL, MS_MAT_N * sizeof(uint16_t));
    memcpy(pal[T_ROAD16], FSTA_ROAD_PAL, MS_MAT_N * sizeof(uint16_t));
    memcpy(pal[T_GRASS], FSTA_GRASS_PAL, MS_MAT_N * sizeof(uint16_t));

    gyro_setup();
    speed_profile();

    fog_col = FS_FOG;
    track.n = NCHORD;
    track.c = chords;
    track.tex = T_ROAD;
    track.tex2 = T_ROAD2;
    track.tex4 = T_ROAD4;
    track.tex16 = T_ROAD16;
    track.half = FST_HALF;

    /* The grid is the simulation model and this circuit has no grid walls, so it
     * is empty; it keeps a 1x1 extent because the DDA stops at its edge and an
     * empty field has nothing to stop for. Every wall here is a segment. */
    w.w = 1; w.h = 1;
    w.n_wall = 2;
    w.floor_id = T_GRASS;
    w.ceil_id = 0;
    w.wall_h = MS_FIX(14);
    w.eye_h = MS_FIX((int)EYE);
    w.n_tex = T_NTEX;
    w.tex = texbuf;
    w.pal = &pal[0][0];
    w.n_pal = 16;
    for (int i = 0; i < T_NTEX; i++) w.tex_pal[i] = (uint8_t)i;
    w.n_seg = 2 * (NCHORD / 2);
    w.seg = segs;
    w.track = &track;
    w.sky = FS_SKY;
    w.sky_w = FS_SKY_W;
    w.sky_h = FS_SKY_H;
    w.sky_lo = FS_SKY_LO;
    w.sky_hi = FS_SKY_HI;
    ms_r3d_init(&R, &w);

    ms_cam_t cam;
    ms_cam_init(&cam, MS_R3D_W / 2, MS_R3D_H / 2, 14000);
    ms_r3d_cfg_t cfg = { 96, 400000u, MS_CULL_FADE, MS_FIX(832) };

    char path[512];
    snprintf(path, sizeof path, "%s/stats.csv", dir);
    FILE *csv = fopen(path, "w");
    fprintf(csv, "frame,s,speed,lat,psi_deg,steer_deg,bank_cmd,lap,cols,fill,"
                 "sprite_px,occluded,far_px\n");

    double s = 40.0, v = V_MIN, lat = 0.0, psi = 0.0, hands = 0.0;
    double cam_pitch = 0.0;          /* radians, low-passed slope of the road */
    double lap_t0 = 0.0, lap_best = 1e9;
    int lap = 0;
    double err_max = 0.0, v_lo = 1e9, v_hi = -1e9, lat_max = 0.0;
    long sum_fill = 0, sum_cols = 0, sum_spr = 0, frames_done = 0;
    unsigned long tap = 0;

    for (int f = 0; f < frames; f++) {
        const double dt = 1.0 / FPS;

        /* --- speed: the profile says what the corner allows ---------------- */
        const double vt = speed_at(s);
        const double dv = vt - v;
        const double lim = (dv > 0 ? 420.0 : A_BRAKE) * dt;
        v += (dv > lim ? lim : (dv < -lim ? -lim : dv));
        /* the hill takes and gives speed (PLAT-082): a 5.8 % grade is 55 px/s^2
         * in the same units the tyres are measured in */
        v -= G_PX * grade_at(s) * dt;
        if (v > V_MAX) v = V_MAX;
        if (v < 40.0) v = 40.0;
        s += v * dt;
        if (s >= FST_LEN) {
            s -= FST_LEN;
            lap++;
            const double t = f * dt;
            if (lap > 0 && t - lap_t0 > 1.0 && t - lap_t0 < lap_best) lap_best = t - lap_t0;
            lap_t0 = t;
        }

        /* --- the driver: the road ahead, through pure pursuit -------------- */
        const double k = curvature(s);
        const double b_cmd = drive_bank(s, v, lat, psi);
        const double bc = b_cmd > BANK_MAX ? BANK_MAX
                        : (b_cmd < -BANK_MAX ? -BANK_MAX : b_cmd);

        /* --- the hands, at a speed a hand can move ------------------------- */
        const double a = 1.0 - exp(-HAND_TAU * dt);
        const double prev = hands;
        hands += (bc - hands) * a;
        const double rate_dps = (hands - prev) / dt;

        /* --- the sensor path, in the order a shell runs it ----------------- */
        const int32_t raw[3] = { 120, -80 + (int32_t)(rate_dps * 1000.0), 45 };
        for (int i = 0; i < 17; i++) ms_gyro_sample(&gyro, raw);
        ms_gyro_frame(&gyro, &gyro_cfg, 25000);

        const double rad = hands * M_PI / 180.0;
        const int32_t acc_mg[3] = { (int32_t)(1000.0 * sin(rad)), 0,
                                    (int32_t)(1000.0 * cos(rad)) };
        ms_tilt_step(&tilt, &tilt_cfg, gyro.rate, acc_mg, 17);
        const double measured = (double)tilt.angle[1] / 1000.0;
        const double steer = closed ? hands : measured;

        /* --- the kart: yaw relative to the road ---------------------------- */
        /* the bank leans into the turn: gravity along the tilted surface is a
         * curvature k_bank, the same quantity the driver already subtracted */
        psi += (v * (steer / STEER_G + k_bank(s, v)) - v * k) * dt;
        /* +lat is the LEFT normal and +psi is a heading rotated RIGHT of the
         * tangent, so a positive heading error drifts the kart to the RIGHT,
         * i.e. toward -lat. The first version had this as +v*psi*dt, which was
         * only self-consistent with a driver whose feedback signs were flipped
         * with it; pure pursuit reads world geometry and cannot work in a
         * mirrored frame (docs/58). */
        lat -= v * psi * dt;
        /* The barrier. A demo that can leave the road proves nothing about the
         * road, so a kart that reaches the rail is put back on it and scrubs its
         * heading -- reported, never hidden. */
        const double bedge = HALF - 7.0;
        if (lat > bedge || lat < -bedge) {
            /* The rail redirects the kart along the road: clamp the offset and
             * kill only the part of the heading that points INTO the rail, so a
             * kart brushing the wall keeps the heading that carries it back to
             * the road. Scaling the whole heading by 0.25 whatever its sign held
             * a gently-steering kart against the barrier for the rest of the
             * straight (489 of 900 frames). */
            if (lat > bedge) { lat = bedge;  if (psi < 0) psi = 0; }
            else             { lat = -bedge; if (psi > 0) psi = 0; }
            tap++;
        }

        if (fabs(steer - hands) > err_max) err_max = fabs(steer - hands);
        if (fabs(lat) > lat_max) lat_max = fabs(lat);
        if (v < v_lo) v_lo = v;
        if (v > v_hi) v_hi = v;

        /* --- the camera: on the kart, looking where it points -------------- */
        double cx, cz, yawt, tx, tz, nx, nz;
        track_at(s, &cx, &cz, &yawt);
        track_dir(s, &tx, &tz, &nx, &nz);
        const double px = cx + nx * lat, pz = cz + nz * lat;
        double yaw_f = yawt + psi / (2.0 * M_PI);
        yaw_f -= floor(yaw_f);
        const uint16_t yaw = (uint16_t)(int32_t)lround(yaw_f * 65536.0);
        /* The eye follows the hill it is on: pitch from the slope under the
         * kart, low-passed so a table step does not nod the horizon, and the
         * eye's height is the road surface AT THE KART'S LATERAL OFFSET (the
         * bank), not the centre line's. Roll stays 0: wall columns and the sky
         * row both assume a level horizon (PLAT-081). */
        cam_pitch += (atan(grade_at(s)) - cam_pitch) * (1.0 - exp(-8.0 * dt));
        const uint16_t pitch = (uint16_t)(int32_t)lround(cam_pitch / (2.0 * M_PI) * 65536.0);
        ms_cam_look(&cam, X(px), X(road_h(s, lat) + EYE), X(pz), yaw, pitch);

        build_window(s);

        /* --- the field ----------------------------------------------------- */
        ms_r3d_sprite_t spr[64];
        int n = 0;
        static const double lane[NKART] = { -16.0, 14.0, -2.0 };
        static const uint8_t tx3[NKART] = { T_KRED, T_KBLU, T_TRUCK };
        for (int i = 0; i < NKART; i++) {
            /* anchored to the road, not to the camera: a fixed arc offset from
             * the player that breathes by a pixel per frame is a kart we are
             * gaining on, which is the only thing an opponent needs to do here */
            const double so = s + 60.0 + 95.0 * i + 26.0 * sin(f * 0.013 + i * 2.1);
            double ox, oz, oy;
            track_at(so, &ox, &oz, &oy);
            double otx, otz, onx, onz;
            track_dir(so, &otx, &otz, &onx, &onz);
            const double size = 24.0;
            spr[n].x = X(ox + onx * lane[i]);
            spr[n].y = X(road_h(so, lane[i]) + size * 0.5);
            spr[n].z = X(oz + onz * lane[i]);
            spr[n].size = X(size);
            spr[n].tex = tx3[i];
            spr[n].alpha = 0;
            spr[n].shadow = noshadow ? 0 : 18;
            n++;
        }
        /* Trackside furniture, anchored to the circuit at 90 px intervals so it
         * streams past the eye instead of riding along with it. */
        const long k0 = (long)floor((s - 60.0) / 90.0);
        for (int i = 0; i < NPROP; i++) {
            const long k = k0 + i;
            const double sa = 90.0 * (double)k;
            if (sa < s - 40.0) continue;
            double ox, oz, oy, otx, otz, onx, onz;
            track_at(sa, &ox, &oz, &oy);
            track_dir(sa, &otx, &otz, &onx, &onz);
            const double side = (k & 1) ? 1.0 : -1.0;
            const double off = side * (HALF + 30.0);
            double size;
            uint8_t tex;
            switch ((int)(k % 3 + 3) % 3) {
            case 0: tex = T_PALM; size = 54.0; break;
            case 1: tex = T_LAMP; size = 40.0; break;
            default: tex = T_SIGN; size = 30.0; break;
            }
            spr[n].x = X(ox + onx * off);
            spr[n].y = X(h_at(sa) + size * 0.5);
            spr[n].z = X(oz + onz * off);
            spr[n].size = X(size);
            spr[n].tex = tex;
            spr[n].alpha = 0;
            spr[n].shadow = noshadow ? 0 : 10;
            n++;
        }

        ms_r3d_stat_reset(&R);
        ms_cull_res_t cu;
        ms_r3d_frame(&R, &cam, &cfg, spr, n, fb, fog_col, &cu);

        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
        fprintf(csv, "%d,%.1f,%.0f,%.1f,%.2f,%.2f,%.2f,%d,%u,%u,%u,%u,%.0f\n",
                f, s, v, lat, psi * 180.0 / M_PI, steer, bc, lap,
                R.st.cols, R.st.fill, R.st.sprite_px, R.st.occluded,
                (double)cu.far / 65536.0);
        sum_fill += R.st.fill; sum_cols += R.st.cols;
        sum_spr += R.st.sprite_px; frames_done++;
    }
    fclose(csv);

    printf("%d frames at %.0f Hz (%s steering), %dx%d, lap %d px\n",
           frames, FPS, closed ? "open-loop" : "gyro", MS_R3D_W, MS_R3D_H, FST_LEN);
    printf("speed      %.0f .. %.0f px/s (%.0f px/s mean at %.0f Hz)\n",
           v_lo, v_hi, (double)FST_LEN / (frames / FPS), FPS);
    printf("laps       %d, best %.2f s%s\n", lap, lap_best < 1e8 ? lap_best : 0.0,
           lap_best < 1e8 ? "" : " (none completed)");
    printf("line       worst lateral %.1f px of %.0f available, %lu barrier taps\n",
           lat_max, HALF, tap);
    printf("gyro       worst tracking error %.2f deg\n", err_max);
    printf("per frame  %ld wall cols, fill %ld px (%.0f%%)\n",
           sum_cols / (long)frames_done, sum_fill / (long)frames_done,
           100.0 * (double)sum_fill / (double)frames_done / (MS_R3D_W * MS_R3D_H));
    printf("           %ld sprite px\n", sum_spr / (long)frames_done);
    return 0;
}
