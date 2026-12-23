/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_plat.c: platformer physics, tile collision, six verbs.
 *
 * Everything is 16.16 fixed point. Movement is resolved in at most one-pixel
 * substeps, so a 6 px/frame dash cannot tunnel through a wall and a slope can
 * be walked at any speed without a swept test. No frame reads the previous
 * frame's timing: the same input sequence produces the same positions every
 * run, which is what makes the test in tools/plat_test.c meaningful.
 */
#include "mosaic/ms_plat.h"
#include "mosaic/ms_occ.h"
#include <string.h>

#define PW        6      /* body width in px                            */
#define PH        14     /* body height standing                        */
#define PH_SLIDE  8      /* body height while sliding                   */

/* Tuned for 320x240 at 60 Hz. Pixels per frame, 16.16. */
#define GRAV      18350   /* 0.28 px/frame^2                            */
#define MAX_FALL  393216  /* 6.0 px/frame                               */
#define RUN_ACC   26214   /* 0.40                                       */
#define RUN_MAX   144179  /* 2.20 — 132 px/s, a readable run            */
#define FRICTION  22938   /* 0.35                                       */
#define JUMP_V    301465  /* 4.6 — apex ~38 px, clears a 4-cell wall    */
#define DJUMP_V   268697  /* 4.1                                        */
#define DASH_V    340787  /* 5.2 for 9 frames = ~47 px                  */
#define SLIDE_V   262144  /* 4.0                                        */
#define WALL_V    58982   /* 0.9 — cling slide                          */
#define COYOTE    5
#define BUFFER    6
#define SPIN_CD   40      /* the spin is the counter to a lunge, so it is not
                           * free: spamming it is how the telegraph stopped
                           * mattering in the first playable build            */

/* The husk (UB-004). A slow patrol, a long committed lunge, and a window. */
#define AW        12      /* actor body width in px                      */
#define AH        14      /* actor body height                           */
#define PATROL_V  32768   /* 0.5 px/frame: visibly slower than the player*/
#define STRIKE_V  222822  /* 3.4 px/frame for 14 frames = 48 px          */

static int abs_i(int v) { return v < 0 ? -v : v; }

/* Work counters (see ms_plat.h). File scope, not per-instance: the runtime is
 * stepped one instance at a time by every caller, and a counter that cannot be
 * read by the physics cannot change it. */
static ms_plat_stat_t s_stat;

void ms_plat_stat_reset(void) { memset(&s_stat, 0, sizeof s_stat); }
ms_plat_stat_t ms_plat_stat_get(void) { return s_stat; }

static int cell_at(const ms_room_t *r, int cx, int cy)
{
    s_stat.probe++;
    if (!r || cx < 0 || cy < 0 || cx >= (int)r->w || cy >= (int)r->h)
        return MS_CELL_SOLID;                 /* outside the room is a wall */
    return r->cell[(size_t)cy * r->w + cx];
}

static int slope_top(int cy, int lx, int kind)
{
    const int base = cy * 8;
    return kind == MS_CELL_SLOPE_R ? base + (8 - lx) : base + lx;
}

int ms_room_solid(const ms_room_t *r, int px, int py)
{
    const int cx = px >> 3, cy = py >> 3;
    const int k = cell_at(r, cx, cy);
    if (k == MS_CELL_SOLID) return 1;
    if (k == MS_CELL_SLOPE_R || k == MS_CELL_SLOPE_L) {
        int lx = px & 7;
        return py >= slope_top(cy, lx, k);
    }
    return 0;
}

static int pheight(const ms_plat_player_t *p) { return p->sliding ? PH_SLIDE : PH; }

static int box_blocked(const ms_room_t *r, ms_fix x, ms_fix y, int w, int h)
{
    const int l = (int)(x >> 16) - w / 2;
    const int rt = (int)(x >> 16) + w / 2 - 1;
    const int top = (int)(y >> 16) - h;
    const int bot = (int)(y >> 16) - 1;
    for (int sx = l; sx <= rt; sx += (rt - l)) {
        if (ms_room_solid(r, sx, top)) return 1;
        if (ms_room_solid(r, sx, bot)) return 1;
    }
    for (int sx = l; sx <= rt; sx += 2)
        if (ms_room_solid(r, sx, bot)) return 1;
    return 0;
}

static int body_blocked(const ms_room_t *r, ms_fix x, ms_fix y, int h)
{
    return box_blocked(r, x, y, PW, h);
}

/* Is there a surface under the feet right now (solid, slope or one-way)? */
static int supported(const ms_room_t *r, ms_fix x, ms_fix y)
{
    const int feet = (int)(y >> 16);
    const int l = (int)(x >> 16) - PW / 2;
    const int rt = (int)(x >> 16) + PW / 2 - 1;
    for (int sx = l; sx <= rt; sx += 1) {
        const int cx = sx >> 3, cy = feet >> 3;
        const int k = cell_at(r, cx, cy);
        if (k == MS_CELL_ONEWAY) {
            if (feet == cy * 8) return 1;
            continue;
        }
        if (ms_room_solid(r, sx, feet)) return 1;
    }
    return 0;
}

