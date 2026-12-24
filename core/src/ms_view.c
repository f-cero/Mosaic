/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_view.c: the shooter view (PLAT-009 / PLAT-010 / PLAT-011).
 * Integer end to end; no allocation; the switch touches one byte. */
#include "mosaic/ms_view.h"
#include <string.h>

/* One 8 px world cell (MS_CELL_PX) at a 16.16 px position: >> (16 + 3). A
 * position outside the grid counts as solid, so a camera cannot back out of
 * the world either. */
static int cell_solid(const ms_r3d_world_t *w, ms_fix x16, ms_fix z16)
{
    if (!w || !w->w || !w->h) return 0;
    const int cx = x16 >> 19, cz = z16 >> 19;
    if (cx < 0 || cz < 0 || cx >= (int)w->w || cz >= (int)w->h) return 1;
    return w->cell[cz * w->w + cx] != 0;
}

void ms_view_reset(ms_view_t *v, const ms_view_cfg_t *cfg)
{
    if (!v) return;
    memset(v, 0, sizeof *v);
    if (cfg) ms_cam_init(&v->cam, MS_R3D_W / 2, MS_R3D_H / 2, cfg->fov);
}

int ms_view_toggle(ms_view_t *v)
{
    if (!v) return 0;
    v->third ^= 1u;
    return v->third;
}

void ms_view_ads(ms_view_t *v, int on)
{
    if (v) v->ads = on ? 1u : 0u;
}

void ms_view_cam(ms_view_t *v, const ms_view_cfg_t *cfg,
                 const ms_view_pose_t *pose, const ms_r3d_world_t *w)
{
    if (!v || !cfg || !pose) return;

    const uint16_t fov = (v->ads && cfg->ads_fov) ? cfg->ads_fov : cfg->fov;
    ms_cam_init(&v->cam, MS_R3D_W / 2, MS_R3D_H / 2, fov);

    /* The aim point is one value in both views: the eye of the shooter. A 1P
     * camera is placed AT it; a 3P camera is placed behind it looking at it. */
    v->aim[0] = pose->x;
    v->aim[1] = pose->y + cfg->eye_up;
    v->aim[2] = pose->z;
    v->pulled = 0;

    if (!v->third) {
        ms_cam_look(&v->cam, v->aim[0], v->aim[1], v->aim[2], pose->yaw, pose->pitch);
        v->orbit = 0;
        return;
    }

    ms_fix orbit = cfg->orbit;
    const ms_fix pull_min = cfg->pull_min < 0 ? 0 : cfg->pull_min;
    if (orbit < pull_min) orbit = pull_min;

    ms_cam_place(&v->cam, v->aim, pose->yaw, pose->pitch, orbit, cfg->shoulder);
    if (w && cell_solid(w, v->cam.x, v->cam.z)) {
        /* A wall is behind the player: bisect between the closest allowed
         * orbit (assumed the eye's last resort) and the full one for the
         * farthest distance whose eye cell is clear. 8 steps over <= 48 px is
         * under 0.2 px of resolution and needs no table. */
        v->pulled = 1;
        ms_fix lo = pull_min, hi = orbit;
        for (int i = 0; i < 8; i++) {
            const ms_fix mid = (lo + hi) / 2;
            ms_cam_place(&v->cam, v->aim, pose->yaw, pose->pitch, mid, cfg->shoulder);
            if (cell_solid(w, v->cam.x, v->cam.z)) hi = mid; else lo = mid;
        }
        orbit = lo;
        ms_cam_place(&v->cam, v->aim, pose->yaw, pose->pitch, orbit, cfg->shoulder);
    }
    v->orbit = orbit;
}

/* ---- the hitscan --------------------------------------------------------- */

#define SHOT_FAR (4096 << 16)     /* 4096 px along the ray: a wall of the world */

static int64_t ray_at(ms_fix o, ms_fix d, ms_fix t)     /* o + d*t, Q16 */
{
    return (int64_t)o + (((int64_t)d * (int64_t)t) >> 16);
}

