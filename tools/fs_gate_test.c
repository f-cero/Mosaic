/* SPDX-License-Identifier: Apache-2.0 */
/* fs_gate_test — PLAT-065 (per-scanline affine ground plane) and PLAT-066
 * (per-sprite depth scale), through the real PPU.
 *
 * The ground plane is checked two ways: the rows ms_ground_rows produces
 * (perspective ratio, yaw, the sky above the horizon) and the pixels the PPU
 * then draws — every probe recomputed from the row's own formula, not from the
 * renderer. The sprite zoom is checked on a two-tone 16x8 sprite: where the
 * boundary lands at 1:1, half size and double size, and that zoom 0 and zoom
 * 1:1 are byte-identical to a sprite drawn without either. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_render.h"

#define W 320
#define H 240
static int fails, passes;
static char buf[512];

static void check(const char *name, int ok, const char *detail)
{
    if (ok) { passes++; printf("  PASS %s  [%s]\n", name, detail); }
    else { fails++; printf("  FAIL %s  [%s]\n", name, detail); }
}

static uint16_t fbA[W * H], fbB[W * H];
static ms_affine_row_t rows[H];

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

/* ground tileset: tile 1 solid colour 1, tile 2 colour 2, tile 3 colour 3 */
static uint8_t gt4[4 * 32];
static uint16_t gmap[32 * 32];

static void ground_setup(void)
{
    for (int n = 1; n <= 3; n++)
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            px4(gt4 + n * 32, x, y, n);
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++)
            gmap[ty * 32 + tx] = (uint16_t)(1 + ((tx + ty) % 3));
}

/* the same arithmetic the renderer is supposed to do, from the row alone */
static uint16_t ground_expected(const ms_ppu_t *p, const ms_affine_row_t *r, int x)
{
    const int cx = x - W / 2;
    int64_t u = (int64_t)r->u0 + (((int64_t)r->du * cx) >> 16);
    int64_t v = (int64_t)r->v0 + (((int64_t)r->dv * cx) >> 16);
    int sx = (int)(u % 256); if (sx < 0) sx += 256;
    int sy = (int)(v % 256); if (sy < 0) sy += 256;
    const uint16_t e = gmap[(sy >> 3) * 32 + (sx >> 3)];
    return p->pal_bg[e & 0x3FF];
}

static void ground_ppu(ms_ppu_t *p, const ms_affine_row_t *r)
{
    ms_ppu_reset(p, MS_MODE_AFFINE, W, H);
    p->fx.backdrop = col(3, 5, 10);
    p->pal_bg[1] = col(31, 0, 0);
    p->pal_bg[2] = col(0, 31, 0);
    p->pal_bg[3] = col(0, 0, 31);
    ms_bg_t *b = &p->bg[0];
    b->tiles = gt4; b->map = gmap; b->bpp = 4;
    b->map_w = 32; b->map_h = 32;
    b->enabled = 1; b->priority = 2;
    b->aff_rows = r;
}