static void move_x(ms_plat_t *pl, ms_fix dx)
{
    ms_plat_player_t *p = &pl->p;
    if (!dx) return;
    int steps = (int)(abs_i(dx) >> 16) + 1;
    ms_fix stepv = dx / steps;
    const int h = pheight(p);

    s_stat.sweep += (uint64_t)steps;
    for (int s = 0; s < steps; s++) {
        ms_fix nx = p->x + stepv;
        if (!body_blocked(&pl->room, nx, p->y, h)) { p->x = nx; continue; }
        /* one-pixel step-up assist: walks slopes and 1 px lips without a jump */
        if (p->on_ground && !body_blocked(&pl->room, nx, p->y - MS_FIX_ONE, h)) {
            p->x = nx;
            p->y -= MS_FIX_ONE;
            continue;
        }
        p->vx = 0;
        if (p->dashing) p->dash_t = 0;
        return;
    }
}

static void move_y(ms_plat_t *pl, ms_fix dy)
{
    ms_plat_player_t *p = &pl->p;
    if (!dy) return;
    int steps = (int)(abs_i(dy) >> 16) + 1;
    ms_fix stepv = dy / steps;
    const int h = pheight(p);

    s_stat.sweep += (uint64_t)steps;
    for (int s = 0; s < steps; s++) {
        const int prev_feet = (int)(p->y >> 16);
        const ms_fix ny = p->y + stepv;
        const int new_feet = (int)(ny >> 16);

        if (stepv > 0) {
            int land = -1;
            for (int ox = -PW / 2; ox <= PW / 2 - 1; ox++) {
                const int px = (int)(p->x >> 16) + ox;
                const int cx = px >> 3, lx = px & 7;
                for (int c = (prev_feet >> 3); c <= (new_feet >> 3) + 1; c++) {
                    const int k = cell_at(&pl->room, cx, c);
                    int top;
                    if (k == MS_CELL_SOLID) top = c * 8;
                    else if (k == MS_CELL_ONEWAY) top = c * 8;
                    else if (k == MS_CELL_SLOPE_R || k == MS_CELL_SLOPE_L)
                        top = slope_top(c, lx, k);
                    else continue;
                    if (k == MS_CELL_ONEWAY && prev_feet > top) continue;
                    if (new_feet >= top && top >= prev_feet - 1 &&
                        (land < 0 || top < land)) land = top;
                }
            }
            if (land >= 0) {
                p->y = (ms_fix)land * MS_FIX_ONE;
                p->vy = 0;
                if (!p->on_ground) pl->events |= MS_PEV_LAND;
                p->on_ground = 1;
                p->jumps = 2;
                p->coyote = COYOTE;
                return;
            }
        } else {
            const int head = new_feet - h;
            if (ms_room_solid(&pl->room, (int)(p->x >> 16) - PW / 2, head) ||
                ms_room_solid(&pl->room, (int)(p->x >> 16) + PW / 2 - 1, head)) {
                p->vy = 0;
                p->y = (ms_fix)(head + h) * MS_FIX_ONE;
                return;
            }
        }
        p->y = ny;
    }
}

static int hazard_touch(const ms_room_t *r, ms_fix x, ms_fix y, int h)
{
    const int l = (int)(x >> 16) - PW / 2, rt = (int)(x >> 16) + PW / 2 - 1;
    const int top = (int)(y >> 16) - h, bot = (int)(y >> 16) - 1;
    for (int sx = l; sx <= rt; sx++) {
        if (cell_at(r, sx >> 3, bot >> 3) == MS_CELL_HAZARD) return 1;
        if (cell_at(r, sx >> 3, top >> 3) == MS_CELL_HAZARD) return 1;
    }
    return 0;
}

/* ---------------- the husk (UB-004) --------------------------------------- */

static void actor_spawn(ms_plat_t *pl, const ms_actor_spawn_t *s)
{
    if (pl->n_act >= MS_ROOM_MAX_ACTORS) return;
    ms_actor_t *a = &pl->act[pl->n_act++];
    memset(a, 0, sizeof(*a));
    a->x = (ms_fix)(s->x * 8 + 4) * MS_FIX_ONE;
    a->y = (ms_fix)(s->y * 8 + 8) * MS_FIX_ONE;
    a->kind = s->kind;
    a->anim_base = s->anim_base;
    a->sheet = s->sheet;
    a->state = MS_ACT_WALK;
    a->face = s->dir ? 1 : 0;
    a->alive = 1;
}

