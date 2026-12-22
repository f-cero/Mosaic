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

static int abs_i(int v) { return v < 0 ? -v : v; }

static int cell_at(const ms_room_t *r, int cx, int cy)
{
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

static int body_blocked(const ms_room_t *r, ms_fix x, ms_fix y, int h)
{
    const int l = (int)(x >> 16) - PW / 2;
    const int rt = (int)(x >> 16) + PW / 2 - 1;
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

int ms_room_parse(ms_room_t *r, const char *text, int *spawn_x, int *spawn_y)
{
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
    return 0;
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
    if (p->shoot_cd) p->shoot_cd--;
    if (pressed & MS_BTN_A) p->buffer = BUFFER;
    else if (p->buffer) p->buffer--;
    if (p->coyote) p->coyote--;

    p->dashing = p->dash_t > 0;
    p->sliding = p->slide_t > 0;
    p->spinning = p->spin_t > 0;

    /* ---- dash: horizontal burst, no gravity while it runs ---------------- */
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
    if ((pressed & MS_BTN_R) && !p->spin_t) {
        p->spin_t = 14;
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

    /* ---- hazards: three hits, then back to the last safe ground --------- */
    if (p->invuln == 0 && hazard_touch(&pl->room, p->x, p->y, pheight(p))) {
        pl->events |= MS_PEV_HURT;
        if (p->hp) p->hp--;
        p->invuln = 60;
        p->vy = -196608;                    /* 3.0 px/frame hop back */
        p->vx = (ms_fix)(p->face ? -2 : 2) * MS_FIX_ONE;
        if (!p->hp) {
            p->x = (ms_fix)p->spawn_x * MS_FIX_ONE;
            p->y = (ms_fix)p->spawn_y * MS_FIX_ONE;
            p->vx = p->vy = 0;
            p->hp = 3;
            p->invuln = 90;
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
