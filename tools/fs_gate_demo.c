/* SPDX-License-Identifier: Apache-2.0 */
/* fs_gate_demo — PLAT-065 + PLAT-066: Full Send's gate picture.
 *
 * One 320x240 frame, 60 fps: a perspective ground plane drawn through the PPU's
 * affine mode from per-scanline rows (ms_ground_rows), and seven opponents at
 * seven depths, each scaled by ms_oam_depth_zoom (PLAT-066) — no matrix slot
 * spent on any of them. The camera drives forward (cam_v advances), the seven
 * karts come toward it at their own speeds and wrap back to the distance.
 *
 *   fs_gate_demo <outdir> [frames]
 *
 * Prints the fill numbers the ledger asks for: background pixels scanned per
 * frame (deterministic, from the PPU's own counters) and host wall time per
 * frame (advisory: that is the machine, not the console). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "mosaic/ms_render.h"

#define W 320
#define H 240
#define HORIZON 96
#define MAPW 32
#define MAPH 32
#define NSPR 7

static uint16_t fb[W * H];
static ms_affine_row_t rows[H];
static uint8_t gt4[8 * 32];          /* ground tiles: 0 empty, 1 grass, 2 road, 3 kerb, 4 stripe */
static uint16_t gmap[MAPW * MAPH];
static uint8_t ktiles[4 * 32];       /* kart sprite: 16x16 = 2x2 tiles, 4bpp */

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