static void actor_kill(ms_plat_t *pl, ms_actor_t *a)
{
    if (a->state == MS_ACT_DEAD) return;
    a->state = MS_ACT_DEAD;
    a->t = 12;
    a->vx = 0;
    pl->events |= MS_PEV_KILL;
}

/* Line of sight is a straight run at chest height, asked as the shared occlusion
 * query (PLAT-026/030) rather than as its own sampling loop. That matters more
 * than the few bytes it saves: if the husk decided "can see" by one rule and the
 * network filter decided it by another, a player could be shot by something that
 * could not see them, and the gap between the two rules is itself a wall-hack.
 * One query, one answer.
 *
 * Only a SOLID cell blocks. A slope is a ramp under your feet, not a wall, and a
 * one-way platform is meant to be seen through — that is what "one-way" means. */
static int los_clear(const ms_room_t *r, ms_fix ax, ms_fix ay, ms_fix bx)
{
    ms_occ_world_t w;
    ms_occ_grid_world(&w, r->cell, (int)r->w, (int)r->h, 8, 1u << MS_CELL_SOLID);
    const int32_t y = (int32_t)(ay >> 16) - 6;
    return ms_occ_clear(&w, (int32_t)(ax >> 16), y, (int32_t)(bx >> 16), y);
}

/* Walkable ahead: a wall turns it, a hole turns it, spikes turn it. A husk
 * never walks off anything, which is what makes its patrol learnable. */
static int ground_ahead(const ms_room_t *r, const ms_actor_t *a, int f)
{
    const int probe = (int)(a->x >> 16) + f * (AW / 2 + 1);
    const int feet = (int)(a->y >> 16);
    if (ms_room_solid(r, probe, feet - 2)) return 0;
    const int under = cell_at(r, probe >> 3, feet >> 3);
    if (under == MS_CELL_EMPTY || under == MS_CELL_HAZARD) return 0;
    if (cell_at(r, probe >> 3, (feet - 1) >> 3) == MS_CELL_HAZARD) return 0;
    return 1;
}

static void actor_step(ms_plat_t *pl, ms_actor_t *a)
{
    s_stat.actor++;
    const uint8_t s0 = a->state;
    if (a->state == MS_ACT_DEAD) {
        if (a->t && --a->t == 0) a->alive = 0;
        return;
    }

    a->vx = 0;
    const int f = a->face ? 1 : -1;

    switch (a->state) {
    case MS_ACT_WALK: {
        const int dx = (int)(pl->p.x >> 16) - (int)(a->x >> 16);
        const int dy = (int)(pl->p.y >> 16) - (int)(a->y >> 16);
        if (pl->p.alive && abs_i(dx) <= MS_ACT_SIGHT && abs_i(dy) <= 20 &&
            los_clear(&pl->room, a->x, a->y, pl->p.x)) {
            a->state = MS_ACT_WINDUP;
            a->t = MS_ACT_WINDUP_FRAMES;
            a->face = dx > 0;
            break;                     /* the telegraph is a full stop       */
        }
        if (a->t) { a->t--; break; }
        if (!ground_ahead(&pl->room, a, f)) { a->face ^= 1; a->t = 10; break; }
        a->vx = f * PATROL_V;
        break;
    }
    case MS_ACT_WINDUP:
        if (a->t && --a->t == 0) { a->state = MS_ACT_STRIKE; a->t = MS_ACT_STRIKE_FRAMES; }
        break;
    case MS_ACT_STRIKE:
        a->vx = f * STRIKE_V;
        if (a->t && --a->t == 0) { a->state = MS_ACT_RECOVER; a->t = MS_ACT_RECOVER_FRAMES; }
        break;
    case MS_ACT_RECOVER:
        if (a->t && --a->t == 0) { a->state = MS_ACT_WALK; a->t = 10; }
        break;
    default:
        break;
    }

    if (a->state != s0) a->anim_t = 0;
    else if (a->anim_t < 255) a->anim_t++;

    if (!a->vx) return;
    const ms_fix nx = a->x + a->vx;
    if (!box_blocked(&pl->room, nx, a->y, AW, AH)) { a->x = nx; return; }
    /* A lunge that meets a wall stops there and is left open: the husk slams
     * into scenery and stands exposed, which is a second way to beat it. */
    if (a->state == MS_ACT_STRIKE) { a->state = MS_ACT_RECOVER; a->t = MS_ACT_RECOVER_FRAMES; }
    else { a->face ^= 1; a->t = 8; }
    a->vx = 0;
}

static int actor_touch(const ms_plat_t *pl, const ms_actor_t *a)
{
    const int px0 = (int)(pl->p.x >> 16) - PW / 2, px1 = px0 + PW - 1;
    const int py0 = (int)(pl->p.y >> 16) - pheight(&pl->p), py1 = (int)(pl->p.y >> 16) - 1;
    const int ax0 = (int)(a->x >> 16) - AW / 2, ax1 = ax0 + AW - 1;
    const int ay0 = (int)(a->y >> 16) - AH, ay1 = (int)(a->y >> 16) - 1;
    return px0 <= ax1 && px1 >= ax0 && py0 <= ay1 && py1 >= ay0;
}

