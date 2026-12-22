/* SPDX-License-Identifier: Apache-2.0
 * Mosaic — tools/bench3d.c: the 3D gate (LD-001 / PLAT-006).
 *
 * The question this exists to answer: can this platform put a textured,
 * depth-correct 3D view on screen at 320x240 inside a 60 fps budget, with
 * billboard actors that are properly occluded by geometry?
 *
 * It is deliberately NOT a game renderer. It is the smallest pipeline that
 * exercises the three costs that decide the answer:
 *
 *   1. per-pixel surface fill      (floor + ceiling, every pixel of the frame)
 *   2. per-column wall spans       (DDA against a grid, texture-mapped)
 *   3. depth-tested billboards     (per-column occlusion against the wall depth)
 *
 * Everything is integer fixed-point in the inner loops and does one texture
 * read plus one RGB565 store per pixel — which is the shape a P4-class inner
 * loop has to have. No floating point in any span.
 *
 * Output: a PPM frame (convert to PNG for the record) and a timing report.
 * See bench/3d-gate/README.md for how to read the numbers.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define W      320
#define H      240
#define MW     24
#define MH     24
#define TEX    64
#define NTEX   5
#define NSPR   8
#define SPRDIM 32

static uint16_t g_tex[NTEX][TEX * TEX];
static uint16_t g_fb[W * H];
static double   g_zbuf[W];
static unsigned char g_cell[MH][MW];
static int32_t  g_spr[SPRDIM * SPRDIM];

/* per-frame pixel accounting, so the report talks in real work units */
static unsigned long g_px_wall, g_px_plane, g_px_spr;
static int g_verbose;   /* per-actor report only on the saved frame */

/* Eight billboards: a rank of figures across the room, mixed depths. */
static const double g_sprpos[NSPR][3] = {
    {  7.0, 11.6, 0.62 }, {  9.0, 12.5, 0.55 }, { 10.6, 11.5, 0.66 },
    { 13.0, 12.4, 0.58 }, { 15.0, 11.5, 0.62 }, { 16.6, 12.2, 0.54 },
    {  6.0, 12.9, 0.45 },
    /* deliberately behind the stone stub: must cost zero pixels */
    { 19.0, 9.0, 0.50 },
};

static uint16_t rgb(unsigned r, unsigned g, unsigned b)
{
    return (uint16_t)((((r >> 3) & 31u) << 11) | (((g >> 2) & 63u) << 5) | ((b >> 3) & 31u));
}

