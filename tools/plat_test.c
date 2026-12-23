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
 *
 * `build_actor_room` adds the one husk (UB-004) at cell 26,19 - x=212, feet on
 * the floor - so the enemy checks run against the same geometry as the rest.
 */
#include "mosaic/ms_plat.h"
#include "mosaic/ms_occ.h"
#include "mosaic/ms_host.h"
#include "mosaic/ms_game.h"
#include "mosaic/ms_vm.h"
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_game.h"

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

/* The same floor and walls, with the lane cleared and one husk at x=212. The
 * enemy checks are about the husk's timing, not about the ramp the movement
 * checks use, so the lane between the two walls is flat and empty. */
static void build_actor_room(ms_room_t *r)
{
    build_room(r);
    for (int c = 1; c <= 38; c++) {
        set(r, c, 19, MS_CELL_EMPTY);
        set(r, c, 18, MS_CELL_EMPTY);
    }
    for (int y = 10; y <= 19; y++) set(r, 12, y, MS_CELL_EMPTY);
    r->n_spawn = 1;
    r->spawn[0].x = 26;
    r->spawn[0].y = 19;
    r->spawn[0].kind = MS_ACT_HUSK;
    r->spawn[0].dir = 1;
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

    /* ---- 12-16. UB-004: the husk --------------------------------------- */
    ms_room_t ar;
    build_actor_room(&ar);

    /* 12. patrol: it moves, it turns at terrain, it never walks off a ledge */
    {
        ms_plat_t k;
        ms_plat_spawn(&k, &ar, 60, floor);          /* 152 px away: unseen */
        int turns = 0, x0 = (int)(k.act[0].x >> 16);
        int last = k.act[0].face;
        for (int i = 0; i < 600; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&k, &n);
            if (k.act[0].face != last) { turns++; last = k.act[0].face; }
        }
        const int ax = (int)(k.act[0].x >> 16);
        snprintf(buf, sizeof(buf), "moved %d px, %d turns, still at y=%d",
                 ax - x0, turns, (int)(k.act[0].y >> 16));
        check("husk: patrols, turns at terrain, stays on the floor",
              ax != x0 && turns >= 1 && (k.act[0].y >> 16) == floor, buf);
    }

    /* 13. the teach: a 30-frame wind-up, and standing still is not dodging */
    {
        ms_plat_t d;
        ms_plat_spawn(&d, &ar, 252, floor);         /* 40 px right, in sight */
        int wound = 0, windup_len = 0, drifted = 0;
        int wx = (int)(d.act[0].x >> 16);
        for (int i = 0; i < 24; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&d, &n);
            if (d.act[0].state == MS_ACT_WINDUP) {
                if (!wound) { wound = 1; wx = (int)(d.act[0].x >> 16); }
                windup_len++;
                if ((int)(d.act[0].x >> 16) != wx) drifted = 1;
            }
        }
        /* now walk out of it: 40 frames of the warning is more than enough */
        int hurt = 0;
        for (int i = 0; i < 60; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            n.held = MS_BTN_RIGHT;
            ms_plat_update(&d, &n);
            if (d.events & MS_PEV_HURT) hurt = 1;
        }
        snprintf(buf, sizeof(buf), "wind-up %d frames, moved %d, hp %d",
                 windup_len, drifted, d.p.hp);
        check("telegraph: stands still, then walking out is enough",
              wound && windup_len >= 24 && !drifted && !hurt && d.p.hp == 3, buf);
    }

    /* 14. standing in the telegraph costs a hit point */
    {
        ms_plat_t h2;
        ms_plat_spawn(&h2, &ar, 252, floor);
        int hurt = 0;
        for (int i = 0; i < 70; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&h2, &n);
            if (h2.events & MS_PEV_HURT) hurt = 1;
        }
        snprintf(buf, sizeof(buf), "hp %d after the lunge", h2.p.hp);
        check("husk: a lunge you did not dodge costs 1 hp", hurt && h2.p.hp == 2, buf);
    }

    /* 15. the spin is the counter: it kills, and costs nothing */
    {
        ms_plat_t s;
        ms_plat_spawn(&s, &ar, 236, floor);
        int killed = 0, hurt = 0;
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            n.held = MS_BTN_LEFT;
            if (i == 0) n.pressed = MS_BTN_R;
            ms_plat_update(&s, &n);
            if (s.events & MS_PEV_KILL) killed = 1;
            if (s.events & MS_PEV_HURT) hurt = 1;
        }
        snprintf(buf, sizeof(buf), "killed=%d, hurt=%d, hp %d, alive=%d",
                 killed, hurt, s.p.hp, s.act[0].alive);
        check("counter: spin kills the husk without taking a hit",
              killed && !hurt && s.p.hp == 3, buf);
    }

    /* 16. the stomp: falling on it kills it and bounces you */
    {
        ms_plat_t m;
        ms_plat_spawn(&m, &ar, 212, floor - 24);
        int killed = 0, bounced = 0;
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&m, &n);
            if (m.events & MS_PEV_KILL) killed = 1;
            if (m.p.vy < 0) bounced = 1;
        }
        snprintf(buf, sizeof(buf), "killed=%d, bounced=%d, hp %d", killed, bounced, m.p.hp);
        check("stomp: dropping on the husk kills it, you bounce",
              killed && bounced && m.p.hp == 3, buf);
    }

    /* 17. the counter is not spammable */
    {
        ms_room_t ar2;
        build_actor_room(&ar2);
        ar2.n_spawn = 0;                    /* no enemy: just the verb        */
        ms_plat_t q;
        ms_plat_spawn(&q, &ar2, 200, floor);
        int spins = 0;
        for (int i = 0; i < 60; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if ((i % 4) == 0) n.pressed = MS_BTN_R;
            ms_plat_update(&q, &n);
            if (q.events & MS_PEV_SPIN) spins++;
        }
        snprintf(buf, sizeof(buf), "%d spins in 60 frames of mashing (13 without a cost)", spins);
        check("spin: costs a cooldown, so the telegraph matters", spins <= 2 && spins >= 1, buf);
    }

    /* 18-20. UB-002: the room shapes and the animation clock -------------- */
    {
        /* v2 round trip: what the build writes is what the runtime reads */
        static uint8_t blob[2048];
        ms_room_t src, dst;
        build_actor_room(&src);
        src.player_anim = 0; src.player_sheet = 0;
        src.spawn[0].anim_base = 5; src.spawn[0].sheet = 0;
        const size_t cells = 8u + (size_t)src.w * src.h;
        blob[0] = (uint8_t)(src.w & 0xFF); blob[1] = (uint8_t)(src.w >> 8);
        blob[2] = (uint8_t)(src.h & 0xFF); blob[3] = (uint8_t)(src.h >> 8);
        blob[4] = 20; blob[5] = 0; blob[6] = 200; blob[7] = 0;
        memcpy(blob + 8, src.cell, cells - 8);
        blob[cells] = src.player_anim; blob[cells + 1] = src.player_sheet;
        blob[cells + 2] = src.n_spawn;
        blob[cells + 3] = src.spawn[0].x; blob[cells + 4] = src.spawn[0].y;
        blob[cells + 5] = src.spawn[0].kind; blob[cells + 6] = src.spawn[0].dir;
        blob[cells + 7] = src.spawn[0].anim_base; blob[cells + 8] = src.spawn[0].sheet;
        const size_t v2sz = cells + 3u + 6u;
        int sx = 0, sy = 0;
        const int rc2 = ms_room_unpack(&dst, blob, v2sz, &sx, &sy);
        snprintf(buf, sizeof(buf), "rc=%d w=%d n=%d anim=%d sheet=%d spawn anim=%d cell[206]=%d",
                 rc2, dst.w, dst.n_spawn, dst.player_anim, dst.player_sheet,
                 dst.n_spawn ? dst.spawn[0].anim_base : -1, dst.cell[206]);
        check("room v2: player track and per-actor track round-trip",
              rc2 == 0 && dst.w == src.w && dst.n_spawn == 1 &&
              dst.player_anim == 0 && dst.spawn[0].anim_base == 5 &&
              dst.spawn[0].sheet == 0 && dst.cell[206] == src.cell[206], buf);

        /* v1 still decodes: 4-byte records, no tracks */
        blob[cells] = 1;
        blob[cells + 1] = src.spawn[0].x; blob[cells + 2] = src.spawn[0].y;
        blob[cells + 3] = src.spawn[0].kind; blob[cells + 4] = src.spawn[0].dir;
        ms_room_t old;
        memset(&old, 0, sizeof(old));
        const int rc1 = ms_room_unpack(&old, blob, cells + 5u, &sx, &sy);
        snprintf(buf, sizeof(buf), "rc=%d n=%d anim=%d (want 1, 255)", rc1, old.n_spawn,
                 old.n_spawn ? old.spawn[0].anim_base : -1);
        check("room v1: an older cart still decodes, with no track",
              rc1 == 0 && old.n_spawn == 1 && old.spawn[0].anim_base == 0xFF, buf);
    }

    {
        /* the clock: counts inside a state, resets when the track changes.
         * A player walking then jumping must not keep the walk count, or the
         * air frame would start mid-cycle and the takeoff would look dropped. */
        ms_room_t cr;
        build_actor_room(&cr);
        cr.n_spawn = 1;
        ms_plat_t a;
        ms_plat_spawn(&a, &cr, 60, floor);
        int walk_frames = 0;
        for (int i = 0; i < 20; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            n.held = MS_BTN_RIGHT;
            ms_plat_update(&a, &n);
        }
        walk_frames = a.p.anim_t;
        const uint8_t key_walk = a.p.anim_key;
        ms_input_t up; memset(&up, 0, sizeof(up));
        up.pressed = MS_BTN_A;
        ms_plat_update(&a, &up);
        const uint8_t key_air = a.p.anim_key;
        const int reset = a.p.anim_t;
        /* and the husk: its clock must reset when it stops to telegraph */
        ms_plat_t k;
        ms_plat_spawn(&k, &cr, 172, floor);
        int saw_walk = 0, saw_windup = 0, moved = 0;
        uint8_t last_state = 0xFF;
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            ms_plat_update(&k, &n);
            if (k.act[0].state != last_state) {
                if (last_state == MS_ACT_WALK && k.act[0].state == MS_ACT_WINDUP) {
                    saw_walk = 1; moved = k.act[0].anim_t;
                }
                last_state = k.act[0].state;
            }
            if (k.act[0].state == MS_ACT_WINDUP && k.act[0].anim_t < 255) saw_windup = 1;
        }
        snprintf(buf, sizeof(buf), "walk %d frames (key %d), after jump key %d t=%d; husk reset t=%d",
                 walk_frames, key_walk, key_air, reset, moved);
        check("anim clock: counts per track, resets on a track change",
              walk_frames >= 15 && key_walk == 1 && key_air == 2 && reset <= 1 && moved <= 1 && saw_windup, buf);
    }

    /* 22-24. FR-2: the stride, asserted rather than measured ------------- */
    {
        /* the husk's wind-up exactly as tracks.txt declares it: 6,4,6,4,6.
         * This is the assertion that was missing while the strobe was verified
         * by counting pixels - which caught the bug but cannot catch a
         * regression. */
        ms_anim_t strobe = { 6, 2, 10, 1, -2, 0 };
        const unsigned a0 = ms_anim_frame(&strobe, 0), a6 = ms_anim_frame(&strobe, 6);
        const unsigned a12 = ms_anim_frame(&strobe, 12), a18 = ms_anim_frame(&strobe, 18);
        snprintf(buf, sizeof(buf), "t=0,6,12,18 -> %u,%u,%u,%u (want 6,4,6,4)",
                 a0, a6, a12, a18);
        check("stride -2: the wind-up flashes back to the walk frame",
              a0 == 6 && a6 == 4 && a12 == 6 && a18 == 4, buf);

        /* stride 0 is unsigned in the record: 0 means 1, never "freeze".
         * fps 0 means the default rate, never "never advance". */
        ms_anim_t flat = { 0, 4, 0, 1, 0, 0 };
        const unsigned b0 = ms_anim_frame(&flat, 0), b8 = ms_anim_frame(&flat, 8);
        const unsigned b16 = ms_anim_frame(&flat, 16);
        snprintf(buf, sizeof(buf), "t=0,8,16 -> %u,%u,%u (want 0,1,2 at 8 fps)",
                 b0, b8, b16);
        check("stride 0 steps one frame; fps 0 is the 8 fps default",
              b0 == 0 && b8 == 1 && b16 == 2, buf);

        /* a stride that would index below zero clamps instead of wrapping into
         * an unrelated part of the sheet */
        ms_anim_t under = { 1, 2, 30, 1, -8, 0 };
        const unsigned u0 = ms_anim_frame(&under, 0), u2 = ms_anim_frame(&under, 2);
        snprintf(buf, sizeof(buf), "t=0,2 -> %u,%u (want 1, 0 - clamped, not wrapped)",
                 u0, u2);
        check("a backwards stride clamps at frame 0", u0 == 1 && u2 == 0, buf);
    }

    /* 25-28. FR-2: frame events ------------------------------------------ */
    {
        /* ids 0..4 are idle, walk, air, slide, spin - the runtime's key indexes
         * this table straight, which is what makes base + key valid. */
        static ms_anim_t ptr[5] = {
            { 0, 1, 0, 0, 1, 0 },   /* idle                                    */
            { 1, 2, 8, 1, 1, 0 },   /* walk: frames 1,2 at 8 fps               */
            { 3, 1, 0, 0, 1, 0 },   /* air                                     */
            { 3, 1, 0, 0, 1, 0 },   /* slide                                   */
            { 3, 1, 0, 0, 1, 0 }    /* spin: ONE frame                          */
        };
        static ms_anim_event_t pev[3] = {
            { 1, 1, MS_TEV_FOOTSTEP, 0 },
            { 1, 2, MS_TEV_FOOTSTEP, 0 },
            { 4, 3, MS_TEV_FOOTSTEP, 0 }   /* on the one-frame track */
        };
        ms_room_t er; build_room(&er);
        ms_plat_t a; ms_plat_spawn(&a, &er, 60, floor);
        a.player_anim = 0;
        ms_plat_set_tracks(&a, ptr, 5);
        ms_plat_set_events(&a, pev, 3);

        int steps = 0, walking = 0;
        for (int i = 0; i < 60; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if (i == 0) n.pressed = MS_BTN_RIGHT;
            n.held = MS_BTN_RIGHT;
            ms_plat_update(&a, &n);
            if (a.p.ev & MS_TEV_FOOTSTEP) steps++;
            if (a.p.anim_key == 1) walking++;
        }
        /* The test room's pillar stops the walk after ~17 ticks, so the count
         * is small by geometry, not by failure. What the check has to prove is
         * the RATE: one event per ~7.5 ticks (8 fps, 2-frame cycle) is a pulse;
         * one per tick would be 17. */
        snprintf(buf, sizeof(buf), "%d footsteps in %d walking ticks (7.5 ticks apart, not 1)",
                 steps, walking);
        check("a footstep fires per walk frame arrival, not per tick",
              steps >= 2 && steps <= 5 && steps * 4 <= walking, buf);

        /* the spin track holds one frame, so its event can fire on arrival and
         * then never again - which is the difference between a pulse and a
         * per-tick permission */
        int spin_steps = 0, spin_ticks = 0;
        ms_plat_t b; ms_plat_spawn(&b, &er, 60, floor);
        b.player_anim = 0;
        ms_plat_set_tracks(&b, ptr, 5);
        ms_plat_set_events(&b, pev, 3);
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if (i == 0) n.pressed = MS_BTN_R;
            ms_plat_update(&b, &n);
            if (b.p.anim_key == 4) {
                spin_ticks++;
                if (b.p.ev & MS_TEV_FOOTSTEP) spin_steps++;
            }
        }
        snprintf(buf, sizeof(buf), "%d events over %d held ticks of a one-frame track",
                 spin_steps, spin_ticks);
        check("a held frame fires its event once, not every tick",
              spin_ticks >= 12 && spin_steps <= 1, buf);
    }

    {
        /* the cancel window: a track that opens it on one frame and closes it on
         * another, and a dash inside it ending a committed spin early */
        static ms_anim_t ctr[5] = {
            { 0, 1, 0, 0, 1, 0 },
            { 1, 2, 8, 1, 1, 0 },
            { 3, 1, 0, 0, 1, 0 },
            { 3, 1, 0, 0, 1, 0 },
            { 3, 2, 8, 1, 1, 0 }    /* spin: frames 3,4 at 8 fps */
        };
        static ms_anim_event_t cev[2] = {
            { 4, 4, MS_TEV_CANCEL_OPEN, 0 },
            { 4, 3, MS_TEV_CANCEL_CLOSE, 0 }
        };
        ms_room_t er; build_room(&er);
        ms_plat_t c; ms_plat_spawn(&c, &er, 60, floor);
        c.player_anim = 0;
        ms_plat_set_tracks(&c, ctr, 5);
        ms_plat_set_events(&c, cev, 2);

        int open_ticks = 0, closed_ticks = 0;
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if (i == 0) n.pressed = MS_BTN_R;
            ms_plat_update(&c, &n);
            if (c.p.spinning && c.p.cancel_ok) open_ticks++;
            if (c.p.spinning && !c.p.cancel_ok) closed_ticks++;
        }
        snprintf(buf, sizeof(buf), "window open %d ticks, closed %d ticks during a spin",
                 open_ticks, closed_ticks);
        check("a cancel window opens and closes on the frames the cart names",
              open_ticks >= 3 && closed_ticks >= 3, buf);

        ms_plat_t d2; ms_plat_spawn(&d2, &er, 60, floor);
        d2.player_anim = 0;
        ms_plat_set_tracks(&d2, ctr, 5);
        ms_plat_set_events(&d2, cev, 2);
        int spin_before = -1, spin_after = -1, got = 0;
        for (int i = 0; i < 40; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if (i == 0) n.pressed = MS_BTN_R;
            if (d2.p.spinning && d2.p.cancel_ok && spin_before < 0) {
                spin_before = d2.p.spin_t;
                n.pressed = MS_BTN_B;          /* dash inside the window */
            }
            ms_plat_update(&d2, &n);
            if (d2.events & MS_PEV_CANCEL) { got = 1; spin_after = d2.p.spin_t; }
        }
        snprintf(buf, sizeof(buf), "spin_t %d before the dash, %d after, cancel fired %d",
                 spin_before, spin_after, got);
        check("a dash inside the window ends the spin early",
              spin_before > 0 && got && spin_after == 0, buf);
    }

    /* 29. a window belongs to the track that declared it ------------------ */
    {
        /* A spin track that opens the window and never closes it, then a track
         * change. Before the fix, cancel_ok survived the change and the next
         * spin was cancellable from its first tick - a permission the player
         * never earned, which is exactly what the design forbids. */
        static ms_anim_t wtr[5] = {
            { 0, 1, 0, 0, 1, 0 },
            { 1, 2, 8, 1, 1, 0 },
            { 3, 1, 0, 0, 1, 0 },
            { 3, 1, 0, 0, 1, 0 },
            { 10, 3, 12, 1, 1, 0 }     /* spin: frames 10,11,12 */
        };
        static ms_anim_event_t wev[1] = { { 4, 12, MS_TEV_CANCEL_OPEN, 0 } };
        ms_room_t wr; build_room(&wr);
        ms_plat_t w; ms_plat_spawn(&w, &wr, 60, floor);
        w.player_anim = 0;
        ms_plat_set_tracks(&w, wtr, 5);
        ms_plat_set_events(&w, wev, 1);

        int opened = 0, leaked = 0, starts = 0, cold = 1, prev = w.p.anim_key;
        for (int i = 0; i < 120; i++) {
            ms_input_t n; memset(&n, 0, sizeof(n));
            if (i == 0 || i == 80) n.pressed = MS_BTN_R;   /* two spins */
            ms_plat_update(&w, &n);
            if (w.p.anim_key == 4 && prev != 4) {          /* a spin just started */
                starts++;
                if (w.p.cancel_ok) cold = 0;
            }
            if (w.p.cancel_ok) opened = 1;
            if (w.p.anim_key == 0 && w.p.cancel_ok) leaked++;
            prev = w.p.anim_key;
        }
        snprintf(buf, sizeof(buf),
                 "opened=%d spins=%d cold-start=%d ticks-window-leaked-past-end=%d",
                 opened, starts, cold, leaked);
        check("a cancel window dies with the track that opened it",
              opened && starts == 2 && cold && leaked == 0, buf);
    }

    /* ---- PLAT-034: the level is data, and it can be rewritten ---------- */
    {
        /* A 20x15 room, floor along the bottom row, and a wall column at x=10
         * rising from the floor: its one gap is a door at row 12, which starts
         * shut. The bodies stand on the floor, so the sight line has to cross
         * that door - a door at the top of the screen would be crossed by
         * nothing and would prove nothing. */
        ms_room_t room;
        memset(&room, 0, sizeof room);
        room.w = 20; room.h = 15;
        for (int x = 0; x < 20; x++) room.cell[14 * 20 + x] = MS_CELL_SOLID;
        for (int y = 0; y < 14; y++) room.cell[y * 20 + 10] = MS_CELL_SOLID;
        ms_plat_t pl;
        ms_plat_spawn(&pl, &room, 3 * 8, 14 * 8);   /* feet on the floor */

        ms_occ_world_t w;
        ms_occ_grid_world(&w, pl.room.cell, (int)pl.room.w, (int)pl.room.h, 8,
                          1u << MS_CELL_SOLID);

        /* the door is shut: an eye on the left cannot see a body on the right */
        const int shut_c = ms_occ_clear(&w, 4 * 8, 100, 16 * 8, 100);

        /* and a client is not told where that body is */
        ms_net_ent_t truth[2], seen[MS_NET_MAX_ENT], view[2];
        memset(seen, 0, sizeof seen); memset(truth, 0, sizeof truth);
        truth[0].id = 0; truth[0].x = 4 * 8;  truth[0].y = 14 * 8;
        truth[1].id = 1; truth[1].x = 16 * 8; truth[1].y = 14 * 8;
        uint32_t mask = 0;
        ms_host_filter_view(&w, 4 * 8, 100, truth, 2, 0, seen, &mask, view, 2);
        const int hidden = (view[1].flags & MS_NET_EF_UNSEEN) != 0;

        /* open it ------------------------------------------------ */
        const int old = ms_plat_cell_set(&pl, 10, 12, MS_CELL_EMPTY);
        ms_occ_grid_world(&w, pl.room.cell, (int)pl.room.w, (int)pl.room.h, 8,
                          1u << MS_CELL_SOLID);
        const int open_c = ms_occ_clear(&w, 4 * 8, 100, 16 * 8, 100);
        mask = 0; memset(seen, 0, sizeof seen);
        ms_host_filter_view(&w, 4 * 8, 100, truth, 2, 0, seen, &mask, view, 2);
        const int shown = !(view[1].flags & MS_NET_EF_UNSEEN) && view[1].x == truth[1].x;

        /* and shut again ----------------------------------------- */
        ms_plat_cell_set(&pl, 10, 12, MS_CELL_SOLID);
        ms_occ_grid_world(&w, pl.room.cell, (int)pl.room.w, (int)pl.room.h, 8,
                          1u << MS_CELL_SOLID);
        const int shut_c2 = ms_occ_clear(&w, 4 * 8, 100, 16 * 8, 100);

        snprintf(buf, sizeof(buf), "shut=%d open=%d shut-again=%d old=%d",
                 shut_c, open_c, shut_c2, old);
        check("a cell rewritten by the cart changes sight both ways",
              !shut_c && open_c && !shut_c2 && old == MS_CELL_SOLID, buf);
        check("and the network filter follows the same array",
              hidden && shown, "unseen while shut, live while open");

        /* refusals leave the level alone ----------------------------------- */
        const int before = ms_plat_cell_get(&pl, 10, 12);
        const int neg = ms_plat_cell_set(&pl, -1, 0, MS_CELL_EMPTY);
        const int far = ms_plat_cell_set(&pl, 0, 999, MS_CELL_EMPTY);
        const int bad = ms_plat_cell_set(&pl, 10, 12, 9);
        snprintf(buf, sizeof(buf), "neg=%d far=%d bad=%d cell=%d", neg, far, bad,
                 ms_plat_cell_get(&pl, 10, 12));
        check("out of bounds and unknown kinds are refused, not written",
              neg == -1 && far == -1 && bad == -1 && ms_plat_cell_get(&pl, 10, 12) == before, buf);

        /* pixel form ------------------------------------------------------ */
        check("the pixel form addresses the same cell",
              ms_plat_cell_set_px(&pl, 10 * 8 + 3, 12 * 8 + 5, MS_CELL_HAZARD) == MS_CELL_SOLID &&
              ms_plat_cell_get(&pl, 10, 12) == MS_CELL_HAZARD,
              "px 83,101 -> cell 10,12");
        ms_plat_cell_set(&pl, 10, 12, MS_CELL_SOLID);

        /* closing a door on the player ------------------------------------ */
        ms_plat_spawn(&pl, &room, 5 * 8 + 4, 14 * 8);  /* feet centre on floor */
        const int fx = (int)(pl.p.x >> 16), fy = (int)(pl.p.y >> 16);
        const int feet_cell = ms_plat_cell_get(&pl, fx >> 3, (fy - 1) >> 3);
        ms_plat_cell_set(&pl, fx >> 3, (fy - 1) >> 3, MS_CELL_SOLID);
        const int nx = (int)(pl.p.x >> 16), ny = (int)(pl.p.y >> 16);
        const int still_in = ms_plat_cell_get(&pl, nx >> 3, (ny - 1) >> 3) == MS_CELL_SOLID;
        snprintf(buf, sizeof(buf), "was cell %d, feet %d,%d -> %d,%d, alive=%d",
                 feet_cell, fx, fy, nx, ny, pl.p.alive);
        check("a cell closed on the player pushes him out and does not kill him",
              feet_cell == MS_CELL_EMPTY && !still_in && pl.p.alive, buf);
    }

    /* ---- PLAT-034 through the VM: the opcode is wired to the runtime ---- *
     * Hand-assembled, in the shape tools/rng_test.c uses: a program with one
     * update routine, driven by ms_vm_update. A CELLSET that only existed in a
     * comment would pass a compiled build and fail every cartridge. */
    {
        static ms_game_t g;
        static ms_vm_t  vm;
        static uint8_t  code[64];
        static ms_entity_def_t defs[1];
        static ms_program_t prog;

        memset(&g, 0, sizeof g);
        ms_room_t room;
        memset(&room, 0, sizeof room);
        room.w = 20; room.h = 15;
        for (int x = 0; x < 20; x++) room.cell[14 * 20 + x] = MS_CELL_SOLID;
        ms_plat_spawn(&g.plat, &room, 4 * 8, 14 * 8);
        g.has_plat = 1;

        int i = 0;
        const int update_pc = 0;
        /* r0 = 3<<16, r1 = 4<<16, r2 = 1<<16 (solid); CELLSET r0,r1,r2 */
        code[i++] = (uint8_t)MSOP_LDI32; code[i++] = 0; ms_wr32(code + i, 3u << 16); i += 4;
        code[i++] = (uint8_t)MSOP_LDI32; code[i++] = 1; ms_wr32(code + i, 4u << 16); i += 4;
        code[i++] = (uint8_t)MSOP_LDI32; code[i++] = 2; ms_wr32(code + i, (uint32_t)MS_CELL_SOLID << 16); i += 4;
        code[i++] = (uint8_t)MSOP_CELLSET; code[i++] = 0; code[i++] = 1; code[i++] = 2;
        /* CELLGET r0, r0, r1  -> the value we just wrote, stored to global 0 */
        code[i++] = (uint8_t)MSOP_CELLGET; code[i++] = 0; code[i++] = 0; code[i++] = 1;
        code[i++] = (uint8_t)MSOP_STOREG;  code[i++] = 0; code[i++] = 0; code[i++] = 0;
        code[i++] = (uint8_t)MSOP_WAIT;    code[i++] = 0; code[i++] = 0; code[i++] = 0;

        memset(&prog, 0, sizeof prog);
        prog.code = code; prog.code_size = (uint32_t)i;
        prog.entity_count = 1; prog.defs = defs;
        memset(defs, 0, sizeof defs);
        defs[0].start_pc = 0xFFFFu; defs[0].update_pc = (uint16_t)update_pc;
        memset(&vm, 0, sizeof vm);
        ms_vm_init(&vm, &prog, &g);
        ms_vm_spawn(&vm, 0);
        ms_vm_update(&vm, NULL);

        snprintf(buf, sizeof(buf), "cell(3,4)=%d readback=%u err=%d",
                 ms_plat_cell_get(&g.plat, 3, 4), (unsigned)vm.globals[0], vm.error);
        check("CELLSET rewrites the level and CELLGET reads it back",
              ms_plat_cell_get(&g.plat, 3, 4) == MS_CELL_SOLID &&
              vm.globals[0] == MS_CELL_SOLID && !vm.error, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
