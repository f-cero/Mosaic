/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_view.h: the shooter view (PLAT-009 / PLAT-010 / PLAT-011).
 *
 * A shooter is one world seen through a camera that is first person or third
 * person, with a weapon drawn over it. The camera maths already existed
 * (ms_cam_look, ms_cam_place, ms_cam_ray_centre); this module is the part a
 * cart was missing: the switch, the gun, and the promise that neither camera
 * changes what a shot hits.
 *
 *   ms_view_cam    places the camera for the current view. 1P sits at the eye;
 *                  3P sits behind and to the right of the same aim point via
 *                  ms_cam_place, pulled in when a wall is behind it. The aim is
 *                  the SAME target and angles in both, so ms_cam_ray_centre —
 *                  what a shot resolves along — is bit-identical.
 *   ms_view_toggle 1P <-> 3P. Flips a byte: no init, no table rebuild.
 *   ms_view_shot   the hitscan. Origin is the aim point (the eye in 1P, the
 *                  target in 3P), direction is the authority ray, so the two
 *                  cameras cannot disagree about what a shot hits.
 *   ms_weapon_*    the viewmodel: its own layer, drawn last over the 3D frame
 *                  with no depth test; swayed by the look delta, kicked by
 *                  recoil, with a muzzle flash for MS_WEAPON_FLASH_FRAMES.
 */
#ifndef MOSAIC_MS_VIEW_H
#define MOSAIC_MS_VIEW_H
#include "mosaic/ms_types.h"
#include "mosaic/ms_cam.h"
#include "mosaic/ms_r3d.h"

/* The lens and the third-person rig. All lengths in px, 16.16. `fov` is in
 * turns like ms_cam_init (0.125 = 45 degrees). `ads_fov` of 0 turns ADS off. */
typedef struct {
    ms_fix   orbit;       /* 3P: how far behind the aim point               */
    ms_fix   shoulder;    /* 3P: how far to the right of it                 */
    ms_fix   eye_up;      /* the eye above the feet                         */
    uint16_t fov;         /* hip field of view, turns                       */
    uint16_t ads_fov;     /* aimed field of view, turns; 0 = no ADS         */
    ms_fix   pull_min;    /* 3P: the closest a wall may pull the orbit      */
} ms_view_cfg_t;

/* What the player is doing this frame. `x, y, z` is the feet on the floor. */
typedef struct {
    ms_fix   x, y, z;
    uint16_t yaw, pitch;  /* turns                                          */
    uint8_t  ads;         /* 1 while aimed: uses ads_fov when it is set     */
} ms_view_pose_t;

typedef struct {
    uint8_t  third;       /* 0 = 1P, 1 = 3P — ms_view_toggle flips this     */
    uint8_t  pulled;      /* 3P: 1 when a wall shortened the orbit           */
    uint8_t  ads;         /* 1 while aimed (ms_view_ads)                    */
    ms_fix   orbit;       /* 3P: the orbit used this frame after pull-in    */
    ms_fix   aim[3];      /* the aim point, world px 16.16: the eye in 1P,
                             the target in 3P (it is the same value)        */
    ms_cam_t cam;         /* this frame's camera                            */
} ms_view_t;

void ms_view_reset(ms_view_t *v, const ms_view_cfg_t *cfg);
int  ms_view_toggle(ms_view_t *v);               /* returns the new `third` */
void ms_view_ads(ms_view_t *v, int on);
/* Place v->cam for `pose`. `w` is the world the third-person eye must stay
 * out of (NULL = no pull-in). Call once per frame before rendering or shooting. */
void ms_view_cam(ms_view_t *v, const ms_view_cfg_t *cfg,
                 const ms_view_pose_t *pose, const ms_r3d_world_t *w);

enum {
    MS_VIEW_MISS  = 0,
    MS_VIEW_WALL  = 1,
    MS_VIEW_ACTOR = 2,
    MS_VIEW_FLOOR = 3,
    MS_VIEW_CEIL  = 4
};
typedef struct {
    uint8_t kind;
    int     actor;        /* sprite index for MS_VIEW_ACTOR, else -1         */
    ms_fix  dist;         /* along the ray from the aim point, 16.16 px      */
    ms_fix  x, y, z;      /* impact, world px 16.16                          */
} ms_view_hit_t;

/* One shot through the authority ray. Billboards are square cards facing the
 * viewer; walls are the world's grid cells; floor and ceiling are the planes
 * at y = 0 and y = wall_h. Returns 1 when something was hit (out->kind != MISS). */
int ms_view_shot(const ms_view_t *v, const ms_r3d_world_t *w,
                 const ms_r3d_sprite_t *spr, int n_spr, ms_view_hit_t *out);

/* ---- the viewmodel ------------------------------------------------------- */
#define MS_WEAPON_FLASH_FRAMES 2
#define MS_WEAPON_SWAY_MAX     12

/* `px` is w*h bytes: 0 transparent, anything else an index into `pal`.
 * `muzzle_x/muzzle_y` is the muzzle point relative to the weapon's rest box. */
typedef struct {
    int16_t  x, y;              /* rest position of the box, screen px         */
    uint8_t  w, h;
    const uint8_t  *px;
    const uint16_t *pal;        /* RGB565, 256 entries                          */
    int16_t  muzzle_x, muzzle_y;
    uint8_t  fw, fh;            /* muzzle flash sprite size, 0 = none           */
    const uint8_t  *fpx;
    const uint16_t *fpal;
} ms_weapon_art_t;

typedef struct {
    int16_t sway_x, sway_y;     /* px: where the look velocity drags it         */
    int16_t recoil;             /* px: upward kick                              */
    uint8_t flash;              /* frames of muzzle flash left (0 = none)       */
} ms_weapon_state_t;

void ms_weapon_tick(ms_weapon_state_t *s);
void ms_weapon_sway(ms_weapon_state_t *s, int32_t look_dx16, int32_t look_dy16);
void ms_weapon_fire(ms_weapon_state_t *s, int16_t kick);
/* Draw the weapon (and its flash) over `fb` — no depth test, always last. */
void ms_weapon_draw(uint16_t *fb, int fbw, int fbh,
                    const ms_weapon_art_t *art, const ms_weapon_state_t *s);

#endif