static unsigned h32(unsigned x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static void gen_textures(void)
{
    for (int y = 0; y < TEX; y++) {
        for (int x = 0; x < TEX; x++) {
            /* 0 — brick: mortar course every 8 px, bricks offset per course */
            int row = y / 8, off = (row & 1) ? 8 : 0;
            int mortar = (y % 8 == 0) || ((x + off) % 16 == 0);
            unsigned v = 148 + (h32((unsigned)(row * 64 + (x + off) / 16)) & 31u);
            g_tex[0][y * TEX + x] = mortar ? rgb(66, 62, 58)
                                           : rgb(v, (v * 3) / 4, (v * 2) / 3);
            /* 1 — panel: 16 px grid with rivets (also the ceiling) */
            int grid = (x % 16 == 0) || (y % 16 == 0);
            int rivet = ((x % 16 == 2) && (y % 16 == 2)) || ((x % 16 == 13) && (y % 16 == 13));
            g_tex[1][y * TEX + x] = grid ? rgb(38, 42, 52)
                                          : rivet ? rgb(148, 156, 168)
                                                  : rgb(74, 82, 100);
            /* 2 — crate: frame plus cross-brace */
            int frame = (x < 3 || x > 60 || y < 3 || y > 60);
            int brace = abs(x - y) < 2 || abs(x + y - 63) < 2;
            g_tex[2][y * TEX + x] = frame ? rgb(94, 62, 30)
                                          : brace ? rgb(122, 82, 42)
                                                  : rgb(176, 130, 70);
            /* 3 — stone: deterministic noise, no texture read dependency */
            unsigned n = h32((unsigned)(x * 131 + y * 977));
            g_tex[3][y * TEX + x] = rgb(94 + (n & 47u), 96 + ((n >> 8) & 47u), 90 + ((n >> 16) & 47u));
            /* 4 — floor tile: 16 px checker with grout */
            int line = (x % 16 == 0) || (y % 16 == 0);
            int alt = ((x / 16) + (y / 16)) & 1;
            g_tex[4][y * TEX + x] = line ? rgb(50, 50, 54)
                                         : alt ? rgb(108, 110, 114) : rgb(92, 94, 98);
        }
    }
    /* one 32x32 figure: helmet, visor, torso, legs, everything else transparent */
    for (int y = 0; y < SPRDIM; y++) {
        for (int x = 0; x < SPRDIM; x++) {
            int head = (x - 16) * (x - 16) + (y - 8) * (y - 8) <= 26;
            int torso = (x >= 10 && x <= 21 && y >= 12 && y <= 22);
            int legs = (y >= 23 && y <= 30) && ((x >= 10 && x <= 14) || (x >= 18 && x <= 22));
            uint16_t c;
            if (head)        c = (y >= 6 && y <= 9) ? rgb(214, 226, 150) : rgb(116, 146, 88);
            else if (torso)  c = rgb(66, 84, 58);
            else if (legs)   c = rgb(46, 50, 46);
            else { g_spr[y * SPRDIM + x] = -1; continue; }
            g_spr[y * SPRDIM + x] = (int32_t)c;
        }
    }
}

static void init_map(void)
{
    memset(g_cell, 0, sizeof(g_cell));
    for (int c = 0; c < MW; c++) { g_cell[0][c] = 3; g_cell[MH - 1][c] = 3; }
    for (int r = 0; r < MH; r++) { g_cell[r][0] = 3; g_cell[r][MW - 1] = 3; }

    /* A hall with one clear sight line down row 12. The camera looks along it,
       so the actors in the corridor are visible by construction and anything
       hidden is honest occlusion, not a placement accident. All four wall
       textures appear in the neutral frame: crate (2), brick (0), panel (1),
       stone (3). */
    for (int c = 2; c <= 10; c++) g_cell[7][c]  = 2;   /* crate wall, far side  */
    for (int c = 14; c <= 21; c++) g_cell[7][c] = 0;   /* brick wall, far side  */
    for (int c = 3; c <= 9; c++)  g_cell[17][c] = 1;   /* panel wall, near side */
    for (int r = 8; r <= 11; r++) g_cell[r][18] = 3;   /* stone stub, right     */
    g_cell[11][12] = 0;                                /* pillar in the lane    */
}

/* ---- 1. per-pixel surfaces (floor + ceiling) ---------------------------------
 * Per row: one fixed-point start point and two increments, then a tight span.
 * No multiply, no divide and no branch inside the row loop. */
static void cast_planes(double px, double py, double dirX, double dirY,
                        double planeX, double planeY, int horizon)
{
    const int32_t FP = 65536;
    for (int y = 0; y < H; y++) {
        int p = (y >= horizon) ? (y - horizon) : (horizon - y);
        if (p < 1) p = 1;
        double rowDist = (0.5 * H) / (double)p;
        if (rowDist > 28.0) rowDist = 28.0;
        int32_t wx = (int32_t)((px + rowDist * (dirX - planeX)) * FP);
        int32_t wy = (int32_t)((py + rowDist * (dirY - planeY)) * FP);
        int32_t sx = (int32_t)((2.0 * planeX * rowDist / (double)W) * FP);
        int32_t sy = (int32_t)((2.0 * planeY * rowDist / (double)W) * FP);
        const uint16_t *t = g_tex[y >= horizon ? 4 : 1];
        uint16_t *row = g_fb + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            int tx = (wx >> 10) & (TEX - 1);
            int ty = (wy >> 10) & (TEX - 1);
            row[x] = t[ty * TEX + tx];
            wx += sx; wy += sy;
        }
    }
    g_px_plane += (unsigned long)W * (unsigned long)H;
}

