/* SPDX-License-Identifier: Apache-2.0 */
/* parallax_test — PLAT-028 (docs/64): per-layer scroll rates through the real
 * PPU (scene selection, half/quarter rates, a fixed layer) and the
 * `parallax=` manifest record. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_game.h"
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
static uint8_t t4[4 * 32];
static uint16_t m32[32 * 32];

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

static void ppu_init(ms_ppu_t *p, int two_layers)
{
    ms_ppu_reset(p, MS_MODE_RICH, W, H);
    p->fx.backdrop = col(2, 2, 4);
    p->pal_bg[1] = col(31, 0, 0);
    p->pal_bg[2] = col(0, 31, 0);
    p->pal_bg[3] = col(0, 0, 31);
    for (int l = 0; l < 2; l++) {
        ms_bg_t *b = &p->bg[l];
        b->tiles = t4; b->map = m32; b->bpp = 4;
        b->map_w = 32; b->map_h = 32;
        b->enabled = (uint8_t)(l == 0 || two_layers);
        b->priority = (uint8_t)(l == 0 ? 1 : 2);
        b->par_x = b->par_y = 256;      /* 1:1 once par_on is set */
    }
}

/* set one layer's scroll + rate, render the whole screen into fb */
static void render(ms_ppu_t *p, int layer, int sx, int sy, int on, int px, int py, uint16_t *fb)
{
    p->bg[layer].scroll_x = (int16_t)sx; p->bg[layer].scroll_y = (int16_t)sy;
    p->bg[layer].par_on = (uint8_t)on;
    p->bg[layer].par_x = (uint16_t)px;   p->bg[layer].par_y = (uint16_t)py;
    ms_ppu_render(p, fb);
}

static int same(void) { return memcmp(fbA, fbB, sizeof fbA) == 0; }