static void hurt_player(ms_plat_t *pl, int dir)
{
    ms_plat_player_t *p = &pl->p;
    if (!p->alive || p->invuln) return;
    pl->events |= MS_PEV_HURT;
    if (p->hp) p->hp--;
    p->invuln = 60;
    p->vy = -196608;                        /* 3.0 px/frame hop back */
    p->vx = (ms_fix)dir * 2 * MS_FIX_ONE;
    if (!p->hp) {
        p->x = (ms_fix)p->spawn_x * MS_FIX_ONE;
        p->y = (ms_fix)p->spawn_y * MS_FIX_ONE;
        p->vx = p->vy = 0;
        p->hp = 3;
        p->invuln = 90;
    }
}

int ms_room_parse(ms_room_t *r, const char *text, int *spawn_x, int *spawn_y)
{
    r->player_anim = MS_ANIM_NONE;   /* 0 is a real track, so "none" is 0xFF */
    if (!r || !text) return -1;
    memset(r, 0, sizeof(*r));
    int w = 0, h = 0, sx = -1, sy = -1;
    const char *line = text;
    while (*line && h < 30) {
        int len = 0;
        const char *e = line;
        while (*e && *e != '\n' && *e != '\r') { e++; len++; }
        if (len > 40) len = 40;
        if (len > w) w = len;
        for (int i = 0; i < len; i++) {
            char c = line[i];
            int k = MS_CELL_EMPTY;
            if (c == '#') k = MS_CELL_SOLID;
            else if (c == '-') k = MS_CELL_ONEWAY;
            else if (c == '/') k = MS_CELL_SLOPE_R;
            else if (c == '\\') k = MS_CELL_SLOPE_L;
            else if (c == '^') k = MS_CELL_HAZARD;
            else if (c == 'P') { sx = i * 8 + 4; sy = h * 8 + 8; }
            else if (c == 'E') {
                /* a marker, not a cell: placement lives in the same grid as
                 * the collision it has to respect, so it cannot float. */
                if (r->n_spawn < MS_ROOM_MAX_ACTORS) {
                    ms_actor_spawn_t *sp = &r->spawn[r->n_spawn++];
                    sp->x = (uint8_t)i; sp->y = (uint8_t)h;
                    sp->kind = MS_ACT_HUSK; sp->dir = 1;
                    sp->anim_base = MS_ANIM_NONE;   /* text has no tracks   */
                    sp->sheet = 0;
                }
            }
            r->cell[(size_t)h * 40 + i] = (uint8_t)k;
        }
        h++;
        line = e;
        if (*line == '\r') line++;
        if (*line == '\n') line++;
    }
    if (w < 8 || h < 8) return -2;
    r->w = (uint16_t)w;
    r->h = (uint16_t)h;
    if (spawn_x) *spawn_x = sx < 0 ? w * 4 : sx;
    if (spawn_y) *spawn_y = sy < 0 ? h * 8 : sy;
    return sx >= 0 ? 1 : 0;
}

int ms_room_unpack(ms_room_t *r, const void *data, size_t size,
                   int *spawn_x, int *spawn_y)
{
    if (!r || !data || size < 8) return -1;
    const uint8_t *d = (const uint8_t *)data;
    const uint16_t w = (uint16_t)(d[0] | (d[1] << 8));
    const uint16_t h = (uint16_t)(d[2] | (d[3] << 8));
    if (w < 8 || h < 8 || w > 40 || h > 30) return -2;
    if (size < 8u + (size_t)w * h) return -3;
    memset(r, 0, sizeof(*r));
    r->w = w; r->h = h;
    memcpy(r->cell, d + 8, (size_t)w * h);
    if (spawn_x) *spawn_x = (int)(d[4] | (d[5] << 8));
    if (spawn_y) *spawn_y = (int)(d[6] | (d[7] << 8));

    const size_t cells = 8u + (size_t)w * h;
    r->player_anim = MS_ANIM_NONE;
    r->player_sheet = 0;
    if (size > cells) {
        /* Disambiguate by total size: only one interpretation can fit exactly,
         * and getting this wrong is a silent stride error, not a crash. */
        const uint8_t n_v1 = d[cells];
        const int v2 = (size >= cells + 3u &&
                        size == cells + 3u + (size_t)d[cells + 2] * 6u &&
                        d[cells + 2] <= MS_ROOM_MAX_ACTORS);
        const int v1 = (size == cells + 1u + (size_t)n_v1 * 4u &&
                        n_v1 <= MS_ROOM_MAX_ACTORS);
        if (v2) {
            r->player_anim = d[cells];
            r->player_sheet = d[cells + 1];
            const uint8_t n = d[cells + 2];
            r->n_spawn = n;
            for (uint8_t i = 0; i < n; i++) {
                const uint8_t *e = d + cells + 3u + (size_t)i * 6u;
                r->spawn[i].x = e[0]; r->spawn[i].y = e[1];
                r->spawn[i].kind = e[2]; r->spawn[i].dir = e[3];
                r->spawn[i].anim_base = e[4]; r->spawn[i].sheet = e[5];
            }
        } else if (v1) {
            r->n_spawn = n_v1;
            for (uint8_t i = 0; i < n_v1; i++) {
                const uint8_t *e = d + cells + 1u + (size_t)i * 4u;
                r->spawn[i].x = e[0]; r->spawn[i].y = e[1];
                r->spawn[i].kind = e[2]; r->spawn[i].dir = e[3];
                r->spawn[i].anim_base = MS_ANIM_NONE;
                r->spawn[i].sheet = 0;
            }
        }
    }
    return 0;
}

