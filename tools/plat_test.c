/* SPDX-License-Identifier: Apache-2.0
 * Mosaic — tools/plat_test.c: the platformer runtime's acceptance test.
 *
 * UB-001 asks for six verbs and measured input latency; UB-003 asks for four
 * surface kinds. This harness answers both with numbers instead of a claim: it
 * drives the same ms_plat_update the console runs, on a fixed test room, and
 * checks the arithmetic that decides whether the room is playable.
 *
 * Room (40x22 cells of 8 px):
 *   floor row 20, one-way row 16 cols 3-9, pillar col 12 rows 10-19,
 *   slope row 19 cols 20-23, spikes row 19 cols 33-35.
 */
#include "mosaic/ms_plat.h"
#include <stdio.h>
#include <string.h>

static int fails;

static void check(const char *what, int ok, const char *detail)
{
    printf("  %-44s %s   %s\n", what, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

static void set(ms_room_t *r, int cx, int cy, int k)
{
    if (cx < 0 || cy < 0 || cx >= (int)r->w || cy >= (int)r->h) return;
    r->cell[(size_t)cy * r->w + cx] = (uint8_t)k;
}

static void build_room(ms_room_t *r)
{
    memset(r, 0, sizeof(*r));
    r->w = 40; r->h = 22;
    for (int c = 0; c < 40; c++) { set(r, c, 0, MS_CELL_SOLID); set(r, c, 21, MS_CELL_SOLID); }
    for (int y = 0; y < 22; y++) { set(r, 0, y, MS_CELL_SOLID); set(r, 39, y, MS_CELL_SOLID); }
    for (int c = 1; c < 39; c++) set(r, c, 20, MS_CELL_SOLID);
    for (int c = 3; c <= 9; c++) set(r, c, 16, MS_CELL_ONEWAY);
    for (int y = 10; y <= 19; y++) set(r, 12, y, MS_CELL_SOLID);
    for (int c = 20; c <= 23; c++) set(r, c, 19, MS_CELL_SLOPE_R);
    for (int c = 33; c <= 35; c++) set(r, c, 19, MS_CELL_HAZARD);
}

static void step(ms_plat_t *pl, int frames, uint16_t held, uint16_t pressed_at0)
{
    for (int i = 0; i < frames; i++) {
        ms_input_t in;
        memset(&in, 0, sizeof(in));
        in.held = held;
        in.pressed = (i == 0) ? pressed_at0 : 0;
        ms_plat_update(pl, &in);
    }
}

int main(void)
{
    ms_room_t room;
    build_room(&room);
    const int floor = 20 * 8;

    printf("plat_test — ms_plat on a 40x22 room, 60 Hz fixed step\n\n");

    /* ---- 1. stand ------------------------------------------------------- */
    ms_plat_t a;
    ms_plat_spawn(&a, &room, 200, floor);
    step(&a, 120, 0, 0);
    char buf[96];
    snprintf(buf, sizeof(buf), "feet y=%d (floor %d), on_ground=%d",
             (int)(a.p.y >> 16), floor, a.p.on_ground);
    check("stand 120 frames: no sink, no drift", (a.p.y >> 16) == floor && a.p.on_ground, buf);

    /* ---- 2. input latency ---------------------------------------------- */
    ms_plat_t b;
    ms_plat_spawn(&b, &room, 200, floor);
    ms_input_t in; memset(&in, 0, sizeof(in));
    in.held = MS_BTN_RIGHT; in.pressed = MS_BTN_RIGHT;
    ms_plat_update(&b, &in);
    snprintf(buf, sizeof(buf), "vx after 1 frame = %d/65536", (int)b.p.vx);
    check("input latency: velocity on the same frame", b.p.vx > 0, buf);

    /* ---- 3. run speed --------------------------------------------------- */
    ms_plat_t c;
    ms_plat_spawn(&c, &room, 140, floor);
    const int x0 = (int)(c.p.x >> 16);
    step(&c, 40, MS_BTN_RIGHT, 0);
    snprintf(buf, sizeof(buf), "vx=%d, travelled %d px in 40 frames",
             (int)c.p.vx, (int)(c.p.x >> 16) - x0);
    check("run: reaches 2.2 px/frame, covers ground",
          c.p.vx == 144179 && ((int)(c.p.x >> 16) - x0) > 55, buf);

    /* ---- 4. jump height -------------------------------------------------- */
    ms_plat_t d;
    ms_plat_spawn(&d, &room, 200, floor);
    int apex = floor;
    {
        ms_input_t j; memset(&j, 0, sizeof(j));
        j.pressed = MS_BTN_A;
        ms_plat_update(&d, &j);
        for (int i = 0; i < 70; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&d, &n);
            if ((int)(d.p.y >> 16) < apex) apex = (int)(d.p.y >> 16);
        }
    }
    snprintf(buf, sizeof(buf), "apex %d px above the floor (predicted 37)", floor - apex);
    check("jump: apex inside the design window", floor - apex >= 33 && floor - apex <= 42, buf);
    check("jump: lands again and recharges", d.p.on_ground && d.p.jumps == 2, "on_ground, 2 jumps");

    /* ---- 5. double jump -------------------------------------------------- */
    ms_plat_t e;
    ms_plat_spawn(&e, &room, 200, floor);
    int apex2 = floor;
    {
        ms_input_t j; memset(&j, 0, sizeof(j));
        j.pressed = MS_BTN_A;
        ms_plat_update(&e, &j);
        for (int i = 0; i < 12; i++) { ms_input_t n; memset(&n, 0, sizeof(n)); ms_plat_update(&e, &n);
                                       if ((int)(e.p.y >> 16) < apex2) apex2 = (int)(e.p.y >> 16); }
        ms_input_t j2; memset(&j2, 0, sizeof(j2)); j2.pressed = MS_BTN_A;
        ms_plat_update(&e, &j2);
        for (int i = 0; i < 60; i++) { ms_input_t n; memset(&n, 0, sizeof(n)); ms_plat_update(&e, &n);
                                       if ((int)(e.p.y >> 16) < apex2) apex2 = (int)(e.p.y >> 16); }
    }
    snprintf(buf, sizeof(buf), "double-jump apex %d px vs single 37", floor - apex2);
    check("double jump: gains real height", floor - apex2 > (floor - apex) + 15, buf);

    /* ---- 6. dash --------------------------------------------------------- */
    ms_plat_t f;
    ms_plat_spawn(&f, &room, 200, floor);
    const int dx0 = (int)(f.p.x >> 16);
    step(&f, 2, 0, 0);
    step(&f, 1, 0, MS_BTN_B);
    step(&f, 20, 0, 0);
    snprintf(buf, sizeof(buf), "dash moved %d px in 21 frames", (int)(f.p.x >> 16) - dx0);
    check("dash: burst of ~47 px", ((int)(f.p.x >> 16) - dx0) >= 44, buf);

    /* ---- 7. one-way platform --------------------------------------------- */
    ms_plat_t g;
    ms_plat_spawn(&g, &room, 56, floor);       /* under the row-16 platform */
    {
        ms_input_t j; memset(&j, 0, sizeof(j)); j.pressed = MS_BTN_A;
        ms_plat_update(&g, &j);
        for (int i = 0; i < 90; i++) { ms_input_t n; memset(&n, 0, sizeof(n)); ms_plat_update(&g, &n); }
    }
    snprintf(buf, sizeof(buf), "landed at y=%d (platform top 128)", (int)(g.p.y >> 16));
    check("one-way: jumps through, lands on top",
          (g.p.y >> 16) == 16 * 8 && g.p.on_ground, buf);

    /* ---- 8. slope -------------------------------------------------------- */
    ms_plat_t h;
    ms_plat_spawn(&h, &room, 150, floor);
    int miny = floor;
    for (int k = 0; k < 40; k++) {
        ms_input_t sr; memset(&sr, 0, sizeof(sr)); sr.held = MS_BTN_RIGHT;
        ms_plat_update(&h, &sr);
        if ((int)(h.p.y >> 16) < miny) miny = (int)(h.p.y >> 16);
    }
    snprintf(buf, sizeof(buf), "climbed to y=%d (floor %d) on the ramp", miny, floor);
    check("slope: walking right climbs the ramp", miny < floor - 3, buf);

    /* ---- 9. hazard ------------------------------------------------------- */
    ms_plat_t i2;
    ms_plat_spawn(&i2, &room, 200, floor);
    int hurt = 0, hp_before = i2.p.hp;
    for (int k = 0; k < 40; k++) {
        ms_input_t in2; memset(&in2, 0, sizeof(in2));
        in2.held = MS_BTN_RIGHT;
        ms_plat_update(&i2, &in2);
        if (i2.events & MS_PEV_HURT) hurt = 1;
    }
    snprintf(buf, sizeof(buf), "hp %d -> %d, hurt event %d", hp_before, i2.p.hp, hurt);
    check("hazard: spikes hurt and cost a hit point", hurt && i2.p.hp == hp_before - 1, buf);

    /* ---- 10. wall cling -------------------------------------------------- */
    ms_plat_t j2;
    ms_plat_spawn(&j2, &room, 140, floor);
    int clung = 0;
    ms_fix slowest = 0;
    for (int k = 0; k < 70; k++) {
        ms_input_t in3; memset(&in3, 0, sizeof(in3));
        in3.held = MS_BTN_LEFT;
        in3.pressed = (k == 0) ? MS_BTN_A : 0;
        ms_plat_update(&j2, &in3);
        if (j2.p.cling) { clung = 1; if (j2.p.vy > slowest) slowest = j2.p.vy; }
    }
    snprintf(buf, sizeof(buf), "cling=%d, max fall while clinging %d/65536", clung, (int)slowest);
    check("wall cling: airborne against the pillar, falls slowly", clung && slowest <= 58982, buf);

    /* ---- 11. solid ------------------------------------------------------- */
    snprintf(buf, sizeof(buf), "solid(200,160)=%d empty(200,100)=%d",
             ms_room_solid(&room, 200, 160), ms_room_solid(&room, 200, 100));
    check("PLAT-035 query: solid vs open air",
          ms_room_solid(&room, 200, 160) == 1 && ms_room_solid(&room, 200, 100) == 0, buf);

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
