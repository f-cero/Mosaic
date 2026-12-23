/* SPDX-License-Identifier: Apache-2.0
 * cam_test.c — the camera contract (PLAT-008).
 *
 * The camera is the one part of the 3D path whose errors are silently plausible:
 * a flipped pitch still draws a room, a yaw that turns the wrong way still
 * draws a room, and a projection that is off by a factor of two still draws a
 * room, just a claustrophobic one. So none of these checks look at a picture.
 * They assert the algebra, and the numbers in the detail column are the
 * evidence.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "mosaic/ms_cam.h"

static int fails;
static char det[192];

static void check(const char *n, int ok, const char *d)
{
    printf("  %-58s %s   %s\n", n, ok ? "PASS" : "FAIL", d);
    if (!ok) fails++;
}

/* 16.16 -> a double, for the report only. No engine code sees a float. */
static double F(ms_fix v) { return (double)v / 65536.0; }

static int near3(const ms_fix a[3], double x, double y, double z, double tol)
{
    return fabs(F(a[0]) - x) <= tol && fabs(F(a[1]) - y) <= tol &&
           fabs(F(a[2]) - z) <= tol;
}

int main(void)
{
    ms_cam_t c;
    ms_cam_init(&c, 160, 120, 16384);       /* 320x240, 90 degrees horizontal */

    /* 1. the lens: a 90-degree horizontal FOV on a 320-wide screen has a focal
     *    length of exactly 160 px, because tan(45) = 1. */
    snprintf(det, sizeof det, "proj = %.2f px", F(c.proj));
    check("90 deg across 320 px gives a 160 px focal length",
          fabs(F(c.proj) - 160.0) < 0.5, det);

    /* 2. the basis at rest: looking north, level. */
    ms_cam_look(&c, 0, 0, 0, 0, 0);
    snprintf(det, sizeof det, "fwd (%.3f %.3f %.3f) right (%.3f %.3f %.3f) up (%.3f %.3f %.3f)",
             F(c.fwd[0]), F(c.fwd[1]), F(c.fwd[2]),
             F(c.right[0]), F(c.right[1]), F(c.right[2]),
             F(c.up[0]), F(c.up[1]), F(c.up[2]));
    check("at rest: forward north, right east, up up",
          near3(c.fwd, 0, 0, 1, 0.002) && near3(c.right, 1, 0, 0, 0.002) &&
          near3(c.up, 0, 1, 0, 0.002), det);

    /* 3. yaw is a turn to the right: a quarter turn looks east. */
    ms_cam_look(&c, 0, 0, 0, 16384, 0);
    snprintf(det, sizeof det, "yaw 90 -> fwd (%.3f %.3f %.3f)", F(c.fwd[0]), F(c.fwd[1]), F(c.fwd[2]));
    check("a quarter turn of yaw looks east", near3(c.fwd, 1, 0, 0, 0.002), det);

    /* 4. pitch is positive up, and only forward tilts: right stays on the
     *    horizon, which is what keeps wall columns vertical. */
    ms_cam_look(&c, 0, 0, 0, 0, MS_CAM_PITCH_MAX);
    snprintf(det, sizeof det, "pitch %.1f deg -> fwd (%.3f %.3f %.3f) up (%.3f %.3f %.3f)",
             180.0 * (double)MS_CAM_PITCH_MAX / 32768.0,
             F(c.fwd[0]), F(c.fwd[1]), F(c.fwd[2]),
             F(c.up[0]), F(c.up[1]), F(c.up[2]));
    /* At the clamp the up vector is *nearly* horizontal: its y component is
     * cos(pitch), 0.098 at 84.4 degrees. It reaches zero only at the pole, which
     * is exactly what the clamp refuses to reach. */
    check("pitch tilts forward up and lets the up vector go nearly horizontal",
          near3(c.fwd, 0, 0.995, 0.098, 0.01) && fabs(F(c.up[1])) < 0.12 &&
          fabs(F(c.up[2])) > 0.9, det);

    /* 5. pitch is clamped short of the pole, in both directions. */
    ms_cam_look(&c, 0, 0, 0, 0, 20000);                       /* asked for +110 deg */
    const ms_fix up_hi = c.fwd[1];
    ms_cam_look(&c, 0, 0, 0, 0, (uint16_t)(int16_t)-20000);    /* and for -110 deg */
    snprintf(det, sizeof det, "clamped to %.1f and %.1f degrees",
             asin(F(up_hi)) * 57.2958, asin(F(-c.fwd[1])) * 57.2958);
    check("pitch stops short of the pole from above and below",
          F(up_hi) > 0.99 && F(up_hi) < 0.99999 && F(c.fwd[1]) < -0.99, det);

    /* 6. the basis stays orthonormal across a sweep: dot products ~0, unit
     *    lengths. This is the check that catches a sign error that a single
     *    axis test would miss. */
    {
        double worst_dot = 0, worst_len = 0;
        for (int y = 0; y < 65536; y += 2731) {
            for (int p = -12000; p <= 12000; p += 3000) {
                ms_cam_look(&c, 0, 0, 0, (uint16_t)y, (uint16_t)(int16_t)p);
                const double fr = F(c.fwd[0]) * F(c.right[0]) + F(c.fwd[1]) * F(c.right[1]) + F(c.fwd[2]) * F(c.right[2]);
                const double fu = F(c.fwd[0]) * F(c.up[0]) + F(c.fwd[1]) * F(c.up[1]) + F(c.fwd[2]) * F(c.up[2]);
                const double ru = F(c.right[0]) * F(c.up[0]) + F(c.right[1]) * F(c.up[1]) + F(c.right[2]) * F(c.up[2]);
                const double lf = sqrt(F(c.fwd[0]) * F(c.fwd[0]) + F(c.fwd[1]) * F(c.fwd[1]) + F(c.fwd[2]) * F(c.fwd[2]));
                const double lr = sqrt(F(c.right[0]) * F(c.right[0]) + F(c.right[1]) * F(c.right[1]) + F(c.right[2]) * F(c.right[2]));
                const double lu = sqrt(F(c.up[0]) * F(c.up[0]) + F(c.up[1]) * F(c.up[1]) + F(c.up[2]) * F(c.up[2]));
                const double d = fmax(fabs(fr), fmax(fabs(fu), fabs(ru)));
                const double l = fmax(fabs(lf - 1), fmax(fabs(lr - 1), fabs(lu - 1)));
                if (d > worst_dot) worst_dot = d;
                if (l > worst_len) worst_len = l;
            }
        }
        snprintf(det, sizeof det, "worst |dot| %.5f, worst |len-1| %.5f over 120 poses",
                 worst_dot, worst_len);
        check("the basis is orthonormal everywhere, not just on the axes",
              worst_dot < 0.002 && worst_len < 0.002, det);
    }

    /* 7. projection: a point straight ahead lands on the centre, one to the
     *    right lands right of it by the tangent, and one above lands above. */
    ms_cam_look(&c, 0, 0, 0, 0, 0);
    {
        const ms_fix ahead[3] = { 0, 0, MS_FIX(1000) };
        const ms_fix rght[3]  = { MS_FIX(100), 0, MS_FIX(1000) };
        const ms_fix oben[3]  = { 0, MS_FIX(100), MS_FIX(1000) };
        int16_t ax, ay, rx, ry, ox, oy;
        const int pa = ms_cam_project_px(&c, ahead, &ax, &ay, NULL);
        const int pr = ms_cam_project_px(&c, rght, &rx, &ry, NULL);
        const int po = ms_cam_project_px(&c, oben, &ox, &oy, NULL);
        snprintf(det, sizeof det, "ahead (%d,%d) right (%d,%d) above (%d,%d)",
                 ax, ay, rx, ry, ox, oy);
        check("ahead is the centre, right is right, above is up",
              pa && pr && po && ax == 160 && ay == 120 && rx == 176 && ox == 160 && oy == 104, det);
    }

    /* 8. depth is the forward distance, not the euclidean one: a point off to
     *    the side is nearer than its distance from the eye, and that is what a
     *    depth buffer and a sprite's scale both want. */
    {
        const ms_fix side[3] = { MS_FIX(1000), 0, MS_FIX(1000) };
        ms_fix d = 0;
        ms_cam_project(&c, side, NULL, NULL, &d);
        snprintf(det, sizeof det, "depth %.1f for a point 1414 away", F(d));
        check("depth is forward distance", fabs(F(d) - 1000.0) < 1.0, det);
    }

    /* 9. the near plane: at it and behind it there is no image. */
    {
        const ms_fix behind[3] = { 0, 0, MS_FIX(-5) };
        const ms_fix at[3]     = { 0, 0, c.near };
        const ms_fix just[3]   = { 0, 0, c.near + MS_FIX(1) };
        snprintf(det, sizeof det, "behind %d at %d just in front %d",
                 ms_cam_project(&c, behind, NULL, NULL, NULL),
                 ms_cam_project(&c, at, NULL, NULL, NULL),
                 ms_cam_project(&c, just, NULL, NULL, NULL));
        check("the near plane rejects behind and at, accepts in front",
              ms_cam_project(&c, behind, NULL, NULL, NULL) == 0 &&
              ms_cam_project(&c, at, NULL, NULL, NULL) == 0 &&
              ms_cam_project(&c, just, NULL, NULL, NULL) == 1, det);
    }

    /* 10. clipping a segment that straddles the near plane: the wall behind you
     *     becomes a wall that starts at the plane, not a wall that vanishes. */
    {
        const ms_fix a[3] = { 0, 0, MS_FIX(-100) };   /* behind  */
        const ms_fix b[3] = { MS_FIX(100), 0, MS_FIX(100) }; /* in front */
        ms_fix a2[3], b2[3];
        const int ok = ms_cam_clip_near(a, b, c.near, a2, b2);
        snprintf(det, sizeof det, "clipped to (%.1f %.1f %.1f) -> (%.1f %.1f %.1f)",
                 F(a2[0]), F(a2[1]), F(a2[2]), F(b2[0]), F(b2[1]), F(b2[2]));
        check("a straddling segment is clipped to the near plane",
              ok && a2[2] == c.near && b2[2] == b[2] && F(a2[0]) > 0 && F(a2[0]) < 100, det);
        const ms_fix c2[3] = { 0, 0, MS_FIX(-1) };
        const ms_fix d2[3] = { 0, 0, MS_FIX(-2) };
        snprintf(det, sizeof det, "both behind -> %d", ms_cam_clip_near(c2, d2, c.near, a2, b2));
        check("a segment entirely behind is dropped",
              ms_cam_clip_near(c2, d2, c.near, a2, b2) == 0, det);
    }

    /* 11. the ray through a projected point returns to that point: project a
     *     known world point, shoot a ray through its pixel, and compare
     *     directions. This is the check that proves projection and unprojection
     *     are inverse, which is what aiming needs. */
    {
        ms_cam_look(&c, MS_FIX(48), MS_FIX(32), MS_FIX(-16), 20000, 3000);
        const ms_fix p[3] = { MS_FIX(300), MS_FIX(60), MS_FIX(400) };
        int32_t sx = 0, sy = 0;
        ms_fix d = 0, dir[3];
        const int ok = ms_cam_project(&c, p, &sx, &sy, &d);
        ms_cam_ray(&c, sx, sy, dir);
        const double dx = F(p[0] - c.x), dy = F(p[1] - c.y), dz = F(p[2] - c.z);
        const double tx = F(dir[0]) / F(dir[2]), ty = F(dir[1]) / F(dir[2]);
        snprintf(det, sizeof det, "tan %.4f/%.4f vs %.4f/%.4f", tx, ty, dx / dz, dy / dz);
        check("a ray through a point's pixel points at that point",
              ok && fabs(tx - dx / dz) < 0.004 && fabs(ty - dy / dz) < 0.004, det);
    }

    /* 12. the authority ray does not depend on where the eye is: 1P and 3P with
     *     the same aim are the same shot (PLAT-012). */
    {
        ms_cam_t p1, p3;
        ms_cam_init(&p1, 160, 120, 16384);
        ms_cam_init(&p3, 160, 120, 16384);
        const ms_fix head[3] = { MS_FIX(100), MS_FIX(40), MS_FIX(100) };
        ms_cam_look(&p1, head[0], head[1], head[2], 30000, 2000);
        ms_cam_place(&p3, head, 30000, 2000, MS_FIX(40), MS_FIX(8));
        ms_fix a[3], b[3];
        ms_cam_ray_centre(&p1, a);
        ms_cam_ray_centre(&p3, b);
        snprintf(det, sizeof det, "1P (%.4f %.4f %.4f) 3P (%.4f %.4f %.4f)",
                 F(a[0]), F(a[1]), F(a[2]), F(b[0]), F(b[1]), F(b[2]));
        check("1P and 3P aim along the same ray", memcmp(a, b, sizeof a) == 0, det);
        snprintf(det, sizeof det, "eye 3P (%.1f %.1f %.1f), %.1f behind the head",
                 F(p3.x), F(p3.y), F(p3.z),
                 sqrt(pow(F(p3.x - head[0]), 2) + pow(F(p3.y - head[1]), 2) + pow(F(p3.z - head[2]), 2)));
        check("the third-person eye sits behind and to the side, not on the head",
              p3.x != head[0] && p3.y != head[1] && p3.z != head[2], det);
    }

    /* 13. with no shoulder offset the third-person camera's centre is exactly on
     *     the target, which is what makes the over-shoulder rig aimable at all. */
    {
        ms_cam_t p3;
        ms_cam_init(&p3, 160, 120, 16384);
        const ms_fix tgt[3] = { MS_FIX(64), MS_FIX(48), MS_FIX(64) };
        int16_t sx = 0, sy = 0;
        ms_cam_place(&p3, tgt, 12345, 1500, MS_FIX(48), 0);
        const int ok = ms_cam_project_px(&p3, tgt, &sx, &sy, NULL);
        snprintf(det, sizeof det, "target projects to (%d,%d) from %.0f px behind",
                 sx, sy, 48.0);
        check("the third-person camera looks at its target",
              ok && abs(sx - 160) <= 1 && abs(sy - 120) <= 1, det);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