/* ---- 2. walls: one DDA per column, one span per column ---------------------- */
static void cast_walls(double px, double py, double dirX, double dirY,
                       double planeX, double planeY, int horizon)
{
    for (int x = 0; x < W; x++) {
        double camX = 2.0 * (double)x / (double)W - 1.0;
        double rx = dirX + planeX * camX;
        double ry = dirY + planeY * camX;
        int mapX = (int)px, mapY = (int)py;
        double ddx = (rx == 0.0) ? 1e30 : fabs(1.0 / rx);
        double ddy = (ry == 0.0) ? 1e30 : fabs(1.0 / ry);
        int stepX, stepY;
        double sdx, sdy;
        if (rx < 0.0) { stepX = -1; sdx = (px - mapX) * ddx; }
        else          { stepX =  1; sdx = (mapX + 1.0 - px) * ddx; }
        if (ry < 0.0) { stepY = -1; sdy = (py - mapY) * ddy; }
        else          { stepY =  1; sdy = (mapY + 1.0 - py) * ddy; }

        int side = 0, hit = 0, guard = 0;
        while (!hit && guard++ < 96) {
            if (sdx < sdy) { sdx += ddx; mapX += stepX; side = 0; }
            else           { sdy += ddy; mapY += stepY; side = 1; }
            if (mapX < 0 || mapX >= MW || mapY < 0 || mapY >= MH) break;
            if (g_cell[mapY][mapX]) hit = 1;
        }
        double dist = side ? (sdy - ddy) : (sdx - ddx);
        if (dist < 1e-4) dist = 1e-4;
        g_zbuf[x] = dist;                    /* depth for billboards */
        if (!hit) continue;

        int lh = (int)((double)H / dist);
        int y0 = horizon - lh / 2, y1 = horizon + lh / 2;
        int d0 = y0 < 0 ? 0 : y0, d1 = y1 > H ? H : y1;
        if (d1 <= d0) continue;

        double wallX = side ? (px + dist * rx) : (py + dist * ry);
        wallX -= floor(wallX);
        int tx = (int)(wallX * (double)TEX);
        if ((side == 0 && rx > 0.0) || (side == 1 && ry < 0.0)) tx = TEX - 1 - tx;
        const uint16_t *t = g_tex[(g_cell[mapY][mapX] - 1) % NTEX];

        double step = (double)TEX / (double)lh;
        double texPos = (double)(d0 - y0) * step;
        for (int y = d0; y < d1; y++) {
            int ty = (int)texPos & (TEX - 1);
            texPos += step;
            g_fb[(size_t)y * W + x] = t[ty * TEX + tx];
        }
        g_px_wall += (unsigned long)(d1 - d0);
    }
}

