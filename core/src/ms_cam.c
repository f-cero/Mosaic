/* SPDX-License-Identifier: Apache-2.0 */
/* ms_cam.c — the 3D camera (PLAT-008). See ms_cam.h for the convention.
 *
 * Every routine here runs on game frames, not on pixels: the whole module is a
 * few hundred multiplications per frame whatever the resolution, because the
 * cost of 3D is in the rasteriser and the rasteriser only ever asks this module
 * for endpoints.
 */
#include "mosaic/ms_cam.h"

static ms_fix dot3(const ms_fix a[3], const ms_fix b[3])
{
    /* components are 16.16 and bounded by the world (a 512-cell map is 32768 px
     * at the far corner), so the sum of three 32-bit products fits int64 with
     * room to spare. */
    const int64_t s = (int64_t)a[0] * b[0] + (int64_t)a[1] * b[1] + (int64_t)a[2] * b[2];
    return (ms_fix)(s >> 16);
}

uint16_t ms_cam_clamp_pitch(uint16_t pitch)
{
    /* A turn count is unsigned, but pitch is the one angle that is naturally
     * signed: the top half of the range is "below the horizon". Read it through
     * int16_t once, clamp in degrees-signed turns, and write it back the same
     * way, so +100 degrees and -100 degrees clamp symmetrically instead of
     * one of them wrapping the long way round the circle. */
    int32_t p = (int16_t)pitch;
    if (p > MS_CAM_PITCH_MAX) p = MS_CAM_PITCH_MAX;
    if (p < -MS_CAM_PITCH_MAX) p = -MS_CAM_PITCH_MAX;
    return (uint16_t)(int16_t)p;
}

void ms_cam_look(ms_cam_t *c, ms_fix x, ms_fix y, ms_fix z,
                 uint16_t yaw, uint16_t pitch)
{
    if (!c) return;
    c->x = x; c->y = y; c->z = z;
    c->yaw = yaw;
    c->pitch = ms_cam_clamp_pitch(pitch);

    /* ms_sin/ms_cos return Q15 (32768 = 1.0), the engine's trig convention;
     * everything in this module is Q16, so the shift happens once, here, and
     * never at a call site. A basis built from Q15 values has length 0.25 in
     * Q16 terms, which is a bug that still draws a picture and only shows up
     * as "everything is four times too far away". */
    const ms_fix sy = ms_sin(yaw) << 1,  cy = ms_cos(yaw) << 1;
    const ms_fix sp = ms_sin(c->pitch) << 1, cp = ms_cos(c->pitch) << 1;

    /* forward tilts up out of the yaw plane by pitch */
    c->fwd[0] = ms_fix_mul(sy, cp);
    c->fwd[1] = sp;
    c->fwd[2] = ms_fix_mul(cy, cp);

    /* right is the yaw plane's right: it does not tilt, so the horizon stays
     * level no matter how far up or down the camera looks. That is what makes
     * the wall columns vertical. */
    c->right[0] = cy;
    c->right[1] = 0;
    c->right[2] = -sy;

    /* up = fwd x right. At yaw 0, pitch 0 this is (0, 1, 0); at pitch 90 deg it
     * lies horizontal behind the viewer, which is correct for a yaw-pitch rig. */
    c->up[0] = -ms_fix_mul(sy, sp);
    c->up[1] = cp;
    c->up[2] = -ms_fix_mul(cy, sp);
}

void ms_cam_init(ms_cam_t *c, int16_t cx, int16_t cy, uint16_t fov)
{
    if (!c) return;
    c->cx = cx; c->cy = cy;
    c->fov = fov;
    c->near = MS_FIX(8);
    c->x = c->y = c->z = 0;
    c->yaw = c->pitch = 0;

    /* proj = cx / tan(fov / 2). One division at setup, and every later
     * projection is a multiply and a divide by depth. tan is sin/cos in the
     * engine's own turn units, so there is no table and no float. */
    const ms_fix half = (ms_fix)(fov >> 1);
    ms_fix s = ms_sin(half), co = ms_cos(half);
    if (s <= 0) s = 1;                     /* a degenerate FOV must not divide by 0 */
    const ms_fix tan_half = ms_fix_div(s, co);
    c->proj = ms_fix_div((ms_fix)((int32_t)cx << 16), tan_half ? tan_half : 1);
    if (c->proj < MS_FIX(16)) c->proj = MS_FIX(16);
    ms_cam_look(c, 0, 0, 0, 0, 0);
}

void ms_cam_place(ms_cam_t *c, const ms_fix target[3],
                  uint16_t yaw, uint16_t pitch, ms_fix dist, ms_fix shoulder)
{
    if (!c || !target) return;
    /* Place first with the aim, then read the basis back to move the eye: the
     * aim is the input and the eye is derived, never the other way round. A
     * camera that is aimed by pointing at a target drifts off the reticle the
     * moment the target moves. */
    ms_cam_look(c, target[0], target[1], target[2], yaw, pitch);
    const ms_fix fx = c->fwd[0], fy = c->fwd[1], fz = c->fwd[2];
    const ms_fix rx = c->right[0], ry = c->right[1], rz = c->right[2];

    c->x = target[0] - ms_fix_mul(fx, dist) + ms_fix_mul(rx, shoulder);
    c->y = target[1] - ms_fix_mul(fy, dist) + ms_fix_mul(ry, shoulder);
    c->z = target[2] - ms_fix_mul(fz, dist) + ms_fix_mul(rz, shoulder);
}

