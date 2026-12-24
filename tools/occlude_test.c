/* SPDX-License-Identifier: Apache-2.0
 * occlude_test.c — a thing behind a wall is not an object in the frame (PLAT-056).
 *
 * The cull's contract says the far plane is an output of how many things the
 * frame can afford. That is only true if the things offered are things that can
 * be SEEN. A billboard standing behind a pillar writes no pixel, so offering it
 * spends budget a visible object could have used and pushes the far plane out to
 * a depth nobody can look at -- which is exactly what the corridor render did
 * before this: far read 792 px in a room whose far wall is 168 px away.
 *
 * So the checks here are about visibility before drawing, not about colour:
 *
 *   1. a billboard fully behind a wall is not offered, writes nothing, and does
 *      not move the far plane
 *   2. the same billboard with the wall gone draws, and the far plane covers it
 *   3. half behind a wall is still an object: it draws its visible columns
 *   4. the frame writes what it accepted and nothing else, even when the budget
 *      is one item -- a face that lost the budget must not draw
 *   5. a figure behind the far wall cannot stretch the corridor: far lands on the
 *      end wall, whatever is standing beyond it
 *
 * Every assertion quotes the number it measured, because "it looks right" is not
 * a check and this is the kind of bug that looks right.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_r3d.h"

#define GW 16
#define GH 24
#define NTEX 8

static uint8_t  tex[NTEX * MS_R3D_TEXDIM * MS_R3D_TEXDIM];
static uint16_t pal[MS_MAT_N];
static ms_r3d_world_t w;
static ms_r3d_t R;
static uint16_t fb[MS_R3D_W * MS_R3D_H];
static uint16_t fogc;

static int fails;
static char det[224];
static void check(const char *n, int ok, const char *d)
{
    printf("  %-58s %s   %s\n", n, ok ? "PASS" : "FAIL", d);
    if (!ok) fails++;
}

/* Colour distance in RGB565 channel space: how different two pixels look. Used to
 * say "this pixel sits strictly between the object and the background", which is
 * what a blend is and a cut is not. */
static int chan_dist(uint16_t a, uint16_t b)
{
    const int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
    const int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
    return (ar > br ? ar - br : br - ar) + (ag > bg ? ag - bg : bg - ag) +
           (ab > bb ? ab - bb : bb - ab);
}

static int count_diff(const uint16_t *a, const uint16_t *b)
{
    int n = 0;
    for (int i = 0; i < MS_R3D_W * MS_R3D_H; i++) if (a[i] != b[i]) n++;
    return n;
}

static void make_tex(void)
{
    for (int id = 0; id < NTEX; id++) {
        uint8_t *t = tex + (size_t)id * MS_R3D_TEXDIM * MS_R3D_TEXDIM;
        for (int i = 0; i < MS_R3D_TEXDIM * MS_R3D_TEXDIM; i++)
            /* 0 is transparent. Index 2 is the only opaque value anything uses,
             * so a sprite texel is either drawn or it is not -- no gradient can
             * make a partial claim look like a full one. */
            t[i] = (uint8_t)(id >= 4 ? 2 : 5);
    }
}

/* A corridor: side walls, an end wall at z = GH-1, floor and ceiling. */
static void build_world(int cross_z, int block)
{
    memset(&w, 0, sizeof w);
    w.w = GW; w.h = GH;
    w.n_wall = 4;
    w.floor_id = 2; w.ceil_id = 3;
    w.wall_h = MS_FIX(56);
    w.eye_h  = MS_FIX(24);
    w.n_tex  = NTEX;
    w.tex    = tex;
    w.pal    = pal;
    w.n_pal  = 1;
    for (int z = 0; z < GH; z++)
        for (int x = 0; x < GW; x++) {
            if (x == 0 || x == GW - 1) w.cell[z * GW + x] = 1;
            else if (z == GH - 1) w.cell[z * GW + x] = 1;
        }
    if (cross_z > 0)                                  /* a wall across the way */
        for (int x = 1; x < GW - 1; x++) w.cell[cross_z * GW + x] = 1;
    if (block)                                        /* a block on the left  */
        for (int z = 8; z <= 9; z++)
            for (int x = 2; x <= 6; x++) w.cell[z * GW + x] = 1;
    ms_r3d_init(&R, &w);
}