static void px4(uint8_t *t, int x, int y, int v)
{
    uint8_t *row = t + y * 4;
    if (x & 1) row[x >> 1] = (uint8_t)((row[x >> 1] & 0x0F) | ((v & 15) << 4));
    else       row[x >> 1] = (uint8_t)((row[x >> 1] & 0xF0) | (v & 15));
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

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "fsframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 240;
    char path[512];

    /* ---- ground tiles -------------------------------------------------- */
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        px4(gt4 + 1 * 32, x, y, (x == 0 || y == 0) ? 2 : 1);            /* grass, edge darker */
        px4(gt4 + 2 * 32, x, y, 2);                                       /* road */
        px4(gt4 + 3 * 32, x, y, (y < 2) ? 3 : 2);                         /* kerb */
        px4(gt4 + 4 * 32, x, y, ((x / 2 + y / 2) & 1) ? 3 : 2);          /* road stripe */
    }
    /* a straight road: columns 13..18 are road, kerbs at 12 and 19, the rest
     * grass with a checker so the forward motion has something to read */
    for (int ty = 0; ty < MAPH; ty++)
        for (int tx = 0; tx < MAPW; tx++) {
            uint16_t e;
            if (tx == 12 || tx == 19) e = 3;
            else if (tx >= 13 && tx <= 18) e = (ty & 1) ? 4 : 2;
            else e = ((tx + ty) & 1) ? 1 : 0;
            gmap[ty * MAPW + tx] = e;
        }

    /* ---- kart sprite: 16x16, 2x2 tiles, 4bpp --------------------------- */
    memset(ktiles, 0, sizeof ktiles);
    for (int ty = 0; ty < 2; ty++)
        for (int tx = 0; tx < 2; tx++)
            for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
                const int px = tx * 8 + x, py = ty * 8 + y;
                int v = 0;
                if (py >= 2 && py <= 13 && px >= 1 && px <= 14) v = 5;        /* body */
                if (py >= 5 && py <= 8 && px >= 4 && px <= 11) v = 6;         /* glass */
                if ((py >= 11 && py <= 14) && (px <= 3 || px >= 12)) v = 7;   /* wheels */
                if (px == 1 || px == 14) v = 8;                                /* edge */
                px4(ktiles + (ty * 2 + tx) * 32, x, y, v);
            }

    static ms_ppu_t ppu;
    ms_ppu_reset(&ppu, MS_MODE_AFFINE, W, H);
    ppu.fx.backdrop = col(8, 14, 26);              /* sky */
    ppu.pal_bg[1] = col(8, 20, 10);                /* grass */
    ppu.pal_bg[2] = col(16, 16, 18);               /* road */
    ppu.pal_bg[3] = col(31, 28, 20);               /* kerb */
    ppu.pal_bg[4] = col(30, 24, 12);               /* stripe */
    /* kart colours live in sprite slot 1 (pal_slot 1 -> indices 16..31) */
    ppu.pal_spr[16 + 5] = col(31, 6, 6);
    ppu.pal_spr[16 + 6] = col(10, 18, 30);
    ppu.pal_spr[16 + 7] = col(3, 3, 4);
    ppu.pal_spr[16 + 8] = col(30, 30, 28);

    ms_bg_t *g = &ppu.bg[0];
    g->tiles = gt4; g->map = gmap; g->bpp = 4;
    g->map_w = MAPW; g->map_h = MAPH;
    g->enabled = 1; g->priority = 2;

    const ms_fix focal = 160 << 16, eye = 26 << 16;
    const ms_fix cam_u = (16 * 8) << 16;           /* middle of the road, texels */
    ms_fix cam_v = 0;

    /* seven opponents: depth in px (16.16), lane offset in px (16.16), speed */
    static const ms_fix z0[NSPR] = { 110 << 16, 150 << 16, 190 << 16, 230 << 16, 270 << 16, 310 << 16, 350 << 16 };
    static const ms_fix lane[NSPR] = { -24 << 16, 10 << 16, 30 << 16, -8 << 16, 24 << 16, -30 << 16, 4 << 16 };
    static const int vstep[NSPR] = { 4, 3, 2, 3, 1, 2, 1 };
    ms_fix z[NSPR];
    for (int i = 0; i < NSPR; i++) z[i] = z0[i];

    double t0 = now_ms();
    for (int f = 0; f < nframes; f++) {
        cam_v += 6 << 16;                          /* the camera drives forward */
        ms_ground_rows(rows, H, HORIZON, focal, eye, cam_u, cam_v, 1 << 16, 0);
        g->aff_rows = rows;

        ppu.oam_count = 0;
        for (int i = 0; i < NSPR; i++) {
            z[i] -= vstep[i] << 16;                /* toward the camera */
            if (z[i] < (70 << 16)) z[i] += (300 << 16);
            /* ground contact point: screen y = horizon + eye*focal/z */
            const int64_t cy_q16 = (((int64_t)eye * focal) / z[i]);     /* q16 px below? -> q16 */
            const int sy = HORIZON + (int)(cy_q16 >> 16);
            /* lateral: screen cx = lane * focal / z  (q16) */
            const int64_t cx_q16 = (((int64_t)lane[i] * focal) / z[i]);
            const int sx = W / 2 + (int)(cx_q16 >> 16);
            ms_oam_t *o = &ppu.oam[ppu.oam_count++];
            memset(o, 0, sizeof *o);
            o->w = 16; o->h = 16; o->bpp = 4; o->pal_slot = 1;
            o->priority = 1; o->affine = -1; o->tiles = ktiles;
            o->x = (int16_t)(sx - 8);
            o->y = (int16_t)(sy - 16);              /* wheels on the contact line */
            ms_oam_depth_zoom(o, z[i], focal);      /* PLAT-066: the depth scale */
        }
        ppu.stat_bg_px = ppu.stat_spr_tests = ppu.stat_spr_hits = ppu.stat_rows = 0;
        ms_ppu_render(&ppu, fb);
        snprintf(path, sizeof path, "%s/f%04d.ppm", out, f);
        write_ppm(path);
    }
    const double ms_total = now_ms() - t0;

    /* one summary frame: the same picture the last PPM holds */
    printf("fs_gate_demo: %d frames, %dx%d, affine mode\n", nframes, W, H);
    printf("  ground: per-scanline affine rows, horizon row %d, eye %d px, focal %d px, cam_v %.1f px\n",
           HORIZON, (int)(eye >> 16), (int)(focal >> 16), (double)cam_v / 65536.0);
    printf("  opponents: %d, depths %.0f..%.0f px at the end, zoom via ms_oam_depth_zoom (0 matrix slots)\n",
           NSPR, (double)z[0] / 65536.0, (double)z[NSPR - 1] / 65536.0);
    printf("  fill (PPU counters, deterministic): bg %u px/frame, sprite tests %u, sprite hits %u, rows %u\n",
           ppu.stat_bg_px, ppu.stat_spr_tests, ppu.stat_spr_hits, ppu.stat_rows);
    printf("  host wall time, advisory only: %.3f ms/frame (%d frames in %.1f ms)\n",
           ms_total / (double)nframes, nframes, ms_total);
    return 0;
}
