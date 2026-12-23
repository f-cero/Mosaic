/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_cam.h: the 3D camera. World -> view -> screen in 16.16 integers.
 *
 * THE CONVENTION, because every 3D bug in this codebase so far has been a
 * convention bug:
 *
 *   axes      X east, Y up, Z north. Right-handed in the sense that
 *             right x up = -forward; the camera basis below is explicit, so
 *             nobody has to remember which hand it is.
 *   units     one unit = one 320x240 pixel, 16.16. A cell is 8 px (MS_CELL_PX).
 *   angles    turns, as ms_sin/ms_cos take them: 1.0 turn (65536) = 360 deg.
 *             yaw 0 looks north (+Z) and yaw +0.25 turns looks east (+X).
 *             pitch +0.25 turns looks straight up.
 *   screen    origin top-left, y down, so the centre is (cx, cy) and a point
 *             above the horizon projects to sy < cy.
 *
 * One divide per point, never per pixel: that is the whole reason the 3D
 * renderer is affordable at 320x240 in the first place (PLAT-006). A column
 * renderer projects its two endpoints once and walks between them; a billboard
 * projects its corners once and scales. If a call site divides inside a scanline
 * loop it has left this API and is on its own.
 *
 * The camera holds the aim, and the aim is what hits. `ms_cam_ray_centre` is
 * the authority: in 1P and in 3P the shot is resolved along that ray, so the
 * two cameras cannot disagree about what the reticle is on. Where the *tracer*
 * is drawn from is a viewmodel question (docs/33), not a hit-registration one.
 */
#ifndef MOSAIC_MS_CAM_H
#define MOSAIC_MS_CAM_H
#include "mosaic/ms_types.h"

/* A 90-degree vertical excursion makes the up vector degenerate (cos pitch -> 0)
 * and a column through the pole has no width. 84.4 degrees leaves 5.6 degrees of
 * margin, which is invisible in play and keeps the maths finite. */
#define MS_CAM_PITCH_MAX 15360   /* 0.234 turns */

typedef struct {
    ms_fix   x, y, z;        /* eye, 16.16 px, y up                       */
    uint16_t yaw, pitch;      /* turns                                     */
    ms_fix   fwd[3];          /* unit forward                              */
    ms_fix   right[3];        /* unit right, horizontal by construction    */
    ms_fix   up[3];           /* unit up, from fwd x right                 */
    ms_fix   proj;            /* focal length in px, 16.16                 */
    ms_fix   near;            /* near plane distance, 16.16 px             */
    int16_t  cx, cy;          /* screen centre, px                         */
    uint16_t fov;             /* horizontal field of view, turns           */
} ms_cam_t;

/* Set the screen and the lens. `proj` is derived once, here: proj = cx / tan(fov/2). */
void ms_cam_init(ms_cam_t *c, int16_t cx, int16_t cy, uint16_t fov);

/* Place the eye and the aim. Pitch is clamped to +/- MS_CAM_PITCH_MAX. */
void ms_cam_look(ms_cam_t *c, ms_fix x, ms_fix y, ms_fix z,
                 uint16_t yaw, uint16_t pitch);

/* A third-person eye that still aims where the character aims: the eye goes
 * `dist` behind and `shoulder` to the right of the target, the aim is unchanged.
 * This is what makes 1P and 3P a parameter rather than two code paths. */
void ms_cam_place(ms_cam_t *c, const ms_fix target[3],
                  uint16_t yaw, uint16_t pitch, ms_fix dist, ms_fix shoulder);

/* World -> view space (x right, y up, z forward, all 16.16). */
void ms_cam_view(const ms_cam_t *c, const ms_fix p[3], ms_fix out[3]);

/* View -> screen. Returns 0 when the point is at or behind the near plane, in
 * which case nothing is written. Subpixel coordinates are 16.16 px. */
int ms_cam_project(const ms_cam_t *c, const ms_fix p[3],
                   int32_t *sx16, int32_t *sy16, ms_fix *depth);

/* The same, rounded to the nearest whole pixel with symmetric rounding, so a
 * sprite's corners do not disagree by one pixel depending on its sign. */
int ms_cam_project_px(const ms_cam_t *c, const ms_fix p[3],
                      int16_t *sx, int16_t *sy, ms_fix *depth);

/* The ray through a screen point, in world space, unnormalised. Its length is
 * between 1 and sqrt(3): a caller that needs a unit vector divides by its own
 * largest component, which is exact and costs one shift-free division. */
void ms_cam_ray(const ms_cam_t *c, int32_t sx16, int32_t sy16, ms_fix dir[3]);

/* The authority ray. Exactly the camera's forward vector, so 1P and 3P cannot
 * differ about the reticle. */
void ms_cam_ray_centre(const ms_cam_t *c, ms_fix dir[3]);

/* Clip a view-space segment against the near plane. Both endpoints are view
 * space (ms_cam_view output). Returns 1 and writes the visible part when any of
 * it survives, 0 when the whole segment is behind the plane. */
int ms_cam_clip_near(const ms_fix a[3], const ms_fix b[3], ms_fix near,
                     ms_fix a2[3], ms_fix b2[3]);

uint16_t ms_cam_clamp_pitch(uint16_t pitch);

#endif