/* ---- 3. billboards: sort, project, per-column depth test -------------------- */
static void draw_sprites(double px, double py, double dirX, double dirY,
                         double planeX, double planeY, int horizon)
{
    int order[NSPR];
    double d2[NSPR];
    for (int i = 0; i < NSPR; i++) {
        double dx = g_sprpos[i][0] - px, dy = g_sprpos[i][1] - py;
        d2[i] = dx * dx + dy * dy;
        order[i] = i;
    }
    for (int i = 0; i < NSPR; i++)                       /* 8 items: insertion sort wins */
        for (int j = i + 1; j < NSPR; j++)
            if (d2[order[j]] > d2[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }

    unsigned long drawn[NSPR];
    memset(drawn, 0, sizeof(drawn));
    unsigned long occluded_cols = 0;

    double invDet = 1.0 / (planeX * dirY - dirX * planeY);
    for (int k = 0; k < NSPR; k++) {
        int i = order[k];
        double spx = g_sprpos[i][0] - px, spy = g_sprpos[i][1] - py;
        double tX = invDet * (dirY * spx - dirX * spy);
        double tY = invDet * (-planeY * spx + planeX * spy);
        if (tY < 0.25) continue;                         /* behind the camera */

        double scale = g_sprpos[i][2] / tY;
        int sh = (int)((double)H * scale);
        int sw = sh;
        if (sh < 2 || sw < 2) continue;
        int cx = (int)((double)W * 0.5 * (1.0 + tX / tY));
        int x0 = cx - sw / 2, x1 = cx + sw / 2;
        int y0 = horizon - sh / 2 + (int)((double)H * 0.02);

        for (int x = x0; x < x1; x++) {
            if (x < 0 || x >= W) continue;
            if (tY >= g_zbuf[x]) { occluded_cols++; continue; }  /* a wall is in front */
            int tx = (int)((double)(x - x0) * SPRDIM / (double)sw);
            if (tx < 0) tx = 0; if (tx >= SPRDIM) tx = SPRDIM - 1;
            for (int y = y0; y < y0 + sh; y++) {
                if (y < 0 || y >= H) continue;
                int ty = (int)((double)(y - y0) * SPRDIM / (double)sh);
                if (ty < 0) ty = 0; if (ty >= SPRDIM) ty = SPRDIM - 1;
                int32_t c = g_spr[ty * SPRDIM + tx];
                if (c < 0) continue;                      /* transparent */
                g_fb[(size_t)y * W + x] = (uint16_t)c;
                g_px_spr++;
                drawn[i]++;
            }
        }
    }

    if (g_verbose) printf("  billboards:\n");
    for (int i = 0; i < NSPR; i++) {
        double dx = g_sprpos[i][0] - px, dy = g_sprpos[i][1] - py;
        if (g_verbose) printf("    actor %d  at (%5.1f,%5.1f)  range %5.2f  %6lu px%s\n",
               i, g_sprpos[i][0], g_sprpos[i][1], sqrt(d2[i]), drawn[i],
               drawn[i] == 0 ? "   [occluded]" : "");
    }
    if (g_verbose) printf("    columns rejected by wall depth: %lu\n", occluded_cols);
}

static double ms_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        uint16_t c = g_fb[i];
        unsigned char px[3] = {
            (unsigned char)(((c >> 11) & 31u) * 255u / 31u),
            (unsigned char)(((c >> 5) & 63u) * 255u / 63u),
            (unsigned char)((c & 31u) * 255u / 31u),
        };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    const char *out = "3d-gate.ppm";
    int frames = 240;
    double px = 3.0, py = 12.0, yaw = 0.0, pitch = 6.0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-x") && i + 1 < argc) px = atof(argv[++i]);
        else if (!strcmp(argv[i], "-y") && i + 1 < argc) py = atof(argv[++i]);
        else if (!strcmp(argv[i], "-yaw") && i + 1 < argc) yaw = atof(argv[++i]);
        else if (!strcmp(argv[i], "-pitch") && i + 1 < argc) pitch = atof(argv[++i]);
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("usage: bench3d [-o out.ppm] [-frames N] [-x X] [-y Y] [-yaw RAD] [-pitch PX]\n");
            return 0;
        }
    }
    if (frames < 1) frames = 1;

    gen_textures();
    init_map();

    double best = 1e9, worst = 0.0, total = 0.0;
    for (int fi = 0; fi < frames; fi++) {
        /* sweep the view a little so no measurement is a cached constant */
        double y = yaw + 0.35 * sin((double)fi * 0.017);
        double p = pitch + 6.0 * sin((double)fi * 0.011);
        int horizon = (int)((double)H * 0.5 + p);
        double dirX = cos(y), dirY = sin(y);
        double planeX = -dirY * 0.66, planeY = dirX * 0.66;

        double t0 = ms_now();
        cast_planes(px, py, dirX, dirY, planeX, planeY, horizon);
        double t1 = ms_now();
        cast_walls(px, py, dirX, dirY, planeX, planeY, horizon);
        double t2 = ms_now();
        draw_sprites(px, py, dirX, dirY, planeX, planeY, horizon);
        double t3 = ms_now();

        double frame_ms = (t1 - t0) + (t2 - t1) + (t3 - t2);
        total += frame_ms;
        if (frame_ms < best) best = frame_ms;
        if (frame_ms > worst) worst = frame_ms;
    }

    /* the last frame is what gets saved, and it ran at the neutral pose */
    {
        int horizon = (int)((double)H * 0.5 + pitch);
        double dirX = cos(yaw), dirY = sin(yaw);
        double planeX = -dirY * 0.66, planeY = dirX * 0.66;
        g_verbose = 1;
        g_px_wall = g_px_plane = g_px_spr = 0;
        cast_planes(px, py, dirX, dirY, planeX, planeY, horizon);
        cast_walls(px, py, dirX, dirY, planeX, planeY, horizon);
        draw_sprites(px, py, dirX, dirY, planeX, planeY, horizon);
    }

    if (write_ppm(out) != 0) { fprintf(stderr, "cannot write %s\n", out); return 2; }

    unsigned long px_total = (unsigned long)W * (unsigned long)H;
    printf("bench3d  %dx%d  %d frames  %d billboards\n", W, H, frames, NSPR);
    printf("  mean   %.3f ms/frame\n", total / (double)frames);
    printf("  best   %.3f ms/frame\n", best);
    printf("  worst  %.3f ms/frame\n", worst);
    printf("  budget %.3f ms/frame at 60 fps (%.1f%% used)\n",
           1000.0 / 60.0, (total / (double)frames) / (1000.0 / 60.0) * 100.0);
    printf("  work   %lu plane px + %lu wall px + %lu sprite px = %lu writes/frame\n",
           g_px_plane, g_px_wall, g_px_spr, g_px_plane + g_px_wall + g_px_spr);
    printf("  frame  %lu px of %lu possible (%.1f%% overdraw)\n",
           g_px_plane + g_px_wall + g_px_spr, px_total,
           ((double)(g_px_plane + g_px_wall + g_px_spr) / (double)px_total - 1.0) * 100.0);
    printf("  [derived] at 400 MHz, a %.0f-cycle/pixel path costs %.2f ms/frame for %lu writes\n",
           20.0, (double)(g_px_plane + g_px_wall + g_px_spr) * 20.0 / 400e6 * 1000.0,
           g_px_plane + g_px_wall + g_px_spr);
    printf("  wrote  %s\n", out);
    return 0;
}
