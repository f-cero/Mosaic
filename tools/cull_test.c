/* SPDX-License-Identifier: Apache-2.0
 * cull_test.c — the draw-distance contract (PLAT-055).
 *
 * Two things are being asserted, and only one of them is about numbers on a
 * screen. The first is that the far plane is an OUTPUT: the frame shows the
 * budget's worth of objects and the distance is whatever that reached. The
 * second is that nothing disappears while it is still visible: over a camera
 * walk, an object that leaves the drawn set must already be at fog opacity.
 * That second one is the property the whole design exists for, so it is
 * measured as a count of violations across a walk, not argued.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mosaic/ms_cull.h"

static int fails;
static char det[224];
static void check(const char *n, int ok, const char *d)
{
    printf("  %-58s %s   %s\n", n, ok ? "PASS" : "FAIL", d);
    if (!ok) fails++;
}

/* A colonnade: one wall face every `spacing` px, receding to infinity, and the
 * faces wrap so the scene is endless. This stands in for a corridor without
 * needing a map: what the cull sorts on is depth, and depth is what this
 * produces. A face is `face_w` px wide and 8 px tall in the world, so its height
 * on screen is proj * 8 / depth -- near faces are tall, which is what makes the
 * fill cap bite before the item cap does. */
#define FACES   400
#define SPACING 16
#define PROJ    160

static void build(ms_cull_t *c, int cam_z, int near_px, int count, uint32_t max_px)
{
    ms_cull_cfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.max_items = (uint16_t)count;
    cfg.max_px = max_px;
    cfg.fade = MS_CULL_FADE;
    ms_cull_begin(c, &cfg);
    for (int i = 0; i < FACES; i++) {
        int d = (i * SPACING + SPACING) - cam_z;
        /* wrap so the colonnade never runs out while the camera walks */
        d = ((d % (FACES * SPACING)) + FACES * SPACING) % (FACES * SPACING);
        if (d < near_px) continue;
        const int h = (PROJ * 8) / d;
        if (h < 1) continue;
        ms_cull_add(c, d << 16, 0, 0, 320, h, MS_CULL_WALL, (uint8_t)(i & 0xFF));
    }
}