void ms_plat_set_tracks(ms_plat_t *pl, const ms_anim_t *anims, uint16_t count)
{
    pl->anims = anims; pl->anim_count = anims ? count : 0;
}

void ms_plat_set_events(ms_plat_t *pl, const ms_anim_event_t *evs, uint8_t count)
{
    pl->evs = evs; pl->ev_count = evs ? count : 0;
}

void ms_plat_spawn(ms_plat_t *pl, const ms_room_t *room, int px, int py)
{
    if (!pl || !room) return;
    memset(pl, 0, sizeof(*pl));
    pl->room = *room;
    pl->p.x = (ms_fix)px * MS_FIX_ONE;
    pl->p.y = (ms_fix)py * MS_FIX_ONE;
    pl->p.face = 1;
    pl->p.jumps = 2;
    pl->p.on_ground = 1;
    pl->p.coyote = COYOTE;
    pl->p.hp = 3;
    pl->p.alive = 1;
    pl->p.spawn_x = (int16_t)px;
    pl->p.spawn_y = (int16_t)py;
    pl->player_anim = room->player_anim;
    pl->player_sheet = room->player_sheet;
    pl->p.anim_frame = 0xFF;      /* the first frame of the first track fires */
    pl->p.ev = 0; pl->p.cancel_ok = 0;
    pl->evs = NULL; pl->ev_count = 0; pl->anims = NULL; pl->anim_count = 0;
    for (uint8_t i = 0; i < room->n_spawn; i++) actor_spawn(pl, &room->spawn[i]);
    pl->cam_x = (int16_t)(px - 160);
    pl->cam_y = (int16_t)(py - 120);
}

