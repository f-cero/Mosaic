/* SPDX-License-Identifier: Apache-2.0 */
/* parallax_demo — PLAT-028 (docs/64): two BG layers on one camera. bg[1] is a
 * far ridge line and clouds at half speed (par 0.5, 128/256), bg[0] is the
 * ground and trees at 1:1 (par 1.0, 256/256). The camera pans right 2 px a
 * frame. 320x240 PPM frames, 60 fps.
 *
 *   parallax_demo <outdir> [frames] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mosaic/ms_render.h"

#define W 320
#define H 240
#define MW 64
#define MH 32

static uint16_t fb[W * H];
static uint8_t far_tiles[4 * 32], near_tiles[5 * 32];
static uint16_t far_map[MW * MH], near_map[MW * MH];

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

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "parframes";
    const int nframes = argc > 2 ? atoi(argv[2]) : 240;
    char path[512];

    /* far tiles: 1 = ridge (colour 2), 2 = cloud (colour 3) */
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        if (y >= 6) px4(far_tiles + 1 * 32, x, y, 2);              /* ridge body */
        if (y + 1 >= 6 && (x == 3 || x == 4)) px4(far_tiles + 1 * 32, x, y, 2);
        if (y >= 1 && y <= 4 && x >= 1 && x <= 6 && !(y == 1 && (x == 1 || x == 6)) &&
            !(y == 4 && (x == 1 || x == 6))) px4(far_tiles + 2 * 32, x, y, 3);   /* cloud */
    }
    /* near tiles: 1 = soil (4), 2 = grass top (5), 3 = tree crown (6) + trunk (7) */
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        px4(near_tiles + 1 * 32, x, y, 4);
        px4(near_tiles + 2 * 32, x, y, y < 2 ? 5 : 4);
        const int dx = x - 3, dy = y - 2;
        if (dx * dx + dy * dy <= 9) px4(near_tiles + 3 * 32, x, y, 6);
        if (y >= 5 && (x == 3 || x == 4)) px4(near_tiles + 3 * 32, x, y, 7);
    }

    /* far map: a ridge that rises and falls, a few clouds high up */
    for (int tx = 0; tx < MW; tx++) {
        const int h = 3 + ((tx * 5 + tx / 7) % 5);
        for (int ty = 0; ty < MH; ty++) {
            uint16_t e = 0;
            if (ty >= 27 - h) e = 1;                              /* the far hill mass */
            if ((tx % 13) == 3 && ty >= 3 && ty <= 5) e = 2;      /* a cloud */
            if ((tx % 13) == 9 && ty == 7) e = 2;
            far_map[ty * MW + tx] = e;
        }
    }
    /* near map: ground from row 27, floating blocks, trees every 9 tiles */
    for (int tx = 0; tx < MW; tx++) {
        for (int ty = 0; ty < MH; ty++) {
            uint16_t e = 0;
            if (ty == 27) e = 2;
            else if (ty > 27) e = 1;
            if ((tx % 9) == 4 && ty >= 25 && ty <= 26) e = 3;      /* tree */
            if (tx >= 10 && tx <= 13 && ty == 22) e = 2;           /* floating grass block */
            if (tx >= 10 && tx <= 13 && ty == 23) e = 1;
            if (tx >= 30 && tx <= 32 && ty == 20) e = 2;
            if (tx >= 30 && tx <= 32 && ty == 21) e = 1;
            near_map[ty * MW + tx] = e;
        }
    }

    static ms_ppu_t ppu;
    ms_ppu_reset(&ppu, MS_MODE_RICH, W, H);
    ppu.fx.backdrop = col(10, 18, 28);                 /* sky */
    ppu.pal_bg[1] = col(31, 0, 0);
    ppu.pal_bg[2] = col(18, 12, 26);                   /* far ridge, dusk purple */
    ppu.pal_bg[3] = col(28, 30, 31);                   /* cloud */
    ppu.pal_bg[4] = col(8, 22, 10);                    /* soil */
    ppu.pal_bg[5] = col(14, 30, 12);                   /* grass */
    ppu.pal_bg[6] = col(6, 14, 22);                    /* tree crown */
    ppu.pal_bg[7] = col(16, 10, 6);                    /* trunk */

    ms_bg_t *far = &ppu.bg[1];
    far->tiles = far_tiles; far->map = far_map; far->bpp = 4;
    far->map_w = MW; far->map_h = MH;
    far->enabled = 1; far->priority = 3;
    far->par_on = 1; far->par_x = 128; far->par_y = 128;      /* half speed */
    ms_bg_t *near = &ppu.bg[0];
    near->tiles = near_tiles; near->map = near_map; near->bpp = 4;
    near->map_w = MW; near->map_h = MH;
    near->enabled = 1; near->priority = 2;
    near->par_on = 1; near->par_x = 256; near->par_y = 256;   /* 1:1 */

    for (int f = 0; f < nframes; f++) {
        const int cam = f * 2;                  /* the one camera value */
        near->scroll_x = (int16_t)cam;
        far->scroll_x = (int16_t)cam;           /* NOT cam/2: the PPU scales it */
        near->scroll_y = 0; far->scroll_y = 0;
        ms_ppu_render(&ppu, fb);
        snprintf(path, sizeof path, "%s/f%04d.ppm", out, f);
        write_ppm(path);
    }
    printf("parallax_demo: %d frames, camera 0..%d px, far 0.5 near 1.0\n", nframes, (nframes - 1) * 2);
    return 0;
}
