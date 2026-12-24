/* SPDX-License-Identifier: Apache-2.0 */
/* tools/aim_demo.c — the shooter aim model, drawn (PLAT-062, docs/60).
 *
 * Four panels on a 320x240 screen, one frame at a time:
 *
 *   A (top left)    the encoder knob. The amber pointer is where the knob has
 *                   clicked to; the cyan pointer is where the view actually is.
 *                   The gap between them is the debt the ramp is paying off.
 *   B (top right)   a circular spirit level: the bubble is the wrist angle,
 *                   integrated from the gyro rate — the fine aim, which stays
 *                   near the centre while the knob is being turned.
 *   C (bottom left) the view direction as a compass needle (white) with the
 *                   knob's commanded direction behind it (amber).
 *   D (bottom right) the last 154 frames of the turn in md/frame: encoder step
 *                   (amber), total the view moved (white), gyro delta (green).
 *
 *   ./aim_demo out/ [frames]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>              /* _mkdir takes one argument on Windows */
#define mkdir(d, m) _mkdir(d)
#endif
#include "mosaic/ms_aim.h"

#define W 320
#define H 240
#define TRACE_N 154
#define TRACE_MD 6000.0

static uint16_t fb[W * H];

static uint16_t col(int r, int g, int b)
{
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
static void put(int x, int y, uint16_t c)
{
    if ((unsigned)x < W && (unsigned)y < H) fb[y * W + x] = c;
}
static void fill(int x0, int y0, int x1, int y1, uint16_t c)
{
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(x, y, c);
}
static void line(int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void ring(int cx, int cy, int r, uint16_t c)
{
    for (int a = 0; a < 360; a++) {
        double t = a * M_PI / 180.0;
        put(cx + (int)lround(r * sin(t)), cy - (int)lround(r * cos(t)), c);
    }
}
static void disc(int cx, int cy, int r, uint16_t c)
{
    for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) {
        int dx = x - cx, dy = y - cy;
        if (dx * dx + dy * dy <= r * r) put(x, y, c);
    }
}
/* a pointer from (cx,cy): 0 deg = up, clockwise positive */
static void needle(int cx, int cy, double deg, int r0, int r1, uint16_t c)
{
    double t = deg * M_PI / 180.0;
    line(cx + (int)lround(r0 * sin(t)), cy - (int)lround(r0 * cos(t)),
         cx + (int)lround(r1 * sin(t)), cy - (int)lround(r1 * cos(t)), c);
}
static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        uint16_t c = fb[i];
        unsigned char px[3] = { (unsigned char)(((c >> 11) & 31) * 255 / 31),
                                (unsigned char)(((c >> 5) & 63) * 255 / 63),
                                (unsigned char)((c & 31) * 255 / 31) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}
static int ym(int v)
{
    int y = 180 - (int)lround((double)v * 50.0 / TRACE_MD);
    if (y < 122) y = 122;
    if (y > 238) y = 238;
    return y;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "out";
    int nf = argc > 2 ? atoi(argv[2]) : 480;
    mkdir(dir, 0777);

    const uint16_t BG = col(10, 14, 24), PAN = col(34, 46, 66), DIM = col(62, 82, 108),
                   TICK = col(96, 120, 150), AMB = col(255, 180, 40), CYN = col(70, 215, 255),
                   GRN = col(120, 255, 140), WHT = col(235, 240, 248), GRD = col(22, 30, 44);

    ms_aim_cfg_t c; ms_aim_defaults(&c);
    ms_aim_t a; ms_aim_init(&a, 0);

    int32_t knob_det = 0;
    double tilt_yaw = 0.0, tilt_pitch = 0.0;
    int16_t ht[TRACE_N], he[TRACE_N], hg[TRACE_N];
    memset(ht, 0, sizeof ht); memset(he, 0, sizeof he); memset(hg, 0, sizeof hg);
    int32_t peak_turn = 0, peak_step = 0, prev = 0; int bad = 0;
    int settle_from = -1, settle_at = -1;
    char path[512];

    for (int f = 0; f < nf; f++) {
        ms_aim_in_t in; memset(&in, 0, sizeof in);

        /* --- scripted wrist and knob ---------------------------------------- */
        int32_t g = 0;
        if (f < 45) g = (f & 1) ? 240 : -240;                                  /* sub-deadband */
        else if (f < 135) { double p = (f - 45) / 90.0; g = (int32_t)lround(15000.0 * sin(M_PI * p)); }
        else if (f >= 380 && f < 440) { double p = (f - 380) / 60.0; g = (int32_t)lround(6000.0 * sin(M_PI * p)); }
        in.gyro_mdps = g;

        int det = 0;
        if (f == 120) det = 1;                                                 /* one click      */
        if (f == 180 || f == 182 || f == 184 || f == 186) det = 1;             /* a four-click flick */
        if (f == 250 || f == 252 || f == 254) det = -1;                        /* three back     */
        if (f >= 310 && f < 318) det = 1;                                      /* eight-click crank */
        in.enc_delta = (int16_t)det;
        knob_det += det;

        int32_t debt0 = a.enc_debt_md;
        int32_t add = det * c.detent_md;
        int32_t turn = ms_aim_step(&a, &c, &in);
        int32_t enc_part = debt0 + add - a.enc_debt_md;
        int32_t gyro_part = turn - enc_part;

        tilt_yaw += g / 60000.0;
        tilt_pitch += g * 0.45 / 60000.0;

        if (abs(turn) > peak_turn) peak_turn = abs(turn);
        if (abs(enc_part) > peak_step) peak_step = abs(enc_part);
        if (f > 0 && abs(enc_part - prev) > c.enc_accel_md) {
            bad++;
            if (bad <= 6) printf("  dip at f=%d: encoder step %d md, previous %d md\n",
                                 f, (int)enc_part, (int)prev);
        }
        prev = enc_part;
        if (f == 120) settle_from = f;
        if (settle_from >= 0 && settle_at < 0 && f > settle_from &&
            a.enc_debt_md == 0 && a.enc_step_md == 0) settle_at = f;

        memmove(ht, ht + 1, (TRACE_N - 1) * sizeof ht[0]); ht[TRACE_N - 1] = (int16_t)turn;
        memmove(he, he + 1, (TRACE_N - 1) * sizeof he[0]); he[TRACE_N - 1] = (int16_t)enc_part;
        memmove(hg, hg + 1, (TRACE_N - 1) * sizeof hg[0]); hg[TRACE_N - 1] = (int16_t)gyro_part;

        /* --- draw ---------------------------------------------------------- */
        for (int i = 0; i < W * H; i++) fb[i] = BG;
        line(0, 119, W - 1, 119, PAN);
        line(159, 0, 159, H - 1, PAN);

        { /* A: the knob and where the view is */
            int cx = 80, cy = 60;
            ring(cx, cy, 46, DIM);
            for (int i = 0; i < 24; i++) {
                int len = (i % 4 == 0) ? 12 : 7;
                needle(cx, cy, i * 15.0, 46 - len, 46, TICK);
            }
            needle(cx, cy, knob_det * 15.0, 6, 40, AMB);
            needle(cx, cy, a.yaw / 400.0, 6, 40, CYN);
            disc(cx, cy, 3, DIM);
        }
        { /* B: the spirit level — the wrist angle from the gyro */
            int cx = 240, cy = 60;
            ring(cx, cy, 46, DIM);
            ring(cx, cy, 12, GRD);
            line(cx - 40, cy, cx + 40, cy, GRD);
            line(cx, cy - 40, cx, cy + 40, GRD);
            double bx = tilt_yaw * 2.2, by = tilt_pitch * 2.2;
            if (bx >  28) bx =  28; if (bx < -28) bx = -28;
            if (by >  28) by =  28; if (by < -28) by = -28;
            disc(cx + (int)lround(bx), cy + (int)lround(by), 11, GRN);
            disc(cx + (int)lround(bx) - 3, cy + (int)lround(by) - 3, 2, WHT);
        }
        { /* C: the view direction and the commanded direction */
            int cx = 80, cy = 180;
            ring(cx, cy, 46, DIM);
            for (int i = 0; i < 12; i++) needle(cx, cy, i * 30.0, 40, 46, TICK);
            needle(cx, cy, (a.yaw + a.enc_debt_md) / 1000.0, 4, 34, AMB);
            needle(cx, cy, a.yaw / 1000.0, 4, 42, WHT);
            disc(cx, cy, 3, DIM);
        }
        { /* D: the last 154 frames of the turn */
            int x0 = 162;
            line(x0, 180, x0 + TRACE_N - 1, 180, GRD);
            for (int i = 1; i < TRACE_N; i++) {
                line(x0 + i - 1, ym(ht[i - 1]), x0 + i, ym(ht[i]), WHT);
                line(x0 + i - 1, ym(he[i - 1]), x0 + i, ym(he[i]), AMB);
                line(x0 + i - 1, ym(hg[i - 1]), x0 + i, ym(hg[i]), GRN);
            }
        }

        snprintf(path, sizeof path, "%s/f%04d.ppm", dir, f);
        write_ppm(path);
    }

    printf("aim_demo: %d frames, %dx%d\n", nf, W, H);
    printf("  knob: %d clicks -> knob pointer %.0f deg, view %.1f deg, final yaw %d md, debt %d md\n",
           (int)knob_det, knob_det * 15.0, a.yaw / 1000.0, (int)a.yaw, (int)a.enc_debt_md);
    printf("  peak encoder step %d md/frame, peak total %d md/frame (cap %d)\n",
           (int)peak_step, (int)peak_turn, (int)c.enc_max_md);
    printf("  frames whose encoder step changed by more than enc_accel_md (%d md): %d\n",
           (int)c.enc_accel_md, bad);
    printf("  single click at frame 120: debt cleared after %d frames\n",
           settle_at > 0 ? settle_at - settle_from : -1);
    printf("  tilt: yaw %.2f deg, pitch %.2f deg (integrated gyro)\n", tilt_yaw, tilt_pitch);
    return 0;
}