void ms_plat_update(ms_plat_t *pl, const ms_input_t *in)
{
    if (!pl) return;
    pl->frame++;
    pl->events = 0;
    ms_plat_player_t *p = &pl->p;
    if (!p->alive) return;

    const uint16_t held = in ? in->held : 0;
    const uint16_t pressed = in ? in->pressed : 0;
    const int dir = (held & MS_BTN_RIGHT ? 1 : 0) - (held & MS_BTN_LEFT ? 1 : 0);

    if (p->invuln) p->invuln--;
    if (p->dash_t) p->dash_t--;
    if (p->dash_cd) p->dash_cd--;
    if (p->slide_t) p->slide_t--;
    if (p->spin_t) p->spin_t--;
    if (p->spin_cd) p->spin_cd--;
    if (p->shoot_cd) p->shoot_cd--;
    if (pressed & MS_BTN_A) p->buffer = BUFFER;
    else if (p->buffer) p->buffer--;
    if (p->coyote) p->coyote--;

    p->dashing = p->dash_t > 0;
    p->sliding = p->slide_t > 0;
    p->spinning = p->spin_t > 0;

    /* ---- dash: horizontal burst, no gravity while it runs ---------------- */
    /* A spin is committed, except inside a cancel window the cart declares. The
     * window has to be earned by a track event, so it cannot be a per-frame
     * permission the player holds for free. */
    if ((pressed & MS_BTN_B) && p->spinning && p->cancel_ok) {
        p->spin_t = 0;
        pl->events |= MS_PEV_CANCEL;
    }
    if ((pressed & MS_BTN_B) && !p->dash_t && !p->dash_cd && !p->sliding) {
        p->dash_t = 9;
        p->dash_cd = 24;
        p->dash_dir = dir ? (ms_fix)dir : (p->face ? MS_FIX_ONE : -MS_FIX_ONE);
        if (dir) p->face = dir > 0;
        pl->events |= MS_PEV_DASH;
    }

    /* ---- slide: low, fast, commits for 20 frames ------------------------ */
    if ((pressed & MS_BTN_DOWN) && p->on_ground && !p->dash_t && !p->slide_t) {
        p->slide_t = 20;
        p->sliding = 1;
        pl->events |= MS_PEV_DASH;
    }
    if (p->sliding && dir && (dir > 0) != (p->face != 0)) {
        p->slide_t = 0;                     /* reversing cancels the slide */
        p->sliding = 0;
    }

    /* ---- spin attack and shoot are verbs, not animations ---------------- */
    if ((pressed & MS_BTN_R) && !p->spin_t && !p->spin_cd) {
        p->spin_t = 14;
        p->spin_cd = SPIN_CD;
        p->spinning = 1;
        pl->events |= MS_PEV_SPIN;
    }
    if ((pressed & MS_BTN_L) && !p->shoot_cd) {
        p->shoot_cd = 10;
        pl->events |= MS_PEV_SHOOT;
    }

    /* ---- wall cling ----------------------------------------------------- */
    p->cling = 0;
    if (!p->on_ground && !p->dashing && dir) {
        const int side = (int)(p->x >> 16) + (dir > 0 ? PW / 2 : -PW / 2 - 1);
        const int mid = (int)(p->y >> 16) - PH / 2;
        if (ms_room_solid(&pl->room, side, mid) ||
            ms_room_solid(&pl->room, side, (int)(p->y >> 16) - PH + 2)) {
            p->cling = 1;
            p->jumps = 1;                   /* one jump off the wall */
        }
    }

    /* ---- jump: ground -> coyote -> wall -> double ----------------------- */
    const int jump_now = (pressed & MS_BTN_A) || (p->buffer > 0 && p->on_ground);
    if (jump_now) {
        if (p->on_ground || p->coyote) {
            p->vy = -JUMP_V;
            p->on_ground = 0;
            p->coyote = 0;
            p->buffer = 0;
            p->jumps = 1;
            pl->events |= MS_PEV_JUMP;
        } else if (p->cling) {
            p->vy = -JUMP_V * 19 / 20;
            p->vx = (ms_fix)-dir * 209715;   /* 3.2 px/frame away from the wall */
            p->face = dir < 0;
            p->cling = 0;
            p->jumps = 1;
            pl->events |= MS_PEV_WALLJUMP;
        } else if (p->jumps > 0) {
            p->vy = -DJUMP_V;
            p->jumps--;
            p->buffer = 0;
            pl->events |= MS_PEV_DJUMP;
        }
    }

    /* ---- horizontal velocity ------------------------------------------- */
    if (p->dashing)        p->vx = (p->dash_dir > 0 ? DASH_V : -DASH_V);
    else if (p->sliding)   p->vx = (p->face ? SLIDE_V : -SLIDE_V);
    else if (dir) {
        p->vx += dir * RUN_ACC;
        if (p->vx > RUN_MAX) p->vx = RUN_MAX;
        if (p->vx < -RUN_MAX) p->vx = -RUN_MAX;
        p->face = dir > 0;
    } else {
        if (p->vx > FRICTION) p->vx -= FRICTION;
        else if (p->vx < -FRICTION) p->vx += FRICTION;
        else p->vx = 0;
    }

    /* ---- gravity -------------------------------------------------------- */
    if (!p->dashing) {
        p->vy += GRAV;
        if (p->vy > MAX_FALL) p->vy = MAX_FALL;
    } else {
        p->vy = 0;
    }
    if (p->cling && p->vy > WALL_V) p->vy = WALL_V;   /* after gravity, not before */

    /* ---- integrate, resolve, then ask the world what happened ----------- */
    const int was_ground = p->on_ground;
    const int was_falling = p->vy > 0;      /* stomps read this after move_y */
    move_x(pl, p->vx);
    move_y(pl, p->vy);
    p->on_ground = supported(&pl->room, p->x, p->y);
    if (p->on_ground) {
        p->jumps = 2;
        p->coyote = COYOTE;
        if (!was_ground) pl->events |= MS_PEV_LAND;
        if (p->slide_t == 0) p->dash_cd = 0;
    } else if (was_ground) {
        p->coyote = COYOTE;
    }

    /* ---- actors: the telegraph, the lunge, and the two answers ----------
     *
     * Contact is judged BEFORE the state machine advances, on the state the
     * player was actually looking at. Judging it after means a lunge whose last
     * frame is also the frame it reaches you arrives already in recovery, and
     * the whole telegraph silently stops costing anything.
     *
     * Only the lunge hurts. A husk's body is not a hazard: if it did not flash,
     * it cannot hurt you. That is one rule for the player to learn, and it is
     * the entire point of UB-004. */
    for (int i = 0; i < pl->n_act && p->alive; i++) {
        ms_actor_t *a = &pl->act[i];
        if (!a->alive) continue;            /* actor_step runs the death timer,
                                            * so a dead actor must still be
                                            * stepped or it never disappears   */

        const uint8_t was_state = a->state;
        actor_step(pl, a);                  /* move first, then judge        */
        if (!a->alive || a->state == MS_ACT_DEAD) continue;

        /* A lunge that runs out of frames on the same step it arrives is still
         * a lunge: judge it by the state it had when the move began, or the one
         * frame that matters is the one frame that is checked as recovery. */
        const int striking = (was_state == MS_ACT_STRIKE) || (a->state == MS_ACT_STRIKE);
        if (!actor_touch(pl, a)) continue;

        const int ax = (int)(a->x >> 16);
        const int px = (int)(p->x >> 16);
        if (p->spinning) {
            actor_kill(pl, a);              /* the spin is the counter      */
        } else if (was_falling && (int)(p->y >> 16) < (int)(a->y >> 16) - 4) {
            actor_kill(pl, a);              /* the stomp is the other one   */
            p->vy = -JUMP_V * 3 / 4;
            p->jumps = 1;
        } else if (striking) {
            hurt_player(pl, px < ax ? -1 : 1);
            a->state = MS_ACT_RECOVER;      /* it committed and it landed   */
            a->t = MS_ACT_RECOVER_FRAMES;
            a->vx = 0;
        }
    }

    /* ---- hazards: three hits, then back to the last safe ground --------- */
    if (p->invuln == 0 && hazard_touch(&pl->room, p->x, p->y, pheight(p)))
        hurt_player(pl, p->face ? -1 : 1);

    /* ---- animation clock: which track, and how far into it -------------- *
     * The runtime owns the clock and not the frames: the track lives in the
     * cart's animation table, so an artist adds a walk cycle without touching
     * C. The key is the state the drawing side would pick, so a track change is
     * exactly a clock reset and the two can never disagree. */
    {
        const uint8_t key = p->spinning ? 4u
                          : p->sliding  ? 3u
                          : !p->on_ground ? 2u
                          : p->vx       ? 1u : 0u;
        if (key != p->anim_key) {
            p->anim_key = key; p->anim_t = 0;
            p->anim_frame = 0xFF;   /* a new track starts at its own beginning */
            /* And its cancel window starts SHUT. A window belongs to the track
             * that declared it; without this, a track whose open event fired and
             * whose close never came round would leave cancel_ok set, and the
             * next spin would be cancellable from its very first tick. */
            p->cancel_ok = 0;
        } else if (p->anim_t < 255) p->anim_t++;
    }
    /* ---- frame events --------------------------------------------------- *
     * Read the frame the drawing side will show, and act only when it changes.
     * Keying on the change and not on the clock is what makes an event a pulse:
     * a footstep fires once per arrival, not once per tick, and a held frame
     * cannot machine-gun a sound. */
    p->ev = 0;
    {
        const unsigned id = (unsigned)pl->player_anim + p->anim_key;
        if (pl->player_anim != MS_ANIM_NONE && pl->anims && id < pl->anim_count &&
            pl->anims[id].count) {
            const unsigned f = ms_anim_frame(&pl->anims[id], p->anim_t);
            if (f != (unsigned)p->anim_frame) {
                p->anim_frame = (uint8_t)(f > 255u ? 255u : f);
                for (uint8_t i = 0; i < pl->ev_count; i++) {
                    const ms_anim_event_t *e = &pl->evs[i];
                    if (e->anim == id && e->frame == (uint8_t)f) p->ev |= e->event;
                }
                if (p->ev & MS_TEV_CANCEL_OPEN)  p->cancel_ok = 1;
                if (p->ev & MS_TEV_CANCEL_CLOSE) p->cancel_ok = 0;
            }
        } else {
            p->cancel_ok = 0;           /* no track, no window                */
        }
    }


    /* ---- camera: dead-zone follow, clamped to the room ------------------ */
    {
        const int px = (int)(p->x >> 16), py = (int)(p->y >> 16);
        int tx = px - 160, ty = py - 130;
        const int maxx = (int)pl->room.w * 8 - 320, maxy = (int)pl->room.h * 8 - 240;
        if (tx < 0) tx = 0;
        if (ty < 0) ty = 0;
        if (tx > maxx) tx = maxx;
        if (ty > maxy) ty = maxy;
        pl->cam_x += (int16_t)((tx - pl->cam_x) / 4);
        pl->cam_y += (int16_t)((ty - pl->cam_y) / 4);
    }
}