int main(void)
{
    for (int n = 1; n <= 3; n++)
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            int v = 0;
            if (n == 1) v = 1;
            else if (n == 2) v = ((x + y) & 1) ? 2 : 1;
            else v = (((x * 3 + y * 5) & 7) < 3) ? 3 : 0;
            px4(t4 + n * 32, x, y, v);
        }
    for (int ty = 0; ty < 32; ty++)
        for (int tx = 0; tx < 32; tx++)
            m32[ty * 32 + tx] = (uint16_t)(1 + ((tx * 5 + ty * 3) % 3));

    ms_ppu_t p;
    printf("parallax_test\n");

    /* ---- the PPU: rate vs. an equivalent raw scroll ---------------------- */
    ppu_init(&p, 0);
    render(&p, 0, 37, 11, 0, 0, 0, fbA);            /* par_on 0: as written */
    render(&p, 0, 37, 11, 1, 256, 256, fbB);        /* 1:1 scaled */
    snprintf(buf, sizeof buf, "memcmp %s", same() ? "equal" : "differs");
    check("rate 256 (1:1) renders identically to par_on=0", same(), buf);

    render(&p, 0, 100, 0, 0, 0, 0, fbA);
    render(&p, 0, 100, 0, 1, 256, 256, fbB);
    snprintf(buf, sizeof buf, "rate 256 at scroll 100 vs par_on=0: %s", same() ? "equal" : "differs");
    check("a large scroll at 1:1 is still unscaled (no rounding drift)", same(), buf);

    ppu_init(&p, 0);
    render(&p, 0, 100, 0, 0, 0, 0, fbA);            /* want: same picture as scroll 50 */
    ppu_init(&p, 0);
    render(&p, 0, 50, 0, 0, 0, 0, fbB);
    ppu_init(&p, 0);
    render(&p, 0, 100, 0, 1, 128, 128, fbA);
    snprintf(buf, sizeof buf, "par 128 scroll 100 vs raw scroll 50: %s", same() ? "equal" : "differs");
    check("rate 0.5 halves the scroll: 100 px of camera is 50 px of plane", same(), buf);

    ppu_init(&p, 0);
    render(&p, 0, 0, 0, 0, 0, 0, fbB);
    ppu_init(&p, 0);
    render(&p, 0, 100, 0, 1, 0, 0, fbA);
    snprintf(buf, sizeof buf, "par 0 scroll 100 vs raw scroll 0: %s", same() ? "equal" : "differs");
    check("rate 0 is a fixed layer: the camera does not move it", same(), buf);

    ppu_init(&p, 0);
    render(&p, 0, 9, 80, 0, 0, 0, fbA);
    ppu_init(&p, 0);
    render(&p, 0, 9, 20, 0, 0, 0, fbB);
    ppu_init(&p, 0);
    render(&p, 0, 9, 80, 1, 256, 64, fbA);          /* x 1:1, y 0.25 */
    snprintf(buf, sizeof buf, "par_y 64 scroll_y 80 vs raw 20 (x 9 both): %s", same() ? "equal" : "differs");
    check("the vertical rate is independent: par_y 0.25 on a scroll_y of 80 is 20", same(), buf);

    /* two layers, one camera: each plane scales by its own pair */
    ppu_init(&p, 1);
    render(&p, 1, 100, 0, 1, 128, 128, fbA);
    render(&p, 0, 100, 0, 1, 256, 256, fbA);
    ppu_init(&p, 1);
    render(&p, 1, 50, 0, 0, 0, 0, fbB);
    render(&p, 0, 100, 0, 0, 0, 0, fbB);
    snprintf(buf, sizeof buf, "bg[1] 100@0.5 + bg[0] 100@1.0 vs raw 50 + raw 100: %s", same() ? "equal" : "differs");
    check("two layers scroll at different rates from one scroll value", same(), buf);

    ms_ppu_t fresh;
    ms_ppu_reset(&fresh, MS_MODE_RICH, W, H);
    snprintf(buf, sizeof buf, "par_on %u par_x %u par_y %u", (unsigned)fresh.bg[0].par_on,
             (unsigned)fresh.bg[0].par_x, (unsigned)fresh.bg[0].par_y);
    check("a reset PPU leaves the rate off (old carts scroll exactly as before)",
          fresh.bg[0].par_on == 0 && fresh.bg[1].par_on == 0, buf);

    /* ---- the record --------------------------------------------------- */
    {
        ms_manifest_t m;
        const char *t = "title=T\nmode=rich\nparallax=1.0,0.5\n";
        const int rc = ms_manifest_parse(&m, t, strlen(t));
        snprintf(buf, sizeof buf, "rc %d n_par %u x %u,%u y %u,%u", rc, (unsigned)m.n_par,
                 (unsigned)m.par_x[0], (unsigned)m.par_x[1], (unsigned)m.par_y[0], (unsigned)m.par_y[1]);
        check("parallax=1.0,0.5: one 8.8 rate per layer (256, 128), y follows x",
              rc == 0 && m.n_par == 2 && m.par_x[0] == 256 && m.par_x[1] == 128 &&
              m.par_y[0] == 256 && m.par_y[1] == 128, buf);
    }
    {
        ms_manifest_t a, b, c, d;
        const char *ta = "mode=rich\nparallax=0.25\n";
        const char *tb = "mode=rich\nparallax=1:0.5\n";
        const char *tc = "mode=rich\nparallax=0\n";
        const char *td = "mode=rich\nparallax=4.0\n";
        const int ra = ms_manifest_parse(&a, ta, strlen(ta));
        const int rb = ms_manifest_parse(&b, tb, strlen(tb));
        const int rc = ms_manifest_parse(&c, tc, strlen(tc));
        const int rd = ms_manifest_parse(&d, td, strlen(td));
        snprintf(buf, sizeof buf, "0.25->%u, 1:0.5->%u:%u, 0->%u, 4.0->%u (rc %d,%d,%d,%d)",
                 (unsigned)a.par_x[0], (unsigned)b.par_x[0], (unsigned)b.par_y[0],
                 (unsigned)c.par_x[0], (unsigned)d.par_x[0], ra, rb, rc, rd);
        check("rates: 0.25 -> 64, x:y -> independent, 0 -> fixed, 4.0 -> 1024",
              ra == 0 && a.par_x[0] == 64 && rb == 0 && b.par_x[0] == 256 && b.par_y[0] == 128 &&
              rc == 0 && c.par_x[0] == 0 && rd == 0 && d.par_x[0] == 1024, buf);
    }
    {
        static const char *bad[] = {
            "mode=rich\nparallax=1,0.5,1\n", "mode=rich\nparallax=x\n",
            "mode=rich\nparallax=5\n", "mode=rich\nparallax=1,\n",
            "mode=rich\nparallax=0.5x\n", "mode=rich\nparallax=1.23456\n",
            "mode=rich\nparallax=\n", "mode=rich\nparallax=0.5:\n"
        };
        int refused = 0;
        ms_manifest_t m;
        for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
            if (ms_manifest_parse(&m, bad[i], strlen(bad[i])) != 0) refused++;
        snprintf(buf, sizeof buf, "%d of %u refused", refused, (unsigned)(sizeof bad / sizeof bad[0]));
        check("a bad parallax= record is refused: too many layers, junk, >4.0, trailing comma, 5 decimals, empty",
              refused == (int)(sizeof bad / sizeof bad[0]), buf);
    }
    {
        ms_manifest_t m;
        const char *t = "title=T\nmode=rich\n";
        const int rc = ms_manifest_parse(&m, t, strlen(t));
        snprintf(buf, sizeof buf, "rc %d n_par %u", rc, (unsigned)m.n_par);
        check("no parallax record: n_par 0, the manifest still parses", rc == 0 && m.n_par == 0, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    printf("%d checks\n", passes + fails);
    return fails ? 1 : 0;
}