void ms_cam_view(const ms_cam_t *c, const ms_fix p[3], ms_fix out[3])
{
    if (!c || !p || !out) return;
    const ms_fix d[3] = { p[0] - c->x, p[1] - c->y, p[2] - c->z };
    out[0] = dot3(d, c->right);
    out[1] = dot3(d, c->up);
    out[2] = dot3(d, c->fwd);
}

int ms_cam_project(const ms_cam_t *c, const ms_fix p[3],
                   int32_t *sx16, int32_t *sy16, ms_fix *depth)
{
    if (!c || !p) return 0;
    ms_fix v[3];
    ms_cam_view(c, p, v);
    if (v[2] <= c->near) return 0;         /* at or behind the plane: no image */
    /* (px * proj) is Q32; dividing by depth (Q16) leaves Q16 pixels. int64
     * because a 16.16 world coordinate times a 16.16 focal length is 32.32. */
    const int32_t x = (int32_t)(((int64_t)v[0] * c->proj) / v[2]);
    const int32_t y = (int32_t)(((int64_t)v[1] * c->proj) / v[2]);
    if (sx16) *sx16 = ((int32_t)c->cx << 16) + x;
    if (sy16) *sy16 = ((int32_t)c->cy << 16) - y;
    if (depth) *depth = v[2];
    return 1;
}

static int32_t round_px(int32_t q16)
{
    /* Round to nearest, symmetrically. Truncation toward zero was wrong in a way
     * that is invisible until it is measured: a point 100 px to the side at
     * 1000 px depth projects to 15.99998 px because the focal length is a
     * division, and truncating that lands one pixel high on every such point.
     * Symmetric rounding keeps a billboard's edges from moving in opposite
     * directions when it straddles x=0. */
    return (q16 >= 0) ? (int32_t)(((int64_t)q16 + 32768) >> 16)
                      : -(int32_t)((((int64_t)-q16) + 32768) >> 16);
}

int ms_cam_project_px(const ms_cam_t *c, const ms_fix p[3],
                      int16_t *sx, int16_t *sy, ms_fix *depth)
{
    int32_t x = 0, y = 0;
    if (!ms_cam_project(c, p, &x, &y, depth)) return 0;
    if (sx) *sx = (int16_t)round_px(x);
    if (sy) *sy = (int16_t)round_px(y);
    return 1;
}

void ms_cam_ray(const ms_cam_t *c, int32_t sx16, int32_t sy16, ms_fix dir[3])
{
    if (!c || !dir) return;
    if (c->proj <= 0) { dir[0] = c->fwd[0]; dir[1] = c->fwd[1]; dir[2] = c->fwd[2]; return; }
    /* screen offset from the centre, in pixels (Q16), then divided by the focal
     * length: that is the tangent of the angle off-axis, i.e. the same number
     * the projection multiplied by. */
    const ms_fix tx = ms_fix_div(sx16 - ((int32_t)c->cx << 16), c->proj);
    const ms_fix ty = ms_fix_div(((int32_t)c->cy << 16) - sy16, c->proj);
    for (int i = 0; i < 3; i++)
        dir[i] = c->fwd[i] + ms_fix_mul(c->right[i], tx) + ms_fix_mul(c->up[i], ty);
}

void ms_cam_ray_centre(const ms_cam_t *c, ms_fix dir[3])
{
    if (!c || !dir) return;
    dir[0] = c->fwd[0]; dir[1] = c->fwd[1]; dir[2] = c->fwd[2];
}

int ms_cam_clip_near(const ms_fix a[3], const ms_fix b[3], ms_fix near,
                     ms_fix a2[3], ms_fix b2[3])
{
    if (!a || !b || !a2 || !b2) return 0;
    const int ain = a[2] > near, bin = b[2] > near;
    if (!ain && !bin) return 0;
    for (int i = 0; i < 3; i++) { a2[i] = a[i]; b2[i] = b[i]; }
    if (ain && bin) return 1;

    /* t = (near - za) / (zb - za). The endpoints are on opposite sides, so the
     * denominator cannot be zero. */
    const ms_fix t = ms_fix_div(near - a[2], b[2] - a[2]);
    ms_fix *out = ain ? b2 : a2;           /* the end that has to move */
    const ms_fix *from = ain ? a : b;      /* and the end it moves from */
    const ms_fix *to   = ain ? b : a;
    for (int i = 0; i < 3; i++) out[i] = from[i] + ms_fix_mul(t, to[i] - from[i]);
    out[2] = near;
    return 1;
}