static ms_cam_t cam_at(ms_fix x, ms_fix z)
{
    ms_cam_t c;
    ms_cam_init(&c, MS_R3D_W / 2, MS_R3D_H / 2, 16384);   /* 0.25 turn = 90 deg */
    ms_cam_look(&c, x, w.eye_h, z, 0, 0);                 /* yaw 0 looks at +Z  */
    return c;
}

static ms_cull_res_t frame(ms_cam_t *c, ms_r3d_sprite_t *spr, int n, int max_items)
{
    ms_r3d_cfg_t cfg = { (uint16_t)max_items, 400000u, MS_CULL_FADE, MS_FIX(400) };
    ms_r3d_stat_reset(&R);
    ms_cull_res_t cu;
    ms_r3d_frame(&R, c, &cfg, spr, n, fb, fogc, &cu);
    return cu;
}

static void dump_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", MS_R3D_W, MS_R3D_H);
    for (int i = 0; i < MS_R3D_W * MS_R3D_H; i++) {
        const uint16_t c = fb[i];
        const unsigned char rgb[3] = {
            (unsigned char)((((c >> 11) & 31) * 255) / 31),
            (unsigned char)((((c >> 5) & 63) * 255) / 63),
            (unsigned char)(((c & 31) * 255) / 31)
        };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    make_tex();
    ms_mat_ramp(pal, 1, 20, ms_mat_rgb(30, 34, 44), ms_mat_rgb(120, 132, 150));
    fogc = ms_mat_rgb(8, 10, 12);

    /* 1. a figure standing behind a wall across the corridor. The wall is 16 px
     *    from the eye, the figure 80 px: nothing about the figure is visible, so
     *    nothing about it may enter the frame's accounting. */
    {
        build_world(4, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15), MS_FIX(96), MS_FIX(30), 4, 0 };
        const ms_cull_res_t cu = frame(&cam, &spr, 1, 96);
        snprintf(det, sizeof det, "far %.0f px (wall at 16), %u sprite px, %u culled",
                 (double)cu.far / 65536.0, R.st.sprite_px, R.st.spr_culled);
        check("a billboard behind a wall does not extend the far plane",
              cu.far <= MS_FIX(24) && R.st.sprite_px == 0 && R.st.spr_culled == 1, det);
    }

    /* 2. the same figure, wall gone. It draws, and the far plane covers it. */
    {
        build_world(0, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15), MS_FIX(96), MS_FIX(30), 4, 0 };
        const ms_cull_res_t cu = frame(&cam, &spr, 1, 96);
        snprintf(det, sizeof det, "far %.0f px, %u sprite px, %u culled, 80 px of depth",
                 (double)cu.far / 65536.0, R.st.sprite_px, R.st.spr_culled);
        check("the same figure with the wall gone draws, inside the far plane",
              R.st.sprite_px > 0 && R.st.spr_culled == 0 && cu.far >= MS_FIX(80), det);
    }

    /* 3. half behind a block is still an object. Its visible columns draw and the
     *    blocked ones are counted as occluded -- the per-column test has to
     *    survive at draw time even though the object passed the offer test. */
    {
        build_world(0, 1);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        ms_r3d_sprite_t spr = { MS_FIX(60), MS_FIX(15), MS_FIX(70), MS_FIX(30), 4, 0 };
        const ms_cull_res_t cu = frame(&cam, &spr, 1, 96);
        snprintf(det, sizeof det, "%u sprite px, %u occluded px, %u culled",
                 R.st.sprite_px, R.st.occluded, R.st.spr_culled);
        check("a billboard half behind a wall draws its visible half",
              R.st.sprite_px > 0 && R.st.occluded > 0 && R.st.spr_culled == 0, det);
    }

    /* 4. the far plane cannot exceed the world it is looking at. This is the
     *    claim the pre-fix render broke outright: it emitted 1312 px in a corridor
     *    768 px long, and 792 px in a room 168 px deep. A sweep with figures
     *    standing behind the block, so the offer path is exercised every frame. */
    {
        ms_fix worst = 0;
        int culled = 0, n = 0;
        const ms_fix limit = (ms_fix)(GH * 8) * MS_FIX_ONE;
        const ms_fix step = MS_CULL_STEP * MS_FIX_ONE;
        for (int z = 16; z < 170; z += 6) {
            build_world(0, 1);
            ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(z));
            ms_r3d_sprite_t spr[4] = {
                { MS_FIX(40), MS_FIX(15), (ms_fix)(z + 20) * MS_FIX_ONE, MS_FIX(30), 4, 0 },
                { MS_FIX(44), MS_FIX(15), (ms_fix)(z + 34) * MS_FIX_ONE, MS_FIX(30), 4, 0 },
                { MS_FIX(96), MS_FIX(15), (ms_fix)(z + 60) * MS_FIX_ONE, MS_FIX(30), 4, 0 },
                { MS_FIX(60), MS_FIX(15), (ms_fix)(z + 90) * MS_FIX_ONE, MS_FIX(30), 4, 0 },
            };
            const ms_cull_res_t cu = frame(&cam, spr, 4, 96);
            ms_fix q = (cu.far / step) * step;
            if (q > limit) q = limit;          /* reported, not clamped: worst keeps it */
            if (cu.far > worst) worst = cu.far;
            culled += (int)R.st.spr_culled;
            n++;
        }
        snprintf(det, sizeof det, "%d frames, deepest far plane %.0f px, world %d px, %d figures culled",
                 n, (double)worst / 65536.0, GH * 8, culled);
        check("the far plane never exceeds the world", worst <= limit && culled > 0, det);
    }

    /* 5. a figure beyond the end wall. The corridor is 168 px deep from this seat;
     *    the far plane must be that, not the figure's 184. This is the exact
     *    failure the corridor render showed: far 792 px in a 168 px room. */
    {
        build_world(0, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15), MS_FIX(200), MS_FIX(30), 4, 0 };
        const ms_cull_res_t cu = frame(&cam, &spr, 1, 96);
        /* The expected distance is the end wall's own depth from where the camera
         * actually ended up, not a number I did by hand: ms_cam owns placement,
         * and a test that hard-codes arithmetic it cannot see is testing itself. */
        const ms_fix endz = (ms_fix)((GH - 1) * 8) * MS_FIX_ONE;
        const ms_fix step = MS_CULL_STEP * MS_FIX_ONE;
        const ms_fix d = endz - cam.z;
        const ms_fix expect = d > step ? (d / step) * step : step;
        snprintf(det, sizeof det, "far %.0f px, end wall at %.0f, %u columns, sprite %u px / %u culled",
                 (double)cu.far / 65536.0, (double)expect / 65536.0, R.st.cols,
                 R.st.sprite_px, R.st.spr_culled);
        /* Quantization is downward by design (an 8 px far plane keeps the fog ramp
         * from shimmering), so the plane may sit up to one cell inside the deepest
         * thing it draws. One cell, not "approximately": more than that is a bug. */
        const ms_fix slack = MS_CULL_STEP * MS_FIX_ONE;
        check("a figure behind the far wall cannot stretch the corridor",
              cu.far <= expect && cu.far + slack >= expect && R.st.cols > 100 &&
              R.st.sprite_px == 0 && R.st.spr_culled == 1, det);
    }

    /* 6. two figures that overlap on screen: the nearer one wins, in either list
     *    order. The per-column depth test knows about walls and nothing else, so
     *    without painter's order the frame draws whichever figure came later in
     *    the caller's array -- and the caller's array is in no particular order.
     *    Two actors passing each other then swap which is in front as the camera
     *    moves, which is invisible in a still frame and obvious in motion.
     *
     *    The check is a pixel comparison against a frame containing only the near
     *    figure: the far one is smaller and perfectly centred on it, so in a
     *    correct frame it is covered completely and contributes nothing. */
    {
        build_world(0, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        ms_r3d_sprite_t near_s = { MS_FIX(64), MS_FIX(15), MS_FIX(80),  MS_FIX(40), 4, 0 };
        ms_r3d_sprite_t far_s  = { MS_FIX(64), MS_FIX(15), MS_FIX(120), MS_FIX(40), 1, 0 };
        static uint16_t fb_ref[MS_R3D_W * MS_R3D_H];

        frame(&cam, &near_s, 1, 96);
        memcpy(fb_ref, fb, sizeof fb_ref);

        ms_r3d_sprite_t nf[2] = { near_s, far_s };
        frame(&cam, nf, 2, 96);
        const int d_nf = count_diff(fb, fb_ref);

        ms_r3d_sprite_t fn[2] = { far_s, near_s };
        frame(&cam, fn, 2, 96);
        const int d_fn = count_diff(fb, fb_ref);

        snprintf(det, sizeof det, "%d px differ near-then-far, %d far-then-near (0 = order-independent)",
                 d_nf, d_fn);
        check("the nearer of two overlapping figures wins in either list order",
              d_nf == 0 && d_fn == 0, det);
    }

    /* 7. a figure walking into the camera must not disappear before it reaches it.
     *    Two things used to fire at the same distance, which is why it read as one
     *    bug: the sprite was dropped at the camera's 8 px near plane, and its cost
     *    was billed as the whole projected box even when most of that box was off
     *    screen, so it blew the pixel budget first. Measured by walking a figure in
     *    one pixel at a time and asking when the frame stops containing any of it. */
    {
        int first_gap = 0, last_drawn = 0;
        static unsigned area[64];
        memset(area, 0, sizeof area);
        for (int z = 60; z >= 1; z--) {
            build_world(0, 0);
            ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
            ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15),
                                    (ms_fix)(16 + z) * MS_FIX_ONE, MS_FIX(30), 4, 0 };
            frame(&cam, &spr, 1, 96);
            area[z < 64 ? z : 0] = R.st.sprite_px;
            if (R.st.sprite_px) last_drawn = z;
            else if (!first_gap && z > 2) first_gap = z;
        }
        snprintf(det, sizeof det,
                 "drawn 60..%d px; %u px of a %u px frame at 8 px, %u at 3 px; "
                 "first missing distance %d px",
                 last_drawn, area[8], (unsigned)(MS_R3D_W * MS_R3D_H), area[3], first_gap);
        /* 3 px is the last drawn: 2 px is the billboard's own near plane, and a
         * card there is 2 px in front of the eye -- inside the viewer's own head.
         * The claim under test is that there is no GAP before that: the old build
         * stopped at 9 px. */
        check("a figure walking into the camera draws until it is at the camera",
              first_gap == 0 && last_drawn == 3, det);
    }

    /* With a path prefix, write the approach as a strip: a figure walking in from
     * 9 px to 2 px, one frame per pixel of travel. The pop was only ever visible
     * across frames, never in one. */
    if (argc > 1) {
        static uint16_t bgfb[MS_R3D_W * MS_R3D_H];
        const size_t mid = (size_t)(MS_R3D_H / 2) * MS_R3D_W + MS_R3D_W / 2;
        build_world(0, 0);
        ms_cam_t cam0 = cam_at(MS_FIX(64), MS_FIX(16));
        frame(&cam0, NULL, 0, 96);
        memcpy(bgfb, fb, sizeof bgfb);
        for (int z = 9; z >= 2; z--) {
            build_world(0, 0);
            ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
            ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15),
                                    (ms_fix)(16 + z) * MS_FIX_ONE, MS_FIX(30), 4, 0 };
            frame(&cam, &spr, 1, 96);
            char path[256];
            snprintf(path, sizeof path, "%s_%02d.ppm", argv[1], z);
            dump_ppm(path);
            printf("  %2d px: %u sprite px, %u culled, centre %04x, background %04x\n",
                   z, R.st.sprite_px, R.st.spr_culled, fb[mid], bgfb[mid]);
        }
    }

    /* 8. a figure coming at the eye dissolves instead of cutting. The near-plane
     *    fix moved the pop from 8 px to 2 px; it did not remove it, because at 2 px
     *    the figure is wider than the frame and the frame before it disappears is a
     *    solid block of one texture. Measured on the centre pixel, which is where
     *    the viewer is looking: as the figure walks in, that pixel must move
     *    steadily from the object's colour toward the corridor's, and sit strictly
     *    between them while it does -- a cut is a pixel that jumps. */
    {
        static uint16_t bgfb[MS_R3D_W * MS_R3D_H];
        const size_t mid = (size_t)(MS_R3D_H / 2) * MS_R3D_W + MS_R3D_W / 2;
        build_world(0, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        frame(&cam, NULL, 0, 96);
        memcpy(bgfb, fb, sizeof bgfb);
        const uint16_t bg = bgfb[mid];

        uint16_t opaque = 0;
        int prev = -1, mono = 1, between = 1, distinct = 0;
        char row[200] = "";
        for (int z = 9; z >= 3; z--) {
            build_world(0, 0);
            cam = cam_at(MS_FIX(64), MS_FIX(16));
            ms_r3d_sprite_t spr = { MS_FIX(64), MS_FIX(15),
                                    (ms_fix)(16 + z) * MS_FIX_ONE, MS_FIX(30), 4, 0 };
            frame(&cam, &spr, 1, 96);
            const uint16_t px = fb[mid];
            if (z >= 8) { opaque = px; continue; }   /* the dissolve starts below 8 */
            const int d = chan_dist(px, bg);
            const int full = chan_dist(opaque, bg);
            /* The closer it is, the more it has blended toward what is behind it,
             * so the distance from the background must FALL, not rise. First written
             * the other way round, which failed on a dissolve that was working. */
            if (prev >= 0 && d > prev) mono = 0;
            if (!(d > 0 && d < full)) between = 0;
            if (d != prev) distinct++;
            prev = d;
            const size_t left = sizeof row - strlen(row);
            snprintf(row + strlen(row), left, " %dpx:%d", z, d);
        }
        snprintf(det, sizeof det, "%s of an opaque %d (must fall, stay partial):%s",
                 row[0] ? "partials" : "none", chan_dist(opaque, bg), row);
        check("a figure coming at the eye dissolves instead of cutting",
              mono && between && distinct >= 4, det);
    }

    /* 9. ... and the same mechanism is general per-object opacity, not a near
     *    hack: a caller's alpha at a distance where no dissolve applies must land
     *    halfway between the object and what is behind it. This is what makes
     *    ghosts, death dissolves and teleports possible without touching the
     *    texture format. */
    {
        static uint16_t bgfb[MS_R3D_W * MS_R3D_H];
        const size_t mid = (size_t)(MS_R3D_H / 2) * MS_R3D_W + MS_R3D_W / 2;
        build_world(0, 0);
        ms_cam_t cam = cam_at(MS_FIX(64), MS_FIX(16));
        frame(&cam, NULL, 0, 96);
        memcpy(bgfb, fb, sizeof bgfb);
        const uint16_t bg = bgfb[mid];

        ms_r3d_sprite_t solid = { MS_FIX(64), MS_FIX(15), MS_FIX(96), MS_FIX(30), 4, 0 };
        frame(&cam, &solid, 1, 96);
        const int full = chan_dist(fb[mid], bg);

        ms_r3d_sprite_t half = { MS_FIX(64), MS_FIX(15), MS_FIX(96), MS_FIX(30), 4, 16 };
        frame(&cam, &half, 1, 96);
        const int d = chan_dist(fb[mid], bg);

        const int want = full / 2, slack = full / 5 + 1;
        snprintf(det, sizeof det,
                 "alpha 16/32 gives %d of an opaque %d (want ~%d, +-%d)",
                 d, full, want, slack);
        check("a caller's alpha blends an object into what is behind it",
              full > 0 && d > 0 && d - want <= slack && want - d <= slack, det);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails,
           fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