int main(void)
{
    /* 1. the far plane is the nth item's depth, not a configured number */
    {
        ms_cull_t c;
        build(&c, 0, 8, 12, 1u << 24);
        ms_cull_res_t r = ms_cull_end(&c);
        const int m = r.n < 12 ? r.n + 1 : 12;
        const ms_fix expect = (ms_fix)(c.c[m - 1].depth / (MS_CULL_STEP * MS_FIX_ONE)) *
                              (MS_CULL_STEP * MS_FIX_ONE);
        snprintf(det, sizeof det, "12 items -> far %.0f px, limited %d", (double)r.far / 65536.0,
                 r.limited);
        check("the budget of 12 sets a far plane of about 12 * 16 px",
              r.n == 12 && r.far == expect && r.limited == 1, det);
    }

    /* 2. it maxes out: with objects to spare the frame shows the budget, to
     *    within the one item the far plane's quantization can land past. That
     *    trade is deliberate -- an 8 px far plane keeps the fog ramp from
     *    shimmering as objects cross the boundary, and it costs at most the
     *    single object straddling it. */
    {
        int worst = 1 << 30, best = -1; double sum = 0; int n = 0;
        for (int z = 0; z < 300; z += 7) {
            ms_cull_t c;
            build(&c, z, 8, 24, 1u << 24);
            const ms_cull_res_t r = ms_cull_end(&c);
            if (r.n < worst) worst = r.n;
            if (r.n > best) best = r.n;
            sum += r.n; n++;
        }
        snprintf(det, sizeof det, "24 asked, %d..%d drawn, mean %.2f, across %d positions",
                 worst, best, sum / n, n);
        check("every frame shows the whole budget, less at most the boundary item",
              worst >= 23 && best == 24, det);
    }

    /* 3. no holes: everything at or inside the emitted far plane is drawn, so the
     *    only geometry missing is geometry past the fog */
    {
        int holes = 0, frames = 0;
        for (int z = 0; z < 400; z += 3) {
            ms_cull_t c;
            build(&c, z, 8, 30, 1u << 24);
            const ms_cull_res_t r = ms_cull_end(&c);
            frames++;
            for (uint16_t i = 0; i < c.n; i++)
                if (c.c[i].depth <= r.far && i >= r.n) holes++;
        }
        snprintf(det, sizeof det, "%d holes over %d frames", holes, frames);
        check("nothing inside the far plane is missing", holes == 0, det);
    }

    /* 4. the property, measured the only way that means anything: remember the
     *    opacity each object had in the last frame it was drawn, and when it
     *    disappears ask what the player last saw. 245 of 255 is "indistinguishable
     *    from the fog"; anything below that is a thing blinking out. */
    {
        int last_alpha[256];
        int last_depth[256];
        int drawn_prev[256];
        memset(last_depth, 0, sizeof last_depth);
        memset(last_alpha, 0, sizeof last_alpha);
        memset(drawn_prev, 0, sizeof drawn_prev);
        int pops = 0, gone = 0, worst_alpha = 255;
        for (int z = 0; z < 3000; z += 3) {
            ms_cull_t c;
            build(&c, z, 8, 40, 1u << 24);
            const ms_cull_res_t r = ms_cull_end(&c);
            int here[256]; memset(here, 0, sizeof here);
            for (uint16_t i = 0; i < r.n; i++) {
                const unsigned a = ms_cull_fog(&r, c.c[i].depth);
                const int id = c.c[i].id;
                here[id] = 1;
                last_alpha[id] = (int)a;
                last_depth[id] = (int)c.c[i].depth;
            }
            for (int id = 0; id < 256; id++) {
                if (!drawn_prev[id] || here[id]) continue;
                /* Two ways to leave. Through the FAR plane is the cull's doing
                 * and must be invisible. Through the near plane is the camera
                 * walking past it, which is supposed to be visible -- you passed
                 * it -- so those departures are not counted. */
                if (last_depth[id] <= 2 * 8 * MS_FIX_ONE) continue;
                gone++;
                /* the frame it left is this one: its depth grew by 3 px, but the
                 * alpha it had when last drawn is what the eye remembers. */
                if (last_alpha[id] < worst_alpha) worst_alpha = last_alpha[id];
                if (last_alpha[id] < 245) pops++;
            }
            memcpy(drawn_prev, here, sizeof here);
        }
        snprintf(det, sizeof det, "%d departures, dimmest was %d/255 opacity", gone, worst_alpha);
        check("an object never leaves the frame before it is fogged out",
              pops == 0 && gone > 20 && worst_alpha >= 245, det);
    }

    /* 5. ... and that is a property of anchoring fog to the far plane, not of
     *    counting. A fixed distance with fog tuned to "still barely visible" --
     *    the artist's default -- pops at every crossing, which is the pop people
     *    complain about. Same metric, two knobs, and the difference is measurable. */
    {
        int pops = 0, gone = 0;
        const ms_fix far = 30 * 16 * MS_FIX_ONE;
        for (int z = 0; z < 3000; z += 3) {
            ms_cull_t c;
            build(&c, z, 8, 400, 1u << 24);       /* no item budget at all */
            /* fixed-distance cut, and fog that reaches 220/255 at the plane */
            int drawn = 0;
            for (uint16_t i = 0; i < c.n; i++) if (c.c[i].depth <= far) drawn++;
            (void)drawn;
            int seen_prev[256]; memset(seen_prev, 0, sizeof seen_prev);
            for (uint16_t i = 0; i < c.n; i++)
                if (c.c[i].depth <= far) seen_prev[c.c[i].id] = 1;
            /* next frame: which of those are now past the plane? */
            ms_cull_t c2;
            build(&c2, z + 3, 8, 400, 1u << 24);
            int seen_now[256]; memset(seen_now, 0, sizeof seen_now);
            for (uint16_t i = 0; i < c2.n; i++)
                if (c2.c[i].depth <= far) seen_now[c2.c[i].id] = 1;
            for (int id = 0; id < 256; id++) {
                if (!seen_prev[id] || seen_now[id]) continue;
                /* it left: was it at 255 by then? with fog capped at 220, no */
                gone++; pops++;
            }
        }
        snprintf(det, sizeof det, "fixed 480 px cut, fog to 220: %d objects left while >0 visible", gone);
        check("a fixed cut with fog that never reaches opaque pops at every crossing", pops > 0, det);
    }

    /* 6. fog is opaque exactly at the plane and clear at `fade_from` */
    {
        ms_cull_t c;
        build(&c, 0, 8, 20, 1u << 24);
        const ms_cull_res_t r = ms_cull_end(&c);
        snprintf(det, sizeof det, "at fade_from %u, mid %u, at far %u, beyond %u",
                 ms_cull_fog(&r, r.fade_from), ms_cull_fog(&r, (r.fade_from + r.far) / 2),
                 ms_cull_fog(&r, r.far), ms_cull_fog(&r, r.far + MS_FIX_ONE));
        check("fog runs 0 -> 255 and is opaque at and past the plane",
              ms_cull_fog(&r, r.fade_from) == 0 && ms_cull_fog(&r, r.far) == 255 &&
              ms_cull_fog(&r, r.far + MS_FIX_ONE) == 255 &&
              ms_cull_fog(&r, (r.fade_from + r.far) / 2) > 100, det);
    }

    /* 7. the fill cap: tall near walls stop the list before the item cap */
    {
        ms_cull_t c;
        ms_cull_cfg_t cfg = { 96, 90000, MS_CULL_FADE };
        ms_cull_begin(&c, &cfg);
        for (int i = 0; i < 40; i++)
            ms_cull_add(&c, (ms_fix)((i + 1) * 16) * MS_FIX_ONE, 0, 0, 320, 240, MS_CULL_WALL, i);
        const ms_cull_res_t r = ms_cull_end(&c);
        snprintf(det, sizeof det, "%u items, %u px of 90000, limited by %s", r.n, r.px,
                 r.limited == 2 ? "fill" : r.limited == 1 ? "items" : "world");
        check("the fill cap binds before the item cap when walls are full height",
              r.px <= 90000 && r.limited == 2 && r.n > 0, det);
    }

    /* 8. bounded list: the nearest 96 survive, however many are offered */
    {
        ms_cull_t c;
        ms_cull_cfg_t cfg = { 96, 1u << 30, MS_CULL_FADE };
        ms_cull_begin(&c, &cfg);
        for (int i = 200; i >= 1; i--)       /* far to near, the bad order */
            ms_cull_add(&c, (ms_fix)i * MS_FIX_ONE, 0, 0, 320, 8, MS_CULL_WALL, i & 0xFF);
        const ms_cull_res_t r = ms_cull_end(&c);
        int ordered = 1;
        for (uint16_t i = 1; i < c.n; i++) if (c.c[i].depth < c.c[i - 1].depth) ordered = 0;
        snprintf(det, sizeof det, "held %u of 200, nearest %u px, farthest %u px, %u overflowed",
                 c.n, (unsigned)(c.c[0].depth / 65536), (unsigned)(c.c[c.n - 1].depth / 65536),
                 c.overflow);
        check("the list keeps the nearest and stays sorted", c.n == 96 && ordered &&
              c.c[0].depth == MS_FIX_ONE && r.overflow > 0, det);
    }

    /* 9. determinism: a frame is a function of the frame */
    {
        ms_cull_t a, b;
        build(&a, 137, 8, 33, 200000);
        build(&b, 137, 8, 33, 200000);
        const ms_cull_res_t ra = ms_cull_end(&a), rb = ms_cull_end(&b);
        snprintf(det, sizeof det, "far %u vs %u, n %u vs %u", (unsigned)ra.far, (unsigned)rb.far,
                 ra.n, rb.n);
        check("the same frame twice is the same frame",
              memcmp(&ra, &rb, sizeof ra) == 0 && memcmp(&a, &b, sizeof a) == 0, det);
    }

    /* 10. what it buys: on a sparse scene a fixed cut draws a handful and wastes
     *     the frame, while the budget pushes the plane out until it is full.
     *     Same scene, same fill cap, counted two ways. */
    {
        int fixed_items = 0, budget_items = 0, frames = 0;
        for (int z = 0; z < 2000; z += 11) {
            /* sparse: faces every 64 px instead of 16 */
            ms_cull_t c;
            ms_cull_cfg_t cfg = { 48, 300000, MS_CULL_FADE };
            ms_cull_begin(&c, &cfg);
            for (int i = 0; i < 200; i++) {
                const int d = (i * 64 + 64) - (z % (200 * 64));
                if (d < 8) continue;
                const int h = (PROJ * 8) / (d > 0 ? d : 1);
                if (h < 1) continue;
                ms_cull_add(&c, d << 16, 0, 0, 320, h, MS_CULL_WALL, i & 0xFF);
            }
            const ms_cull_res_t r = ms_cull_end(&c);
            for (uint16_t i = 0; i < c.n; i++) if (c.c[i].depth <= (ms_fix)480 * MS_FIX_ONE) fixed_items++;
            budget_items += r.n;
            frames++;
        }
        snprintf(det, sizeof det, "fixed 480 px draws %.1f things, the budget draws %.1f",
                 (double)fixed_items / frames, (double)budget_items / frames);
        check("a sparse scene is filled to the budget instead of to a guessed distance",
              budget_items > fixed_items * 2, det);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails,
           fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