int ms_view_shot(const ms_view_t *v, const ms_r3d_world_t *w,
                 const ms_r3d_sprite_t *spr, int n_spr, ms_view_hit_t *out)
{
    ms_view_hit_t h;
    memset(&h, 0, sizeof h);
    h.actor = -1;
    if (!v || !out) { if (out) *out = h; return 0; }

    ms_fix dir[3];
    ms_cam_ray_centre(&v->cam, dir);
    const ms_fix ox = v->aim[0], oy = v->aim[1], oz = v->aim[2];

    int64_t best = (int64_t)SHOT_FAR << 16;

    /* floor (y = 0) and ceiling (y = wall_h): planes over the whole grid */
    if (w) {
        const int64_t wh = (int64_t)w->wall_h;
        if (dir[1] < 0) {
            const int64_t t = ((int64_t)(0 - oy) << 16) / dir[1];
            if (t > 0 && t < best) { best = t; h.kind = MS_VIEW_FLOOR; }
        } else if (dir[1] > 0) {
            const int64_t t = (((int64_t)wh - oy) << 16) / dir[1];
            if (t > 0 && t < best) { best = t; h.kind = MS_VIEW_CEIL; }
        }
    }

    /* walls: a 2D DDA over the grid, stopping at the floor/ceiling plane or
     * the first solid cell the ray enters */
    if (w && w->w && w->h) {
        const int gw = w->w, gh = w->h;
        int cx = ox >> 19, cz = oz >> 19;
        const int in_grid = (cx >= 0 && cz >= 0 && cx < gw && cz < gh);
        if (in_grid && !w->cell[cz * gw + cx]) {
            const int sx = dir[0] > 0 ? 1 : -1, sz = dir[2] > 0 ? 1 : -1;
            const int64_t cell_q16 = (int64_t)8 << 16;
            int64_t tmx = INT64_MAX, tmz = INT64_MAX, tdx = INT64_MAX, tdz = INT64_MAX;
            if (dir[0] != 0) {
                const int64_t bx = (int64_t)(dir[0] > 0 ? cx + 1 : cx) << 19;
                tmx = (((int64_t)bx - ox) << 16) / dir[0];
                tdx = (cell_q16 << 16) / (dir[0] > 0 ? dir[0] : -dir[0]);
            }
            if (dir[2] != 0) {
                const int64_t bz = (int64_t)(dir[2] > 0 ? cz + 1 : cz) << 19;
                tmz = (((int64_t)bz - oz) << 16) / dir[2];
                tdz = (cell_q16 << 16) / (dir[2] > 0 ? dir[2] : -dir[2]);
            }
            for (int step = 0; step < 1024; step++) {
                int64_t t;
                if (tmx < tmz) { t = tmx; cx += sx; tmx += tdx; }
                else           { t = tmz; cz += sz; tmz += tdz; }
                if (t >= best) break;
                if (cx < 0 || cz < 0 || cx >= gw || cz >= gh) break;   /* left the world */
                if (w->cell[cz * gw + cx]) { best = t; h.kind = MS_VIEW_WALL; h.actor = -1; break; }
            }
        }
    }

    /* billboards: a square card of side `size` centred on (x, y, z) */
    for (int i = 0; i < n_spr; i++) {
        const ms_r3d_sprite_t *s = &spr[i];
        const ms_fix half = s->size >> 1;
        const int64_t vx = (int64_t)s->x - ox, vy = (int64_t)s->y - oy, vz = (int64_t)s->z - oz;
        const int64_t dd = (int64_t)dir[0] * dir[0] + (int64_t)dir[2] * dir[2];
        if (dd == 0) continue;             /* looking straight up or down */
        /* closest approach in the horizontal plane, same parameter as the ray */
        const int64_t t = ((vx * dir[0] + vz * dir[2]) << 16) / dd;
        if (t <= 0 || t >= best) continue;
        const int64_t px = vx - (((int64_t)dir[0] * t) >> 16);
        const int64_t pz = vz - (((int64_t)dir[2] * t) >> 16);
        if (px * px + pz * pz > (int64_t)half * half) continue;
        const int64_t py = vy - (((int64_t)dir[1] * t) >> 16);
        if (py < -half || py > half) continue;
        best = t;
        h.kind = MS_VIEW_ACTOR;
        h.actor = i;
    }

    h.dist = (ms_fix)best;
    h.x = (ms_fix)ray_at(ox, dir[0], h.dist);
    h.y = (ms_fix)ray_at(oy, dir[1], h.dist);
    h.z = (ms_fix)ray_at(oz, dir[2], h.dist);
    *out = h;
    return h.kind != MS_VIEW_MISS;
}

/* ---- the viewmodel ------------------------------------------------------- */

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void ms_weapon_tick(ms_weapon_state_t *s)
{
    if (!s) return;
    s->sway_x = (int16_t)((s->sway_x * 3) / 4);
    s->sway_y = (int16_t)((s->sway_y * 3) / 4);
    s->recoil = (int16_t)((s->recoil * 3) / 4);
    if (s->flash) s->flash--;
}

void ms_weapon_sway(ms_weapon_state_t *s, int32_t look_dx16, int32_t look_dy16)
{
    if (!s) return;
    /* the weapon lags the look: turning right drags it left */
    const int dx = look_dx16 >> 16, dy = look_dy16 >> 16;
    s->sway_x = (int16_t)clamp_i((int)s->sway_x - dx, -MS_WEAPON_SWAY_MAX, MS_WEAPON_SWAY_MAX);
    s->sway_y = (int16_t)clamp_i((int)s->sway_y - dy, -MS_WEAPON_SWAY_MAX, MS_WEAPON_SWAY_MAX);
}

void ms_weapon_fire(ms_weapon_state_t *s, int16_t kick)
{
    if (!s) return;
    s->flash = MS_WEAPON_FLASH_FRAMES;
    s->recoil = (int16_t)clamp_i((int)s->recoil + (int)kick, 0, 255);
}

static void blit(uint16_t *fb, int fbw, int fbh, const uint8_t *px,
                 const uint16_t *pal, int w, int h, int at_x, int at_y)
{
    for (int y = 0; y < h; y++) {
        const int dy = at_y + y;
        if (dy < 0 || dy >= fbh) continue;
        for (int x = 0; x < w; x++) {
            const uint8_t v = px[y * w + x];
            if (!v) continue;
            const int dx = at_x + x;
            if (dx < 0 || dx >= fbw) continue;
            fb[dy * fbw + dx] = pal[v];
        }
    }
}

void ms_weapon_draw(uint16_t *fb, int fbw, int fbh,
                    const ms_weapon_art_t *art, const ms_weapon_state_t *s)
{
    if (!fb || !art || !art->px || !art->pal || !s || fbw <= 0 || fbh <= 0) return;
    const int ox = art->x + s->sway_x;
    const int oy = art->y + s->sway_y - s->recoil;
    blit(fb, fbw, fbh, art->px, art->pal, art->w, art->h, ox, oy);
    if (s->flash && art->fpx && art->fpal && art->fw && art->fh) {
        const int fx = art->x + art->muzzle_x + s->sway_x - art->fw / 2;
        const int fy = art->y + art->muzzle_y + s->sway_y - s->recoil - art->fh / 2;
        blit(fb, fbw, fbh, art->fpx, art->fpal, art->fw, art->fh, fx, fy);
    }
}