/* ---- mutable cells (PLAT-034) -------------------------------------------- *
 * Everything below writes pl->room.cell and nothing else. The important thing
 * is not the write; it is that every reader of a cell - ms_room_solid, the
 * husk's los_clear, and ms_host_world on the network side - reads this same
 * array, so a door is a door for all of them or for none.
 */

int ms_plat_cell_get(const ms_plat_t *pl, int cx, int cy)
{
    if (!pl) return -1;
    if (cx < 0 || cy < 0 || cx >= (int)pl->room.w || cy >= (int)pl->room.h) return -1;
    return pl->room.cell[(size_t)cy * pl->room.w + cx];
}

/* Is a body box clear of solid cells? Used only to check a destination before
 * moving a body there, never as a substitute for the physics queries. */
static int body_free(const ms_room_t *r, int x0, int y0, int x1, int y1)
{
    if (x0 < 0 || y0 < 0) return 0;
    if (x1 >= (int)r->w * 8 || y1 >= (int)r->h * 8) return 0;
    for (int cy = y0 >> 3; cy <= y1 >> 3; cy++)
        for (int cx = x0 >> 3; cx <= x1 >> 3; cx++)
            if (cell_at(r, cx, cy) == MS_CELL_SOLID) return 0;
    return 1;
}

/* Push a body out of one cell, along whichever of its four sides is nearest.
 * `*px,*py` is the feet centre in pixels, `w,h` the body box, `cx,cy` the cell.
 * Tries the four exits in order of penetration and takes the first that lands
 * somewhere free; if none do, the body stays where it is and the caller can see
 * it is still overlapping. Bounded by construction: four candidate moves, no
 * iteration, no solver, same answer on every machine. */