int main(void)
{
    ground_setup();
    ms_ppu_t p;
    printf("fs_gate_test\n");

    /* ================= PLAT-065: ms_ground_rows ============================ */
    const ms_fix focal = 160 << 16, eye = 32 << 16;
    ms_ground_rows(rows, H, 100, focal, eye, 0, 0, 1 << 16, 0);
    int above_empty = 1, below_set = 1;
    for (int y = 0; y <= 100; y++) if (rows[y].du || rows[y].dv || rows[y].u0 || rows[y].v0) above_empty = 0;
    for (int y = 101; y < H; y++) if (rows[y].du == 0) below_set = 0;
    snprintf(buf, sizeof buf, "rows 0..100 empty, 101..239 set (row 101 du %d)", (int)rows[101].du);
    check("rows above the horizon are empty (sky), every row below has a slope",
          above_empty && below_set, buf);

    {
        /* dy 10 -> z = 32*160/10 = 512 px; dy 40 -> 128 px: 4x the texels/px */
        const long d10 = (long)rows[110].du, d40 = (long)rows[140].du;
        const int ratio4 = d40 > 0 && (d10 - 4 * d40) <= 4 && (4 * d40 - d10) <= 4;
        snprintf(buf, sizeof buf, "du at dy=10 is %ld, at dy=40 is %ld (%.4g x)", d10, d40,
                 d40 ? (double)d10 / (double)d40 : 0.0);
        check("perspective: a row nearer the horizon covers four times the texels of one 30 rows lower",
              ratio4, buf);
        /* du = z / focal = 512/160 = 3.2 -> 3.2 * 65536 = 209715 */
        snprintf(buf, sizeof buf, "du %ld (expected ~209715 = 3.2 px/px), v0 %d", d10, (int)rows[110].v0);
        check("the slope is z / focal in 16.16", d10 > 208000 && d10 < 211000, buf);
    }
    {
        /* yaw 90 degrees: cos 0, sin 1 -> u sweeps with v, v is flat across the row */
        ms_ground_rows(rows, H, 100, focal, eye, 1000 << 16, 2000 << 16, 0, 1 << 16);
        const ms_affine_row_t *r = &rows[110];
        const long want_dv = -(long)rows[110].du;      /* dv = -z/focal */
        (void)want_dv;
        snprintf(buf, sizeof buf, "du %d dv %d u0 %d v0 %d", (int)r->du, (int)r->dv, (int)r->u0, (int)r->v0);
        check("yaw 90 deg: u advances only across the row's origin, v sweeps across the row",
              r->du == 0 && r->dv < 0 && r->u0 == (1000 << 16) + (int)(512L << 16) &&
              r->v0 == (2000 << 16), buf);
    }
    {
        /* rotation is rigid: du^2 + dv^2 stays (z/focal)^2 */
        ms_ground_rows(rows, H, 100, focal, eye, 0, 0, 46341, 46341);   /* cos=sin=0.7071 */
        const double du = (double)rows[110].du / 65536.0, dv = (double)rows[110].dv / 65536.0;
        const double mag = du * du + dv * dv;
        snprintf(buf, sizeof buf, "du %.4f dv %.4f -> |m|^2 %.4f (z/focal = 3.2)", du, dv, mag);
        check("a yawed row keeps the same scale (du^2 + dv^2 = (z/focal)^2)",
              mag > 3.18 * 3.18 - 0.01 && mag < 3.22 * 3.2 + 0.1, buf);
    }

    /* ================= PLAT-065: the pixels ================================ */
    ms_ground_rows(rows, H, 100, focal, eye, 0, 0, 1 << 16, 0);
    ground_ppu(&p, rows);
    ms_ppu_render(&p, fbA);
    {
        int sky_ok = 1;
        for (int y = 0; y <= 100; y++)
            if (fbA[y * W + 10] != col(3, 5, 10) || fbA[y * W + 300] != col(3, 5, 10)) sky_ok = 0;
        snprintf(buf, sizeof buf, "row 100 %04x row 101 %04x (backdrop %04x)",
                 fbA[100 * W + 160], fbA[101 * W + 160], col(3, 5, 10));
        check("rows above the horizon are backdrop; the horizon row itself is sky too", sky_ok, buf);
    }
    {
        int bad = 0; char first[96] = "";
        static const int ys[] = { 101, 105, 120, 160, 200, 239 };
        static const int xs[] = { 0, 37, 159, 160, 233, 319 };
        for (unsigned iy = 0; iy < sizeof ys / sizeof ys[0]; iy++)
            for (unsigned ix = 0; ix < sizeof xs / sizeof xs[0]; ix++) {
                const int y = ys[iy], x = xs[ix];
                const uint16_t want = ground_expected(&p, &rows[y], x);
                if (fbA[y * W + x] != want) {
                    if (!bad) snprintf(first, sizeof first, "y %d x %d got %04x want %04x", y, x, fbA[y * W + x], want);
                    bad++;
                }
            }
        snprintf(buf, sizeof buf, "%d of 36 probes wrong%s%s", bad, bad ? ": " : "", first);
        check("every probe pixel (6 rows x 6 columns) matches the row formula recomputed here", bad == 0, buf);
    }
    {
        /* the same layer with no aff_rows is the single-matrix path: it must
         * NOT show a ground plane (rows must come from aff_rows or not at all) */
        ground_ppu(&p, NULL);
        p.mat[0].a = 1 << 16; p.mat[0].d = 1 << 16;
        ms_ppu_render(&p, fbB);
        snprintf(buf, sizeof buf, "identity matrix row 200: %04x", fbB[200 * W + 160]);
        check("a layer without aff_rows keeps the old single-matrix affine path", fbB[200 * W + 160] != 0, buf);
        /* and the matrix is the old mapping exactly: identity samples u = cx,
         * v = cy — one texel per pixel, no perspective */
        int old_ok = 1;
        for (int x = 0; x < W; x++) {
            const int cx = x - W / 2, cy = 200 - H / 2;
            int sx = cx % 256; if (sx < 0) sx += 256;
            int sy = cy % 256; if (sy < 0) sy += 256;
            const uint16_t want = p.pal_bg[gmap[(sy >> 3) * 32 + (sx >> 3)] & 0x3FF];
            if (fbB[200 * W + x] != want) old_ok = 0;
        }
        snprintf(buf, sizeof buf, "row 200 x0..319 vs u = cx, v = cy: %s", old_ok ? "all match" : "mismatch");
        check("the single-matrix path is unchanged: u advances one texel per pixel (no perspective)", old_ok, buf);
    }
    {
        /* aff_rows is ignored outside affine modes */
        ground_ppu(&p, rows);
        p.mode = MS_MODE_RICH;
        ms_ppu_render(&p, fbA);
        ground_ppu(&p, NULL);
        p.mode = MS_MODE_RICH;
        ms_ppu_render(&p, fbB);
        snprintf(buf, sizeof buf, "memcmp %s", memcmp(fbA, fbB, sizeof fbA) == 0 ? "equal" : "differs");
        check("aff_rows is ignored in a non-affine mode (rich mode unchanged)", memcmp(fbA, fbB, sizeof fbA) == 0, buf);
    }

    /* ================= PLAT-066: per-sprite depth scale ==================== */
    static uint8_t st4[2 * 32];      /* tile 0: index 5 everywhere, tile 1: index 6 */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 8; x++)
        px4(st4 + (y < 8 ? 0 : 32), x, y & 7, y < 8 ? 5 : 6);
    /* simpler layout: 16 wide means two tiles side by side -> rebuild as two
     * 8x8 tiles: tile 0 left (index 5), tile 1 right (index 6) */
    memset(st4, 0, sizeof st4);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        px4(st4 + 0 * 32, x, y, 5);
        px4(st4 + 1 * 32, x, y, 6);
    }
    const uint16_t CA = col(31, 16, 0), CB = col(0, 16, 31);
    ms_oam_t base;
    memset(&base, 0, sizeof base);
    base.x = 100; base.y = 100; base.w = 16; base.h = 8;
    base.bpp = 4; base.pal_slot = 1; base.priority = 0; base.affine = -1;
    base.tiles = st4;

    ms_ppu_reset(&p, MS_MODE_RICH, W, H);
    p.fx.backdrop = col(1, 1, 2);
    p.pal_spr[16 + 5] = CA; p.pal_spr[16 + 6] = CB;

    ms_oam_t o = base;
    p.oam[0] = o; p.oam_count = 1;
    ms_ppu_render(&p, fbA);                       /* zoom 0: off */

    o.zoom = 0x10000; p.oam[0] = o;
    ms_ppu_render(&p, fbB);
    snprintf(buf, sizeof buf, "memcmp %s", memcmp(fbA, fbB, sizeof fbA) == 0 ? "equal" : "differs");
    check("zoom 1:1 (0x10000) draws identically to zoom 0 (off)", memcmp(fbA, fbB, sizeof fbA) == 0, buf);

    /* 1:1 reference: left half CA, right half CB */
    snprintf(buf, sizeof buf, "x100 %04x x107 %04x x108 %04x x115 %04x", fbA[103 * W + 100],
             fbA[103 * W + 107], fbA[103 * W + 108], fbA[103 * W + 115]);
    check("a 16x8 sprite at 1:1 is CA for 8 columns then CB for 8",
          fbA[103 * W + 100] == CA && fbA[103 * W + 107] == CA &&
          fbA[103 * W + 108] == CB && fbA[103 * W + 115] == CB, buf);

    /* zoom 0x20000 (step 2) -> half size, centred in the same 16x8 box */
    ms_ppu_reset(&p, MS_MODE_RICH, W, H);
    p.fx.backdrop = col(1, 1, 2);
    p.pal_spr[16 + 5] = CA; p.pal_spr[16 + 6] = CB;
    o = base; o.zoom = 0x20000; p.oam[0] = o; p.oam_count = 1;
    ms_ppu_render(&p, fbB);
    snprintf(buf, sizeof buf, "x103 %04x x104 %04x x107 %04x x108 %04x x111 %04x x112 %04x", fbB[103 * W + 103],
             fbB[103 * W + 104], fbB[103 * W + 107], fbB[103 * W + 108], fbB[103 * W + 111], fbB[103 * W + 112]);
    check("zoom 0x20000 (half size): columns 4..11 only; boundary still at x+8; 0..3 and 12..15 empty",
          fbB[103 * W + 103] == col(1, 1, 2) && fbB[103 * W + 104] == CA &&
          fbB[103 * W + 107] == CA && fbB[103 * W + 108] == CB &&
          fbB[103 * W + 111] == CB && fbB[103 * W + 112] == col(1, 1, 2), buf);

    /* zoom 0x8000 (step 0.5) -> double size, the sprite spills past its box */
    ms_ppu_reset(&p, MS_MODE_RICH, W, H);
    p.fx.backdrop = col(1, 1, 2);
    p.pal_spr[16 + 5] = CA; p.pal_spr[16 + 6] = CB;
    o = base; o.zoom = 0x8000; p.oam[0] = o; p.oam_count = 1;
    ms_ppu_render(&p, fbB);
    snprintf(buf, sizeof buf, "x100 %04x x115 %04x row101 x102 %04x", fbB[103 * W + 100], fbB[103 * W + 115],
             fbB[101 * W + 102]);
    check("zoom 0x8000 (double size): the whole box is filled, columns 0 and 15 are both source",
          fbB[103 * W + 100] == CA && fbB[103 * W + 115] == CB && fbB[101 * W + 102] == CA, buf);

    {
        /* the helper: depth = focal -> 1:1; 2x focal -> half; focal/2 -> double */
        ms_oam_t z; memset(&z, 0, sizeof z);
        const uint32_t z1 = ms_oam_depth_zoom(&z, focal, focal);
        const uint32_t z2 = ms_oam_depth_zoom(&z, focal * 2, focal);
        const uint32_t z3 = ms_oam_depth_zoom(&z, focal / 2, focal);
        const uint32_t z0 = ms_oam_depth_zoom(&z, 0, focal);
        snprintf(buf, sizeof buf, "focal->0x%x 2*focal->0x%x focal/2->0x%x depth 0->0x%x (zoom %u)",
                 z1, z2, z3, z0, (unsigned)z.zoom);
        check("ms_oam_depth_zoom: depth = focal is 1:1, twice the distance is half size, half the distance is double",
              z1 == 0x10000 && z2 == 0x20000 && z3 == 0x8000 && z0 == 0 && z.zoom == 0, buf);
    }
    {
        /* a matrix wins over zoom: affine + zoom == affine alone */
        ms_ppu_reset(&p, MS_MODE_RICH, W, H);
        p.fx.backdrop = col(1, 1, 2);
        p.pal_spr[16 + 5] = CA; p.pal_spr[16 + 6] = CB;
        p.mat[0].a = 1 << 16; p.mat[0].d = 1 << 16;
        o = base; o.affine = 0; o.zoom = 0; p.oam[0] = o; p.oam_count = 1;
        ms_ppu_render(&p, fbA);
        o.zoom = 0x20000; p.oam[0] = o;
        ms_ppu_render(&p, fbB);
        snprintf(buf, sizeof buf, "memcmp %s", memcmp(fbA, fbB, sizeof fbA) == 0 ? "equal" : "differs");
        check("a sprite with a matrix ignores zoom (the matrix wins)", memcmp(fbA, fbB, sizeof fbA) == 0, buf);
    }
    {
        /* a zeroed OAM entry has zoom 0: nothing a cart authored before this changes */
        ms_oam_t zero; memset(&zero, 0, sizeof zero);
        snprintf(buf, sizeof buf, "zoom %u", (unsigned)zero.zoom);
        check("a zeroed ms_oam_t means zoom 0 (off)", zero.zoom == 0, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    printf("%d checks\n", passes + fails);
    return fails ? 1 : 0;
}