static void eject_from_cell(const ms_room_t *r, int *px, int *py, int w, int h,
                            int cx, int cy)
{
    const int bx0 = cx * 8, by0 = cy * 8;
    const int bx1 = bx0 + 7, by1 = by0 + 7;
    const int x0 = *px - w / 2, y0 = *py - h;
    const int x1 = x0 + w - 1, y1 = *py - 1;
    if (x1 < bx0 || x0 > bx1 || y1 < by0 || y0 > by1) return;   /* not touching */

    const int left = x1 - bx0 + 1, right = bx1 - x0 + 1;
    const int up = y1 - by0 + 1, down = by1 - y0 + 1;

    /* Four candidates, each "move by this much in this direction", sorted by
     * penetration so the shallowest exit is tried first. Index == direction:
     * 0 up, 1 down, 2 left, 3 right. */
    int cd[4] = { up, down, left, right };
    int ca[4] = { 0, 1, 2, 3 };
    for (int i = 1; i < 4; i++) {                   /* insertion sort, 4 items */
        const int d = cd[i], a = ca[i];
        int j = i - 1;
        while (j >= 0 && cd[j] > d) { cd[j + 1] = cd[j]; ca[j + 1] = ca[j]; j--; }
        cd[j + 1] = d; ca[j + 1] = a;
    }

    for (int i = 0; i < 4; i++) {
        int nx = *px, ny = *py;
        if (ca[i] == 0) ny -= cd[i];
        else if (ca[i] == 1) ny += cd[i];
        else if (ca[i] == 2) nx -= cd[i];
        else nx += cd[i];
        if (body_free(r, nx - w / 2, ny - h, nx - w / 2 + w - 1, ny - 1)) {
            *px = nx; *py = ny;
            return;
        }
    }
}

int ms_plat_cell_set(ms_plat_t *pl, int cx, int cy, int value)
{
    if (!pl) return -1;
    if (cx < 0 || cy < 0 || cx >= (int)pl->room.w || cy >= (int)pl->room.h) return -1;
    if (value < MS_CELL_EMPTY || value > MS_CELL_HAZARD) return -1;

    uint8_t *slot = &pl->room.cell[(size_t)cy * pl->room.w + cx];
    const int old = *slot;
    if (old == value) return old;
    *slot = (uint8_t)value;

    /* Only a solid cell can trap anybody. A one-way platform is passed through
     * from below and from the sides by design, a slope is a ramp, and spikes
     * hurt on contact rather than blocking - ejecting out of those would be the
     * runtime inventing physics the cart did not ask for. */
    if (value == MS_CELL_SOLID) {
        int px = (int)(pl->p.x >> 16), py = (int)(pl->p.y >> 16);
        eject_from_cell(&pl->room, &px, &py, PW,
                        pl->p.sliding ? PH_SLIDE : PH, cx, cy);
        pl->p.x = (ms_fix)px * MS_FIX_ONE;
        pl->p.y = (ms_fix)py * MS_FIX_ONE;

        for (uint8_t i = 0; i < pl->n_act; i++) {
            ms_actor_t *a = &pl->act[i];
            if (!a->alive) continue;
            int ax = (int)(a->x >> 16), ay = (int)(a->y >> 16);
            eject_from_cell(&pl->room, &ax, &ay, AW, AH, cx, cy);
            a->x = (ms_fix)ax * MS_FIX_ONE;
            a->y = (ms_fix)ay * MS_FIX_ONE;
        }
    }
    return old;
}

int ms_plat_cell_set_px(ms_plat_t *pl, int px, int py, int value)
{
    if (!pl) return -1;
    /* Pixels below the origin would shift into cell 0 with C division, so the
     * sign is checked rather than divided. */
    if (px < 0 || py < 0) return -1;
    return ms_plat_cell_set(pl, px >> 3, py >> 3, value);
}
