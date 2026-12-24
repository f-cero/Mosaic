/* SPDX-License-Identifier: Apache-2.0 */
/* ms_r3d.c — the 3D layer in integers (PLAT-006 runtime port).
 *
 * One frame is three passes over the screen and none of them allocates:
 *
 *   1. cast   one ray per column, bounded by the DDA safety distance, storing
 *             the hit so the draw pass does not have to cast again
 *   2. cull   group adjacent columns that hit the same face into ONE object and
 *             let ms_cull decide how far the frame is allowed to see; sprites
 *             are offered in the same budget
 *   3. draw   only the columns and sprites inside the emitted far plane
 *
 * The grouping in pass 2 is the reason "objects" is a meaningful unit here: a
 * 40-cell wall is one thing to draw, not 320 things, and a scene made of big flat
 * faces should not run out of budget before a scene made of doorknobs.
 */
#include "mosaic/ms_r3d.h"
#include <string.h>

#define CELL 8                      /* world px per cell                        */
#define FAR_GUARD (256 * MS_FIX_ONE) /* DDA stop: 256 px is past any fog setting */

typedef struct {
    int32_t hitx, hitz;             /* world px, 16.16: where the ray struck   */
    ms_fix  perp;                   /* perpendicular distance, cells, 16.16    */
    ms_fix  depth;                  /* view-space z of the strike               */
    uint8_t tex, side;
} colhit_t;

/* The palette base for one surface, hoisted out of every pixel loop. A texel is
 * then one index load and one colour load, and the palette a wall reads through
 * can never be the one a figure reads through by accident. */
static inline const uint16_t *pbase(const ms_r3d_world_t *w, int id)
{
    const unsigned p = (id >= 0 && id < MS_R3D_MAXTEX) ? w->tex_pal[id] : 0;
    return w->pal + (size_t)(p < MS_MAT_MAX ? p : 0) * MS_MAT_N;
}

static inline uint16_t texel(const ms_r3d_world_t *w, const uint16_t *pal,
                             int id, int u, int v)
{
    u &= (MS_R3D_TEXDIM - 1); v &= (MS_R3D_TEXDIM - 1);
    return pal[w->tex[((size_t)id * MS_R3D_TEXDIM * MS_R3D_TEXDIM) +
                      (size_t)(v * MS_R3D_TEXDIM) + u]];
}

/* Blend toward the fog colour. `a` is 0..32, and both ends are exact: at 0 the
 * texel is untouched, at 32 it is the fog colour to the bit. Shift-based, three
 * channels, no divide. This is per texel, which is why the fill budget is in px. */
static inline uint16_t fogmix(uint16_t c, uint16_t f, unsigned a)
{
    if (a == 0) return c;
    if (a >= 32) return f;
    const unsigned r = ((c >> 11) & 31), g = ((c >> 5) & 63), b = c & 31;
    const unsigned fr = ((f >> 11) & 31), fg = ((f >> 5) & 63), fb = f & 31;
    const unsigned R = (r * (32 - a) + fr * a) >> 5;
    const unsigned G = (g * (32 - a) + fg * a) >> 5;
    const unsigned B = (b * (32 - a) + fb * a) >> 5;
    return (uint16_t)((R << 11) | (G << 5) | B);
}

/* Project already-view-space coordinates, clamping instead of dropping: a wall
 * that straddles the near plane still has a column on screen, and the camera
 * module handed us the clip for the general case. Clamping z at the plane keeps
 * the column's geometry monotone; the artefact is a vertical smear at the very
 * edge of the screen, behind the player's own body. */
static int proj_view(const ms_cam_t *c, const ms_fix v[3], int *sx, int *sy)
{
    ms_fix z = v[2] > c->near ? v[2] : c->near;
    int32_t x = (int32_t)(((int64_t)v[0] * c->proj) / z);
    int32_t y = (int32_t)(((int64_t)v[1] * c->proj) / z);
    *sx = c->cx + (int)((x + 32768) >> 16);
    *sy = c->cy - (int)((y + 32768) >> 16);
    return 1;
}

/* How near a billboard may be and still be drawn. 2 px, not the camera's 8 px
 * near plane.
 *
 * That plane exists so a wall's projection stays finite -- it is a property of
 * the arithmetic, not of what an eye can see. A card three pixels in front of the
 * eye is in front of the eye, and dropping it made a figure walking into the
 * camera vanish while it still covered the entire frame: at 8 px a 30 px body
 * projects 600 px wide into a 320 px screen. */
#define SPR_NEAR ((ms_fix)(2 * MS_FIX_ONE))

/* Where a billboard starts dissolving as it comes at the eye. Eight pixels is
 * where the old near plane used to cut it dead, and also where a 30 px body
 * becomes wider than the frame -- the last distance at which "the whole figure is
 * on screen" is still true. */
#define SPR_FADE ((ms_fix)(8 * MS_FIX_ONE))

static int iabs(int v) { return v < 0 ? -v : v; }

/* Source-over, in 32nds. `dst` is what is already in the buffer -- already fogged
 * and already composited -- so a dissolved object shows what is behind it rather
 * than converging on the fog colour, which is what makes this transparency rather
 * than a tint. Same shape as fogmix: three channels, shifts, no divide, no float,
 * both ends exact so an opaque sprite is a plain copy. */
static inline uint16_t over(uint16_t src, uint16_t dst, unsigned a)
{
    if (a == 0) return dst;
    if (a >= 32) return src;
    const unsigned sr = ((src >> 11) & 31), sg = ((src >> 5) & 63), sb = src & 31;
    const unsigned dr = ((dst >> 11) & 31), dg = ((dst >> 5) & 63), db = dst & 31;
    return (uint16_t)((((sr * a + dr * (32 - a)) >> 5) << 11) |
                      (((sg * a + dg * (32 - a)) >> 5) << 5) |
                       ((sb * a + db * (32 - a)) >> 5));
}

/* Darken toward black, in 32nds. The fog blend pushes toward the haze colour;
 * a contact shadow pushes the other way, and both ends are exact so 0 leaves
 * the pixel untouched and 32 is the colour's own black. */
static inline uint16_t shade(uint16_t c, unsigned a)
{
    if (a == 0) return c;
    if (a >= 32) return 0;
    const unsigned r = ((c >> 11) & 31), g = ((c >> 5) & 63), b = c & 31;
    return (uint16_t)((((r * (32 - a)) >> 5) << 11) |
                      (((g * (32 - a)) >> 5) << 5) |
                       ((b * (32 - a)) >> 5));
}

/* How opaque a billboard is at this depth: the caller's alpha times an automatic
 * dissolve as it comes at the eye.
 *
 * The dissolve exists because a figure that walks into the lens has no other
 * graceful end. At 8 px it is wider than the frame, so the last frame that shows
 * it is the last frame that shows anything, and the next is empty corridor: a hard
 * cut from a solid block of texture to no figure at all. Fading over the last 6 px
 * turns that cut into a dissolve.
 *
 * The ramp reaches zero exactly at SPR_NEAR, where drawing stops, so there is no
 * residue at either end. Distance, not time: a figure sprinting past dissolves in
 * fewer frames than one walking, which is what should happen -- at that speed it is
 * a blur either way. */
static unsigned spr_opacity(const ms_r3d_sprite_t *s, ms_fix d)
{
    unsigned a = 32;
    if (d < SPR_FADE) {
        /* Continuous, in 16.16, not whole pixels. Truncating the distance to a
         * pixel first put a cliff at the bottom of the ramp: a billboard at
         * 2.9996 px floored to 2, giving alpha 0 one pixel early and a jump from
         * 5/32 to nothing -- which is the pop this ramp exists to remove, just
         * smaller. The ratio below is exact and the only cost is one 64-bit
         * divide per sprite per frame, of which there are at most 64. */
        const ms_fix span = SPR_FADE - SPR_NEAR;
        const ms_fix t = d > SPR_NEAR ? d - SPR_NEAR : 0;
        a = (unsigned)(((int64_t)t * 32) / span);
        if (a > 32) a = 32;
    }
    /* A caller's alpha multiplies the dissolve, so a ghost fading out near the
     * camera fades for both reasons rather than one overriding the other. */
    if (s->alpha) a = (a * s->alpha) >> 5;
    return a;
}



/* Length of a 2D direction, 16.16 in and out, integer only (isqrt on Q32).
 *
 * This exists because the DDA is only correct for a UNIT direction. ms_cam hands
 * the cast `fwd + right * tx`, whose length is sqrt(1 + tx^2) -- exactly 1 down
 * the middle of the screen and 1.41 at the edge of a 90 degree fov. Every
 * distance the walk computes is in units of that vector, so unnormalized, the
 * same wall reads 41 % farther at the edge of the frame than at the centre: the
 * strike lands outside the map, fog is applied to the wrong depth, and the far
 * plane is dragged out with it. The bug is invisible in the middle column, which
 * is why it survived this long. */
static ms_fix dir_len(ms_fix dx, ms_fix dz)
{
    const int64_t sq = (int64_t)dx * dx + (int64_t)dz * dz;    /* Q32 */
    if (sq <= 0) return MS_FIX_ONE;
    uint64_t v = (uint64_t)sq;                                  /* Q32 in, Q16 out */
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (ms_fix)(r ? r : 1);
}

/* ---- sky backdrop (PLAT-071) ----------------------------------------------
 *
 * The plane pass walks rows and hands each one a ray. A ray that points up used
 * to `continue`, so nothing wrote those pixels and the buffer clear -- the fog
 * colour -- showed through. That is the "black void above the horizon" recorded
 * in docs/51: not a tuning problem, a hole. The backdrop is filled by sampling a
 * panorama with the ray the pass had already computed.
 *
 * The sampling is one add per pixel. For a camera with no roll the horizontal
 * angle of a screen column is fixed per frame (pitch changes it slightly, not
 * enough to see), so it is resolved once into `skcol` for the whole frame and
 * the row loop only adds a row base to it. The vertical coordinate is the row's
 * elevation, resolved once per row -- 240 atans a frame, against 76 800 pixels.
 *
 * Everything is integer, including the atan. The approximation is exact at 0 and
 * at a quarter turn and within 0.6 % between; at 1024 columns a 0.6 % error is
 * six columns, which on a gradient sky is invisible and on a cloud edge is one
 * pixel of wobble as the camera pitches. That is the trade, and it is why the
 * sky is a backdrop and not geometry.
 */
static int32_t atan_unit(ms_fix u)          /* 0..65536 -> 0..8192 q16 turns */
{
    /* atan(u)/2pi ~= 0.125u + 0.04345u(1-u) */
    const int32_t a = (int32_t)(((int64_t)u * 8192) >> 16);
    const int32_t b = (int32_t)((((int64_t)u * (65536 - u)) >> 16) * 2848 >> 16);
    return a + b;
}

static int32_t atan_q16(ms_fix t)           /* |t| any -> 1/65536 turns */
{
    if (t == 0) return 0;
    int s = 1;
    if (t < 0) { t = -t; s = -1; }
    const int32_t r = (t <= MS_FIX_ONE) ? atan_unit(t)
                                        : 16384 - atan_unit(ms_fix_div(MS_FIX_ONE, t));
    return s * r;
}

static int32_t atan2_q16(ms_fix y, ms_fix x)
{
    if (x == 0) return y > 0 ? 16384 : (y < 0 ? -16384 : 0);
    int32_t a = atan_q16(ms_fix_div(y, x));
    if (x < 0) a += (y >= 0) ? 32768 : -32768;
    return a;
}

/* A row nothing in the world covers: the sky, or the flat fog colour when the
 * world has no backdrop. Never leaves a pixel unwritten. */
static void sky_row(ms_r3d_t *r, const ms_cam_t *cam, const int16_t *skcol,
                    int y, uint16_t *fb, uint16_t fog)
{
    const ms_r3d_world_t *w = &r->w;
    uint16_t *row = fb + (size_t)y * MS_R3D_W;
    r->st.sky += MS_R3D_W;
    r->st.fill += MS_R3D_W;
    if (!w->sky || !w->sky_h) {
        for (int x = 0; x < MS_R3D_W; x++) row[x] = fog;
        return;
    }
    ms_fix c3[3];
    ms_cam_ray(cam, (ms_fix)((int)cam->cx << 16), (ms_fix)(y << 16), c3);
    const ms_fix hl = dir_len(c3[0], c3[2]);
    const int32_t elev = atan_q16(hl ? ms_fix_div(c3[1], hl)
                                    : (c3[1] < 0 ? -(ms_fix)MS_FIX_ONE : (ms_fix)MS_FIX_ONE));
    const int32_t span = w->sky_hi - w->sky_lo;
    int ry = span ? (int)(((int64_t)(elev - w->sky_lo) * (int)(w->sky_h - 1)) / span) : 0;
    if (ry < 0) ry = 0;
    else if (ry > (int)w->sky_h - 1) ry = (int)w->sky_h - 1;
    const uint16_t *src = w->sky + (size_t)ry * w->sky_w;
    for (int x = 0; x < MS_R3D_W; x++) row[x] = src[skcol[x]];
}

/* ---- segment walls: geometry that is not a grid cell (PLAT-072) ----------
 * A cell wall is axis-aligned and one cell long, so a barrier that curves along
 * z jumps 8 px sideways whenever the curve crosses a cell boundary. That jump is
 * in world space: interpolating the projected top edge inside a face cannot
 * remove it, and it reads as a staircase along the barrier's top.
 *
 * So the drawn model is separated from the simulation model, the way Mode 7
 * separated its tilemap (game logic) from its texture (a picture with diagonal
 * edges). A segment is two floor points, a height and a texture. Per column the
 * ray is crossed with the segment's line in the x/z plane, and the nearest
 * crossing wins against whatever the grid wrote. The column is then drawn from
 * THAT column's own strike point, so the top edge is exact rather than
 * interpolated -- no staircase, and at any angle.
 *
 * Only the x/z components matter: a wall is vertical, so it does not care where
 * along the ray the eye height is. That is why a rolled camera would need the
 * ray at the column's own row, and why this is correct for the yaw+pitch the
 * camera actually uses.
 */
static void seg_walls(ms_r3d_t *r, const ms_cam_t *cam, const ms_cull_res_t *cu,
                      uint16_t *fb, const uint16_t *frow)
{
    const ms_r3d_world_t *w = &r->w;
    if (!w->seg || !w->n_seg) return;

    for (int x = 0; x < MS_R3D_W; x++) {
        ms_fix d[3];
        ms_cam_ray(cam, (ms_fix)(x << 16), (ms_fix)((int)cam->cy << 16), d);
        if (d[0] == 0 && d[2] == 0) continue;

        ms_fix best = (ms_fix)0x7FFFFFFF;   /* view depth of the nearest win */
        int bs = -1;
        ms_fix bu = 0, bx = 0, bz = 0;

        for (int i = 0; i < (int)w->n_seg; i++) {
            const ms_r3d_seg_t *s = &w->seg[i];
            const ms_fix ex = s->x1 - s->x0, ez = s->z1 - s->z0;
            const ms_fix px = s->x0 - cam->x, pz = s->z0 - cam->z;
            const int64_t len = dir_len(ex, ez);
            if (len <= 0) continue;
            /* det = E x D. Near-parallel segments have no stable strike and the
             * division below would explode; test the ratio, not the value, so
             * the threshold scales with the segment's length. */
            const int64_t det = (int64_t)ex * d[2] - (int64_t)ez * d[0];
            const int64_t adet = det < 0 ? -det : det;
            if (adet * 64 < len) continue;
            /* Cramer on the x/z pair, shifted to Q24 before the divide so the
             * Q16 result of a 1000 px scene cannot overflow 64 bits. */
            const int64_t pnum = (((int64_t)ex * pz - (int64_t)ez * px) >> 8);
            const int64_t snum = (((int64_t)d[0] * pz - (int64_t)d[2] * px) >> 8);
            const int64_t dsc  = det >> 8;
            const int64_t t  = (pnum << 16) / dsc;      /* px along the ray   */
            if (t <= 0) continue;
            const int64_t sv = (snum << 16) / dsc;      /* 0..65536 along seg */
            /* A shared corner rounds to just outside once; allow a hair. */
            if (sv < -1024 || sv > 65536 + 1024) continue;
            ms_fix p[3] = { cam->x + ms_fix_mul(d[0], (ms_fix)t), 0,
                            cam->z + ms_fix_mul(d[2], (ms_fix)t) };
            ms_fix v[3];
            ms_cam_view(cam, p, v);
            if (v[2] <= cam->near || v[2] >= best) continue;
            if (cu && v[2] > cu->far) continue;
            best = v[2]; bs = i;
            bx = p[0]; bz = p[2];
            bu = ms_fix_mul((ms_fix)sv, (ms_fix)len);
        }
        if (bs < 0) continue;

        const ms_r3d_seg_t *s = &w->seg[bs];
        const ms_fix h = s->h ? s->h : w->wall_h;
        /* The base is the segment's own height, not the plane: a rail on a hill
         * stands on the ground it was laid on and its top follows it. */
        ms_fix pt[3] = { bx, s->y0 + h, bz }, pb[3] = { bx, s->y0, bz };
        ms_fix vt[3], vb[3];
        int sx0, sy0, sx1, sy1;
        ms_cam_view(cam, pt, vt);
        ms_cam_view(cam, pb, vb);
        if (!proj_view(cam, vt, &sx0, &sy0)) continue;
        if (!proj_view(cam, vb, &sx1, &sy1)) continue;
        int y0 = sy0 < sy1 ? sy0 : sy1, y1 = sy0 < sy1 ? sy1 : sy0;
        if (y0 < 0) y0 = 0;
        if (y1 > MS_R3D_H - 1) y1 = MS_R3D_H - 1;
        if (y1 < y0) continue;

        const uint16_t *pp = pbase(w, s->tex);
        const unsigned a = (unsigned)(ms_cull_fog(cu, best) >> 3);
        const int span = y1 - y0 + 1;
        const int u = (int)((s->u0 + bu) >> 16) & (MS_R3D_TEXDIM - 1);
        uint16_t *col = fb + x;
        for (int y = y0; y <= y1; y++) {
            const int v = ((y - y0) * MS_R3D_TEXDIM) / span;
            col[(size_t)y * MS_R3D_W] = fogmix(texel(w, pp, s->tex, u, v),
                                               frow[x], a);
        }
        r->depth[x] = best;
        r->wtop[x] = (uint16_t)y0;
        r->st.cols++;
        r->st.fill += (uint32_t)span;
    }
}

/* ---- the circuit's road surface (PLAT-075) -------------------------------
 * A row of the frame is a straight line in world space. A closed ribbon of road
 * is crossed by a straight line an even number of times, and the road is the
 * inside of that crossing sequence -- so a row's road coverage is a list of
 * pixel spans, exact to the pixel at ANY angle, with no mask resolution to lose.
 * That is the whole idea; everything below is the arithmetic of it.
 *
 * The alternative everyone reaches for is a track texture with the road painted
 * into it. It cannot work at this scale: an 80 px road on a 4190 px lap needs a
 * map far larger than any palette budget, and quantising it to cells to make it
 * fit reintroduces the 8 px staircase this engine has already paid twice to
 * remove.
 */
/* Height of the circuit under a world point (PLAT-078).
 *
 * Each chord carries the road's height at both of its ends, so the surface can
 * climb. Callers only ask "how high is the ground here", and the answer is that
 * chord's own linear interpolation -- the same piecewise model the ribbon already
 * is, so a hill cannot disagree with the road drawn over it. */
static ms_fix track_h(const ms_r3d_track_t *t, ms_fix px, ms_fix pz)
{
    static int hint;
    if (hint < 0 || hint >= (int)t->n) hint = 0;
    for (int guard = 0; guard < 8; guard++) {
        const ms_r3d_chord_t *c = &t->c[hint];
        const ms_fix rx = px - c->cx, rz = pz - c->cz;
        const ms_fix al = c->s0 + ms_fix_mul(rx, c->tx) + ms_fix_mul(rz, c->tz);
        if (al < c->s0 && hint > 0) { hint--; continue; }
        if (al > c->s0 + c->len && hint + 1 < (int)t->n) { hint++; continue; }
        if (!c->len) return c->cy;
        ms_fix f = ms_fix_div(al - c->s0, c->len);
        if (f < 0) f = 0;
        if (f > 65536) f = 65536;
        return c->cy + ms_fix_mul(c->cy1 - c->cy, f);
    }
    return t->c[hint].cy;
}



/* Where the ray meets the chord's plane. 0 when it does not, ahead of the eye. */
static int chord_hit(const ms_r3d_chord_t *c, ms_fix gx, ms_fix gz,
                     const ms_cam_t *cam, const ms_fix d[3], ms_fix *tp)
{
    const ms_fix den = d[1] - ms_fix_mul(gx, d[0]) - ms_fix_mul(gz, d[2]);
    if (den >= 0) return 0;                 /* the plane's face turns away */
    const ms_fix yy = c->cy + ms_fix_mul(gx, cam->x - c->cx)
                             + ms_fix_mul(gz, cam->z - c->cz);
    const ms_fix t = ms_fix_div(yy - cam->y, den);
    if (t <= 0) return 0;
    *tp = t;
    return 1;
}

/* ---- the strip pass (PLAT-080) -------------------------------------------
 * The road is drawn as strips: one per chord, its four corners projected to
 * screen to get the band of rows it can cover, and every row in that band
 * filled between the chord's two edges. Three things come with it that a
 * per-row pass cannot express:
 *
 *  - a ROLLED cross-section. The height under a pixel is read from the chord's
 *    own plane, not from one y for the whole row, so the left edge can stand
 *    higher than the right. A banked corner was impossible before because a
 *    tilted plane is not a constant-y row.
 *  - OCCLUSION BY A CREST. The chords are painted FAR TO NEAR, so a nearer
 *    strip paints over a farther one and the road behind a rise disappears
 *    under the rise. The old pass solved one world line per row and had no way
 *    to know that a far point and a near point had landed on the same pixel.
 *  - one place to hang a contact shadow (PLAT-077) later.
 *
 * The plane. A chord's surface is bilinear with no twist term, so it is a plane:
 *
 *     y(x,z) = cy + ka*lat + kl*(along - s0),  ka = roll/half, kl = (cy1-cy)/len
 *
 * which reduces the row solve to the same shape the flat pass had --
 * t = num/den with den = dir.y - grad.dir -- one divide per chord-row, and at
 * roll = 0, kl = 0 it IS the flat solve. */

#define MIP2    ((ms_fix)(2 * 65536))
#define MIP4    ((ms_fix)(4 * 65536))
/* Nyquist for the 16 px marking: at 8 px per pixel a stripe cannot be
 * represented at all, only averaged, so this is the surface whose box covers a
 * whole stripe. Not a mip level in the usual sense -- see docs/56 section 8. */
#define MIPFLAT ((ms_fix)(8 * 65536))

typedef struct { uint8_t i; ms_fix z; } sord_t;
#define MAXSTRIP 256

/* dy/dx and dy/dz of the chord's plane. */
static void chord_grad(const ms_r3d_chord_t *c, ms_fix half, ms_fix *gx, ms_fix *gz)
{
    const ms_fix ka = half ? ms_fix_div(c->roll, half) : 0;
    const ms_fix kl = c->len ? ms_fix_div(c->cy1 - c->cy, c->len) : 0;
    *gx = ms_fix_mul(ka, -c->tz) + ms_fix_mul(kl, c->tx);
    *gz = ms_fix_mul(ka,  c->tx) + ms_fix_mul(kl, c->tz);
}

static void track_strips(ms_r3d_t *r, const ms_cam_t *cam, const ms_cull_res_t *cu,
                         uint16_t *fb, const uint16_t *frow)
{
    const ms_r3d_world_t *w = &r->w;
    const ms_r3d_track_t *tk = w->track;
    if (!tk || tk->n < 2) return;

    const int thalf = tk->half ? (int)tk->half : 1;
    const ms_fix half = MS_FIX(thalf);
    const ms_fix uscale = (ms_fix)(((int64_t)MS_R3D_TEXDIM << 16) / (2 * (int64_t)thalf));

    /* FAR TO NEAR, which is what makes a crest hide the road behind it. The
     * chords are in track order and a circuit comes back past the camera, so
     * track order is not depth order: without this sort the far side of the lap
     * paints over the near side whenever the two overlap on screen. */
    sord_t ord[MAXSTRIP];
    int n = 0;
    for (int i = 0; i < (int)tk->n && n < MAXSTRIP; i++) {
        const ms_r3d_chord_t *c = &tk->c[i];
        ms_fix p[3] = { c->cx, c->cy, c->cz }, v[3];
        ms_cam_view(cam, p, v);
        if (v[2] <= cam->near || v[2] > cu->far) continue;
        int j = n++;
        while (j > 0 && ord[j - 1].z < v[2]) { ord[j] = ord[j - 1]; j--; }
        ord[j].i = (uint8_t)i;
        ord[j].z = v[2];
    }

    for (int k = 0; k < n; k++) {
        const ms_r3d_chord_t *c = &tk->c[ord[k].i];
        ms_fix gx, gz;
        chord_grad(c, half, &gx, &gz);

        /* The band: the four corners, projected. The corners are where the roll
         * lives, so a banked chord's band is not symmetric about its centre. */
        const ms_fix qx[4] = { c->lx,  c->rx,  c->lx1, c->rx1 };
        const ms_fix qz[4] = { c->lz,  c->rz,  c->lz1, c->rz1 };
        const ms_fix qy[4] = { c->cy + c->roll, c->cy - c->roll,
                               c->cy1 + c->roll, c->cy1 - c->roll };
        int ytop = MS_R3D_H, ybot = -1, any = 0;
        for (int q = 0; q < 4; q++) {
            ms_fix wp[3] = { qx[q], qy[q], qz[q] }, v[3];
            int sx, sy;
            ms_cam_view(cam, wp, v);
            if (v[2] <= cam->near) v[2] = cam->near;
            proj_view(cam, v, &sx, &sy);
            if (v[2] > cu->far) continue;
            any = 1;
            if (sy < ytop) ytop = sy;
            if (sy > ybot) ybot = sy;
        }
        if (!any) continue;
        if (ytop < 0) ytop = 0;
        if (ybot > MS_R3D_H - 1) ybot = MS_R3D_H - 1;
        if (ybot < ytop) continue;

        int last0 = 0, last1 = -1;
        ms_fix zprev = -1;
        for (int y = ytop; y <= ybot; y++) {
            const ms_fix sy16 = (ms_fix)(y << 16);
            ms_fix rl[3], rr[3], ta, tb;
            ms_cam_ray(cam, 0, sy16, rl);
            ms_cam_ray(cam, (ms_fix)((MS_R3D_W - 1) << 16), sy16, rr);
            int xa_px = 0, xb_px = MS_R3D_W - 1;
            if (!chord_hit(c, gx, gz, cam, rl, &ta) ||
                !chord_hit(c, gx, gz, cam, rr, &tb)) {
                /* The plane turned edge-on at one end of the row, which on a
                 * banked chord is ordinary: the surface's own horizon can sit
                 * inside the frame. Skipping the row is what produced a band of
                 * grass straight through a banked corner. Re-solve over the span
                 * this chord had on the row below instead -- the road does not
                 * move a whole screen across in one row. */
                if (last1 < last0) continue;
                xa_px = last0; xb_px = last1;
                if (xa_px < 0) xa_px = 0;
                if (xb_px > MS_R3D_W - 1) xb_px = MS_R3D_W - 1;
                if (xb_px <= xa_px) continue;
                ms_cam_ray(cam, (ms_fix)(xa_px << 16), sy16, rl);
                ms_cam_ray(cam, (ms_fix)(xb_px << 16), sy16, rr);
                if (!chord_hit(c, gx, gz, cam, rl, &ta)) continue;
                if (!chord_hit(c, gx, gz, cam, rr, &tb)) continue;
            }
            const int xw = xb_px - xa_px;
            const ms_fix ax = cam->x + ms_fix_mul(rl[0], ta);
            const ms_fix az = cam->z + ms_fix_mul(rl[2], ta);
            const ms_fix bx = cam->x + ms_fix_mul(rr[0], tb);
            const ms_fix bz = cam->z + ms_fix_mul(rr[2], tb);
            /* lat is the across-road coordinate (positive = left), along is arc
             * length. Both are affine in screen x along this row, the same
             * assumption the old per-row sampler made. */
            const ms_fix la0 = ms_fix_mul(ax - c->cx, -c->tz) + ms_fix_mul(az - c->cz, c->tx);
            const ms_fix la1 = ms_fix_mul(bx - c->cx, -c->tz) + ms_fix_mul(bz - c->cz, c->tx);
            const ms_fix al0 = c->s0 + ms_fix_mul(ax - c->cx, c->tx) + ms_fix_mul(az - c->cz, c->tz);
            const ms_fix al1 = c->s0 + ms_fix_mul(bx - c->cx, c->tx) + ms_fix_mul(bz - c->cz, c->tz);
            const ms_fix dla = la1 - la0;
            if (dla == 0) continue;               /* edge-on: no width */

            /* Fractions along the row, CLAMPED before they become pixels. A
             * near edge-on chord divides by a step of a few units and the
             * quotient is astronomical; multiplying that by the width is an int
             * overflow, which is a span thrown to the far end of the screen and
             * a slash of road across the frame. */
#define CLAMPC(x) ((x) < -(2 * 65536) ? -(2 * 65536) : ((x) > (3 * 65536) ? (3 * 65536) : (x)))
            ms_fix ua = CLAMPC(ms_fix_div(-half - la0, dla));
            ms_fix ub = CLAMPC(ms_fix_div( half - la0, dla));
            if (ua > ub) { const ms_fix t = ua; ua = ub; ub = t; }
            int x0 = xa_px + (int)((ua * xw) >> 16) - 1;
            int x1 = xa_px + (int)((ub * xw) >> 16) + 1;
            /* and where along is inside this chord, so a chord's extension past
             * its own ends is never painted twice */
            const ms_fix dal = al1 - al0;
            if (dal != 0) {
                ms_fix va = CLAMPC(ms_fix_div(c->s0 - al0, dal));
                ms_fix vb = CLAMPC(ms_fix_div(c->s0 + c->len - al0, dal));
                if (va > vb) { const ms_fix t = va; va = vb; vb = t; }
                const int xa = xa_px + (int)((va * xw) >> 16);
                const int xb = xa_px + (int)((vb * xw) >> 16);
                if (xa > x0) x0 = xa;
                if (xb < x1) x1 = xb;
            }
            if (x0 < 0) x0 = 0;
            if (x1 > MS_R3D_W - 1) x1 = MS_R3D_W - 1;
            if (x1 < x0) continue;
            last0 = x0; last1 = x1;

            /* depth at the span's middle, for fog and for the mip footprint */
            const ms_fix fc = (ms_fix)(((int64_t)((x0 + x1) / 2 - xa_px) << 16) / xw);
            const ms_fix mx = ax + ms_fix_mul(bx - ax, fc);
            const ms_fix mz = az + ms_fix_mul(bz - az, fc);
            const ms_fix my = c->cy + ms_fix_mul(gx, mx - c->cx) + ms_fix_mul(gz, mz - c->cz);
            ms_fix mp[3] = { mx, my, mz }, mv[3];
            ms_cam_view(cam, mp, mv);
            if (mv[2] > cu->far) continue;
            const unsigned a = (unsigned)(ms_cull_fog(cu, mv[2]) >> 3);

            /* footprint: the larger of the along-row step and the row-to-row
             * step. The dash is a horizontal band crossed by columns, so it is
             * the row-to-row step that decides -- docs/56 section 8. */
            const ms_fix astep = (ms_fix)((dal < 0 ? -dal : dal) / xw);
            const ms_fix vfoot = zprev < 0 ? 0
                               : (mv[2] > zprev ? mv[2] - zprev : zprev - mv[2]);
            zprev = mv[2];
            ms_fix fp = astep > vfoot ? astep : vfoot;
            fp += (ms_fix)(((x0 ^ y) & 3) * 21845);
            uint8_t id = tk->tex;
            int sh = 0;
            if (tk->tex16 && fp >= MIPFLAT)     { id = tk->tex16; sh = 4; }
            else if (tk->tex4 && fp >= MIP4)    { id = tk->tex4;  sh = 2; }
            else if (tk->tex2 && fp >= MIP2)    { id = tk->tex2;  sh = 1; }
            const uint16_t *pp = pbase(w, id);

            const ms_fix fx0 = (ms_fix)(((int64_t)(x0 - xa_px) << 16) / xw);
            ms_fix lat = la0 + ms_fix_mul(dla, fx0);
            ms_fix aln = al0 + ms_fix_mul(dal, fx0);
            const ms_fix dlatp = (ms_fix)(dla / xw);
            const ms_fix dalnp = (ms_fix)(dal / xw);
            uint16_t *row = fb + (size_t)y * MS_R3D_W;
            for (int x = x0; x <= x1; x++) {
                const ms_fix uq = ms_fix_mul(lat + half, uscale);
                row[x] = fogmix(texel(w, pp, id, (int)(uq >> 16),
                                      (int)(aln >> 16) >> sh), frow[x], a);
                lat += dlatp; aln += dalnp;
            }
        }
    }
}

void ms_r3d_init(ms_r3d_t *r, const ms_r3d_world_t *w)
{
    if (!r) return;
    memset(r, 0, sizeof(*r));
    if (w) r->w = *w;
}

void ms_r3d_stat_reset(ms_r3d_t *r) { if (r) memset(&r->st, 0, sizeof r->st); }

unsigned ms_r3d_overdraw(const ms_r3d_t *r)
{
    if (!r) return 0;
    return (unsigned)(((uint64_t)r->st.fill * 100u) / (MS_R3D_W * MS_R3D_H));
}

void ms_r3d_frame(ms_r3d_t *r, const ms_cam_t *cam, const ms_r3d_cfg_t *cfg,
                  const ms_r3d_sprite_t *spr, int n_spr, uint16_t *fb,
                  uint16_t fog, ms_cull_res_t *out)
{
    if (!r || !cam || !fb) return;
    const ms_r3d_world_t *w = &r->w;

    /* the buffer starts as the fog colour, so "culled" and "fogged" are the same
     * pixels and the far plane has nothing to reveal */
    for (int i = 0; i < MS_R3D_W * MS_R3D_H; i++) fb[i] = fog;

    static colhit_t hit[MS_R3D_W];
    static uint8_t  face_ok[MS_R3D_W];  /* 1 = this column's face won a slot  */
    static uint8_t  spr_ok[64];         /* 1 = this billboard won a slot      */
    static uint8_t  spr_op[64];         /* opacity in 32nds; 0 = do not draw  */
    static ms_fix   wdep[MS_R3D_W];     /* wall depth per column, px 16.16    */
    ms_cull_t cull;
    ms_cull_begin(&cull, cfg ? &(ms_cull_cfg_t){ cfg->max_items, cfg->max_px, cfg->fade }
                             : &(ms_cull_cfg_t){ MS_CULL_MAX, 400000u, MS_CULL_FADE });
    const ms_fix walk = (cfg && cfg->max_dist) ? cfg->max_dist : FAR_GUARD;

    /* ---- pass 1: cast ---------------------------------------------------- */
    for (int x = 0; x < MS_R3D_W; x++) {
        hit[x].tex = 0; hit[x].depth = walk;
        const ms_fix tx = ms_fix_div((ms_fix)((x - cam->cx) << 16), cam->proj);
        ms_fix rdx = cam->fwd[0] + ms_fix_mul(cam->right[0], tx);
        ms_fix rdz = cam->fwd[2] + ms_fix_mul(cam->right[2], tx);
        if (rdx == 0 && rdz == 0) continue;
        /* Unit length, so the DDA's cells are cells and its perpendicular really
         * is perpendicular. See dir_len. */
        {
            const ms_fix rl = dir_len(rdx, rdz);
            rdx = ms_fix_div(rdx, rl);
            rdz = ms_fix_div(rdz, rl);
        }

        int mx = (int)(cam->x / (CELL * MS_FIX_ONE));
        int mz = (int)(cam->z / (CELL * MS_FIX_ONE));
        const int stx = rdx < 0 ? -1 : 1, stz = rdz < 0 ? -1 : 1;
        const ms_fix ddx = rdx ? ms_fix_div(MS_FIX_ONE, iabs(rdx)) : (ms_fix)0x3FFFFFFF;
        const ms_fix ddz = rdz ? ms_fix_div(MS_FIX_ONE, iabs(rdz)) : (ms_fix)0x3FFFFFFF;
        const ms_fix fx = (ms_fix)cam->x / CELL;   /* Q16 px / 8 -> Q16 cells */
        const ms_fix fz = (ms_fix)cam->z / CELL;
        /* The DDA walks cell boundaries: fx is Q16 CELLS while mx is an
         * integer cell index, so the first boundary distance must subtract like
         * with like. Mixing them (an integer 4 minus a Q16 3.5) made the first
         * step hugely negative, which put the first hit one cell away at 8 px --
         * a wall in your face and a frame with nothing else in it. */
        const ms_fix cellx = (ms_fix)mx << 16, cellz = (ms_fix)mz << 16;
        ms_fix sdx = rdx < 0 ? ms_fix_mul(fx - cellx, ddx)
                             : ms_fix_mul(cellx + MS_FIX_ONE - fx, ddx);
        ms_fix sdz = rdz < 0 ? ms_fix_mul(fz - cellz, ddz)
                             : ms_fix_mul(cellz + MS_FIX_ONE - fz, ddz);
        int side = 0, guard = 0;
        while (guard++ < 512) {
            if (sdx < sdz) { sdx += ddx; mx += stx; side = 0; }
            else           { sdz += ddz; mz += stz; side = 1; }
            if (mx < 0 || mz < 0 || mx >= w->w || mz >= w->h) break;
            const uint8_t id = w->cell[mz * w->w + mx];
            if (!id) continue;
            /* The strike comes from the PLANE the ray crossed, not from the
             * accumulated walk parameter. The old form took a per-axis parameter,
             * multiplied it by the whole direction, and added the camera's
             * fractional offset to a cell index -- so a grazing column reported a
             * hit outside the map: column 280 read z = 245 px in a 192 px grid,
             * which is how a 168 px corridor grew a 1312 px far plane. Crossing a
             * plane fixes both coordinates by construction: x is the cell boundary
             * exactly, and z follows from the ray's own slope. */
            if (side == 0 && rdx == 0) continue;    /* no x component: no x plane */
            if (side == 1 && rdz == 0) continue;
            ms_fix tx_cell, tz_cell;
            if (side == 0) {
                tx_cell = ((ms_fix)mx << 16) + (stx > 0 ? 0 : MS_FIX_ONE);
                tz_cell = fz + ms_fix_mul(tx_cell - fx, ms_fix_div(rdz, rdx));
            } else {
                tz_cell = ((ms_fix)mz << 16) + (stz > 0 ? 0 : MS_FIX_ONE);
                tx_cell = fx + ms_fix_mul(tz_cell - fz, ms_fix_div(rdx, rdz));
            }
            /* Perpendicular distance to that plane, in cells. With a unit
             * direction this IS the perpendicular distance: the thing fog and the
             * far plane are measured in. */
            const ms_fix perp_c = side == 0 ? ms_fix_div(iabs(tx_cell - fx), iabs(rdx))
                                           : ms_fix_div(iabs(tz_cell - fz), iabs(rdz));
            const ms_fix perp = ms_fix_mul(perp_c, MS_FIX(CELL));       /* px    */
            if (perp > walk) break;
            const ms_fix px = ms_fix_mul(tx_cell, MS_FIX(CELL));
            const ms_fix pz = ms_fix_mul(tz_cell, MS_FIX(CELL));
            hit[x].hitx = px; hit[x].hitz = pz;
            hit[x].perp = perp; hit[x].tex = id; hit[x].side = (uint8_t)side;
            ms_fix p[3] = { px, 0, pz };
            ms_fix v[3];
            ms_cam_view(cam, p, v);
            hit[x].depth = v[2] > cam->near ? v[2] : cam->near;
            break;
        }
    }

    /* What stands between the eye and everything behind it, per column. This is
     * the quantity pass 2 was missing: without it a billboard's depth is offered
     * as if the wall in front of it did not exist, and a figure behind a pillar
     * drags the far plane out to a depth nothing can look at. A column with no
     * wall gets the largest depth there is, so it occludes nothing. */
    for (int x = 0; x < MS_R3D_W; x++)
        wdep[x] = hit[x].tex ? hit[x].depth : (ms_fix)0x7FFFFFFF;
    memset(spr_ok, 0, sizeof spr_ok);

    /* ---- pass 2: group columns into faces, and cull ----------------------- */
    for (int x = 0; x < MS_R3D_W; ) {
        const uint8_t id = hit[x].tex;
        if (!id) { face_ok[x++] = 0; continue; }
        int e = x + 1;
        while (e < MS_R3D_W && hit[e].tex == id &&
               iabs(hit[e].hitx - hit[e - 1].hitx) < 3 * CELL * MS_FIX_ONE / 2) e++;
        /* projected extent of the face, from its middle column */
        ms_fix top[3] = { hit[(x + e) / 2].hitx, w->wall_h, hit[(x + e) / 2].hitz };
        ms_fix bot[3] = { top[0], 0, top[2] };
        int sx0, sy0, sx1, sy1;
        ms_fix vt[3], vb[3];
        ms_cam_view(cam, top, vt);
        ms_cam_view(cam, bot, vb);
        proj_view(cam, vt, &sx0, &sy0);
        proj_view(cam, vb, &sx1, &sy1);
        int y0 = sy0 < sy1 ? sy0 : sy1, y1 = sy0 < sy1 ? sy1 : sy0;
        if (y0 < 0) y0 = 0;
        if (y1 > MS_R3D_H - 1) y1 = MS_R3D_H - 1;
        const int hpx = y1 - y0 + 1;
        /* A face spans a RANGE of depths: the side of a corridor starts at the
         * eye and ends at the far wall. It is ordered by where it starts and
         * accounted to where it ends, because the far plane must cover the
         * deepest pixel an accepted object writes -- otherwise the budget buys a
         * wall and the fog then cuts the far half of it, which is the seam. */
        ms_fix dmin = hit[x].depth, dmax = hit[x].depth;
        for (int i = x; i < e; i++) {
            if (hit[i].depth < dmin) dmin = hit[i].depth;
            if (hit[i].depth > dmax) dmax = hit[i].depth;
        }
        ms_cull_add_span(&cull, dmin, dmax, x, y0, e - x, hpx, MS_CULL_WALL, 0);
        for (int i = x; i < e; i++) face_ok[i] = 0;
        x = e;
    }

    /* sprites are objects too, and they are offered before the decision so a
     * near sprite can take budget from a far wall -- which is the point */
    ms_fix sx_view[64][3];
    for (int i = 0; i < n_spr && i < 64; i++) {
        ms_fix p[3] = { spr[i].x, spr[i].y, spr[i].z };
        ms_cam_view(cam, p, sx_view[i]);
    }
    for (int i = 0; i < n_spr && i < 64; i++) {
#ifdef MS_R3D_STALE_NEAR
        if (sx_view[i][2] <= cam->near) continue;   /* the old pop, for the test */
#else
        if (sx_view[i][2] <= SPR_NEAR) continue;
#endif
        /* Opacity is decided once, here, and carried to the draw pass. A fully
         * dissolved object must cost no budget and write no pixel, and two
         * independent answers to "how faded is it" is one too many. */
        spr_op[i] = (uint8_t)spr_opacity(&spr[i], sx_view[i][2]);
        if (!spr_op[i]) continue;
        const ms_fix size = spr[i].size ? spr[i].size : MS_FIX(16);
        const ms_fix wpx = ms_fix_div(ms_fix_mul(size, cam->proj), sx_view[i][2]);
        int cx0 = 0, cy0 = 0;
        proj_view(cam, sx_view[i], &cx0, &cy0);
        const int half = (int)((wpx + 32768) >> 16) / 2;
        if (half <= 0) continue;
        const int bx0 = cx0 - half, by0 = cy0 - half;
        const int bx1 = cx0 + half, by1 = cy0 + half;
        if (bx1 < 0 || bx0 >= MS_R3D_W || by1 < 0 || by0 >= MS_R3D_H)
            continue;                       /* entirely off screen: no object  */
        /* Is any column of this billboard in front of the wall in that column?
         * A figure behind a pillar writes no pixel, so offering it would spend
         * budget a visible thing could have used and would claim a depth nobody
         * can see. Per column, so a figure half behind a pillar still counts --
         * it does write pixels. The wall must also be tall enough to hide it,
         * otherwise the silhouette above the wall is real and the billboard is
         * offered on the conservative side. */
        int visible = 0;
        if (w->wall_h >= spr[i].y + (size >> 1)) {
            const int lo = bx0 < 0 ? 0 : bx0;
            const int hi = bx1 >= MS_R3D_W ? MS_R3D_W - 1 : bx1;
            for (int x = lo; x <= hi; x++)
                if (sx_view[i][2] < wdep[x]) { visible = 1; break; }
        } else {
            visible = 1;
        }
        if (!visible) { r->st.spr_culled++; continue; }
        /* Bill the part that is on screen, not the part that is not. The budget
         * is in pixels the frame actually writes, so a figure walking up to the
         * lens was charged 685 x 685 px of which the frame pays for 320 x 240 --
         * and blew a 400 000 px budget while covering a fifth of it. That was the
         * second half of the same pop: the near plane and the budget fired within
         * a pixel of each other, so it looked like one defect. */
#ifdef MS_R3D_STALE_NEAR
        ms_cull_add(&cull, sx_view[i][2], bx0, by0, half * 2, half * 2,
                    MS_CULL_SPRITE, (int)(0x80 | (i & 0x7F)));
#else
        {
            const int ox0 = bx0 < 0 ? 0 : bx0, oy0 = by0 < 0 ? 0 : by0;
            const int ox1 = bx1 > MS_R3D_W - 1 ? MS_R3D_W - 1 : bx1;
            const int oy1 = by1 > MS_R3D_H - 1 ? MS_R3D_H - 1 : by1;
            ms_cull_add(&cull, sx_view[i][2], ox0, oy0, ox1 - ox0 + 1, oy1 - oy0 + 1,
                        MS_CULL_SPRITE, (int)(0x80 | (i & 0x7F)));
        }
#endif
    }

    ms_cull_res_t cu = ms_cull_end(&cull);
    /* A far plane of zero makes the fog ramp divide by nothing and paint the whole
     * frame fog. Reachable now that a billboard may be closer than one cell: one
     * figure at 3 px in an open field is the only candidate, and its reach
     * quantizes down to nothing. One cell is the smallest plane fog can be scaled
     * from, and it is 8 px of visibility, so nothing is lost. */
    if (cu.far < MS_CULL_STEP * MS_FIX_ONE) cu.far = MS_CULL_STEP * MS_FIX_ONE;
    if (out) *out = cu;

    /* The budget decides; the offer does not. Mark exactly the candidates that
     * survived, so a face or a billboard that lost the budget cannot draw. The
     * offer used to set this directly, which meant a rejected thing drew anyway
     * as long as it was inside the far plane -- and now that accepted faces reach
     * farther than rejected ones start, that hole is reachable rather than
     * theoretical. */
    for (uint16_t k = 0; k < cu.n; k++) {
        const ms_cand_t *a = ms_cull_at(&cull, k);
        if (!a) continue;
        if (a->kind == MS_CULL_WALL) {
            const int x1 = a->x + a->w;
            for (int x = a->x < 0 ? 0 : a->x; x < x1 && x < MS_R3D_W; x++)
                face_ok[x] = 1;
        } else {
            spr_ok[a->id & 0x7F] = 1;
        }
    }

    /* ---- pass 3: draw ---------------------------------------------------- */
    /* One column-angle table for the sky, per frame, from the camera's own rays.
     * Doing it here rather than caching it on fov is what makes the backdrop
     * follow yaw correctly: the ray already contains the yaw, so there is no
     * separate scroll term to get out of step with the world. */
    int16_t skcol[MS_R3D_W];
    if (w->sky) {
        for (int x = 0; x < MS_R3D_W; x++) {
            ms_fix c3[3];
            ms_cam_ray(cam, (ms_fix)(x << 16), (ms_fix)((int)cam->cy << 16), c3);
            const int32_t a = atan2_q16(c3[0], c3[2]);
            skcol[x] = (int16_t)((((int64_t)a * w->sky_w) >> 16) & (w->sky_w - 1));
        }
    }

    /* The haze colour, per column, taken from the picture rather than tuned to
     * it (PLAT-071). `fog` is one RGB565 value, but a sunset is not one colour:
     * the fully-hazed end of the road was meeting a bright sky with a dark
     * average, and the join read as a one-pixel line at the horizon. Deriving
     * the haze from the panorama's bottom row at the same column the road is
     * ending in makes the join exact everywhere, for any sky, with no constant
     * to keep in sync. Owner-colour test that settled it: floor green, wall
     * blue, sky magenta -- the row in question contained no unwritten pixel, it
     * contained a blend of road and fog. */
    uint16_t frow[MS_R3D_W];
    if (w->sky && w->sky_h) {
        const uint16_t *bot = w->sky + (size_t)(w->sky_h - 1) * w->sky_w;
        for (int x = 0; x < MS_R3D_W; x++) frow[x] = bot[skcol[x]];
    } else {
        for (int x = 0; x < MS_R3D_W; x++) frow[x] = fog;
    }

    /* the floor and the ceiling first: they are the surface everything sits on,
     * and drawing them first lets a wall simply overwrite its columns */
    /* The spans of the row above, for the fallback below. */

    /* Depth of the last row that drew ground. Marched from the top of the frame
     * downwards, the ground gets NEARER, so the difference of two rows' depths
     * is the world distance a pixel covers vertically -- the footprint that a
     * marking's 16 px period has to survive. */
        for (int y = 0; y < MS_R3D_H; y++) {
        const ms_fix sy16 = (ms_fix)(y << 16);
        ms_fix rl[3], rr[3];
        ms_cam_ray(cam, 0, sy16, rl);
        ms_cam_ray(cam, (ms_fix)((MS_R3D_W - 1) << 16), sy16, rr);
        /* The guard that used to stand here read
         *     if (!down && rl[1] >= 0) continue;
         * and `!down` IS `rl[1] >= 0`, so it fired on every upward row and the
         * ceiling could never draw in any world -- docs/51 blamed `wall_h`. A
         * row exactly on the horizon has no plane to intersect, and that is the
         * only row that may be skipped. */
        if (rl[1] == 0) { sky_row(r, cam, skcol, y, fb, fog); continue; }
        const int down = rl[1] < 0;                 /* floor below, ceiling above */
        /* An open sky is the ceiling. */
        if (!down && w->sky) { sky_row(r, cam, skcol, y, fb, fog); continue; }
        ms_fix plane = down ? 0 : w->wall_h;
        ms_fix t0 = ms_fix_div(plane - cam->y, rl[1]);
        ms_fix t1 = ms_fix_div(plane - cam->y, rr[1]);
        if (t0 <= 0 || t1 <= 0) continue;
        ms_fix wx0 = cam->x + ms_fix_mul(rl[0], t0);
        ms_fix wz0 = cam->z + ms_fix_mul(rl[2], t0);
        ms_fix wx1 = cam->x + ms_fix_mul(rr[0], t1);
        ms_fix wz1 = cam->z + ms_fix_mul(rr[2], t1);
        /* A hill, when the world has one. The floor under this row is not at y=0,
         * it is at the circuit's height there -- so solve once on the flat plane
         * to find WHERE the row lands, read the height at that point, and solve
         * again at that height. One iteration suffices because a grade is a few
         * per cent: the second solve moves the row a fraction of a pixel while
         * the first one moves the picture by the whole hill. */
        if (down && w->track && w->track->n) {
            const ms_fix hh = track_h(w->track, (wx0 + wx1) / 2, (wz0 + wz1) / 2);
            if (hh != 0) {
                t0 = ms_fix_div(hh - cam->y, rl[1]);
                t1 = ms_fix_div(hh - cam->y, rr[1]);
                if (t0 <= 0 || t1 <= 0) continue;
                plane = hh;
                wx0 = cam->x + ms_fix_mul(rl[0], t0);
                wz0 = cam->z + ms_fix_mul(rl[2], t0);
                wx1 = cam->x + ms_fix_mul(rr[0], t1);
                wz1 = cam->z + ms_fix_mul(rr[2], t1);
            }
        }
        /* depth of the row's middle, for the cull's fog and for the plane cut */
        const ms_fix mxp = (wx0 + wx1) / 2, mzp = (wz0 + wz1) / 2;
        ms_fix mp[3] = { mxp, plane, mzp }, mv[3];
        ms_cam_view(cam, mp, mv);
        /* Past the far plane the floor does not reach the horizon -- a ground
         * plane never does -- so these rows are not "culled", they are the gap
         * between the road's last drawn row and the skyline. Filling them from
         * the backdrop makes the join structural: the haze at the end of the
         * road IS the bottom of the panorama, so no fog colour has to be tuned
         * to match a picture. */
        if (mv[2] > cu.far) { sky_row(r, cam, skcol, y, fb, fog); continue; }

        /* A rise hides what is behind it. Marching from the horizon towards the
         * eye the ground must keep getting nearer, so a row that comes back
         * FARTHER than the last one drawn is on the far side of a crest, and the
         * honest pixel there is the sky behind it. OutRun-lineage engines clipped
         * this with "a segment whose screen_y is lower than the last drawn is not
         * shown"; this is that test in depth, one compare, no per-column state. */

        const unsigned a = (unsigned)(ms_cull_fog(&cu, mv[2]) >> 3);
        const ms_fix dx = (wx1 - wx0) / MS_R3D_W, dz = (wz1 - wz0) / MS_R3D_W;
        const uint8_t id = down ? w->floor_id : w->ceil_id;
        const uint16_t *pp = pbase(w, id);
        ms_fix wx = wx0, wz = wz0;
        uint16_t *row = fb + (size_t)y * MS_R3D_W;

        /* The circuit, when the world has one. The spans are solved for THIS row
         * (see track_spans); inside a span the road texture is sampled with u
         * across the road and v along the arc, and the two counters are advanced
         * by a constant per pixel because the row's world position is linear in
         * x. So exact road edges and markings that turn cost one compare per
         * pixel, and outside a span a pixel is the infield exactly as before. */
        for (int x = 0; x < MS_R3D_W; x++) {
            const int u = (int)(wx >> 16), v = (int)(wz >> 16);
            row[x] = fogmix(texel(w, pp, id, u, v), frow[x], a);
            wx += dx; wz += dz;
        }
        r->st.planes += MS_R3D_W;
        r->st.fill += MS_R3D_W;
    }

    /* walls */
    for (int x = 0; x < MS_R3D_W; x++) {
        r->depth[x] = (ms_fix)0x7FFFFFFF;
        r->wtop[x] = 0;
        if (!face_ok[x]) continue;
        if (hit[x].depth > cu.far) continue;
        ms_fix top[3] = { hit[x].hitx, w->wall_h, hit[x].hitz };
        ms_fix bot[3] = { top[0], 0, top[2] };
        ms_fix vt[3], vb[3];
        int x0, y0, x1, y1;
        ms_cam_view(cam, top, vt);
        ms_cam_view(cam, bot, vb);
        proj_view(cam, vt, &x0, &y0);
        proj_view(cam, vb, &x1, &y1);
        if (y1 <= 0 || y0 >= MS_R3D_H) continue;
        const int ytop = y0 < 0 ? 0 : y0;
        r->wtop[x] = (uint16_t)ytop;
        const int ybot = y1 > MS_R3D_H - 1 ? MS_R3D_H - 1 : y1;
        if (ybot < ytop) continue;
        const int hpx = y1 - y0;
        const int u = (int)(((hit[x].side ? hit[x].hitx : hit[x].hitz) >> 16) & (MS_R3D_TEXDIM - 1));
        const unsigned a = (unsigned)(ms_cull_fog(&cu, hit[x].depth) >> 3);
        const ms_fix vstep = hpx > 0 ? (ms_fix)(((int64_t)(MS_R3D_TEXDIM - 1) << 16) / hpx)
                                    : (ms_fix)MS_FIX_ONE;
        ms_fix vv = hpx > 0 ? (ms_fix)(((int64_t)(ytop - y0) * vstep)) : 0;
        const uint8_t id = hit[x].tex;
        const uint16_t *pp = pbase(w, id);
        for (int y = ytop; y <= ybot; y++) {
            const int v = (int)(vv >> 16);
            fb[(size_t)y * MS_R3D_W + x] = fogmix(texel(w, pp, id, u, v), frow[x], a);
            vv += vstep;
        }
        r->depth[x] = hit[x].depth;
        r->st.cols++;
        r->st.fill += (uint32_t)(ybot - ytop + 1);
    }

    /* Billboards, farthest first.
     *
     * The per-column test below is exact about walls and knows nothing about
     * other billboards, so two figures standing near each other resolved by
     * whichever came later in the caller's array. Two actors of the same size
     * passing each other therefore swapped which one was in front as the camera
     * went round them -- a sprite visibly flickering through its neighbour, with
     * no single frame looking wrong.
     *
     * Painting far to near fixes it at the source and needs no per-pixel depth
     * for billboards at all: a sprite texel is either opaque or index 0, so a
     * nearer figure overwriting a farther one is exactly the right answer, and a
     * hole in the nearer one still shows the farther one through it.
     *
     * One sort key per sprite is an approximation -- its own columns are at
     * different depths -- but it can only be wrong between two figures that
     * overlap in screen space at almost the same depth, where "almost" is a
     * pixel. Insertion sort of at most 64 entries, no allocation.
     *
     * MS_R3D_LIST_ORDER exists so the occlusion test can hold the old order
     * still and prove the test would have caught it; it is never a shipping
     * configuration. */
    uint8_t ord[64];
    int n_ord = 0;
    for (int i = 0; i < n_spr && i < 64; i++) {
        if (!spr_ok[i]) continue;
        if (sx_view[i][2] <= SPR_NEAR || sx_view[i][2] > cu.far) continue;
        int j = n_ord++;
#ifndef MS_R3D_LIST_ORDER
        while (j > 0 && sx_view[ord[j - 1]][2] < sx_view[i][2]) {
            ord[j] = ord[j - 1];
            j--;
        }
#endif
        ord[j] = (uint8_t)i;
    }
    /* Segment walls go after the grid walls and before the billboards: they
     * compare against the depth the grid wrote, and the figures must be allowed
     * to test against them. */
    track_strips(r, cam, &cu, fb, frow);
    seg_walls(r, cam, &cu, fb, frow);

    /* ---- contact shadows (PLAT-077) ---------------------------------------
     * A darkened ellipse on the ground under every billboard that asked for
     * one, painted after the ground and the walls and before the figures: the
     * ground is there to land on, the figure is not there to be darkened by its
     * own shadow, and the same far-to-near order the billboards use makes a
     * nearer shadow lie over a farther one. A wall in front of the shadow stops
     * it per column, the same test the billboards use. The cost is the ellipse's
     * bounding box, not the screen. */
    for (int k = 0; k < n_ord; k++) {
        const int i = ord[k];
        const unsigned sstr = spr[i].shadow;
        if (!sstr) continue;
        const ms_fix ssize = spr[i].size ? spr[i].size : MS_FIX(16);
        const ms_fix sr = (ms_fix)(((int64_t)ssize * 24) >> 6);   /* 0.375 x size */
        ms_fix gp[3] = { spr[i].x, spr[i].y - (ssize >> 1), spr[i].z };
        ms_fix gv[3];
        ms_cam_view(cam, gp, gv);
        if (gv[2] <= SPR_NEAR || gv[2] > cu.far) continue;
        int gx0 = 0, gy0 = 0;
        proj_view(cam, gv, &gx0, &gy0);
        const ms_fix rpx = ms_fix_div(ms_fix_mul(sr, cam->proj), gv[2]);
        const int rx = (int)((rpx + 32768) >> 16);
        if (rx <= 0) continue;
        /* How tall the disc is on screen: its near rim is one radius of ground
         * closer to the eye than its centre, so project that point and take the
         * difference. A constant squash would unroll the ellipse as the eye
         * drops onto it. */
        const ms_fix dxh = cam->x - gp[0], dzh = cam->z - gp[2];
        const int64_t dl = dir_len(dxh, dzh);
        int ry = 1;
        if (dl > 0) {
            ms_fix np[3] = { gp[0] + ms_fix_mul(ms_fix_div(dxh, (ms_fix)dl), sr), gp[1],
                             gp[2] + ms_fix_mul(ms_fix_div(dzh, (ms_fix)dl), sr) };
            ms_fix nv[3];
            ms_cam_view(cam, np, nv);
            int nx = 0, ny = 0;
            proj_view(cam, nv, &nx, &ny);
            ry = gy0 - ny;
            if (ry < 1) ry = 1;
        }
        const unsigned sfog = (unsigned)(ms_cull_fog(&cu, gv[2]) >> 3);
        const unsigned st = (sstr * (32 - (sfog > 32 ? 32 : sfog))) >> 5;
        if (!st) continue;
        const int x0 = gx0 - rx < 0 ? 0 : gx0 - rx;
        const int x1 = gx0 + rx > MS_R3D_W - 1 ? MS_R3D_W - 1 : gx0 + rx;
        const int y0 = gy0 - ry < 0 ? 0 : gy0 - ry;
        const int y1 = gy0 + ry > MS_R3D_H - 1 ? MS_R3D_H - 1 : gy0 + ry;
        const int64_t rx2 = (int64_t)rx * rx, ry2 = (int64_t)ry * ry;
        const int64_t lim = rx2 * ry2;            /* q = num / lim, inside = q<1 */
        for (int y = y0; y <= y1; y++) {
            const int64_t dy = y - gy0;
            const int64_t rowq = dy * dy * rx2;
            for (int x = x0; x <= x1; x++) {
                const int64_t dx = x - gx0;
                const int64_t num = dx * dx * ry2 + rowq;
                if (num >= lim) continue;
                if (r->depth[x] < gv[2]) continue;   /* a wall stands in front */
                const unsigned a = (st * (unsigned)(((lim - num) << 5) / lim)) >> 5;
                if (!a) continue;
                const size_t o = (size_t)y * MS_R3D_W + x;
                fb[o] = shade(fb[o], a);
                r->st.fill++;
            }
        }
    }

    for (int k = 0; k < n_ord; k++) {
        const int i = ord[k];
        const ms_fix size = spr[i].size ? spr[i].size : MS_FIX(16);
        const ms_fix wpx = ms_fix_div(ms_fix_mul(size, cam->proj), sx_view[i][2]);
        int cx0 = 0, cy0 = 0;
        proj_view(cam, sx_view[i], &cx0, &cy0);
        const int half = (int)((wpx + 32768) >> 16) / 2;
        if (half <= 0) continue;
        const unsigned af = (unsigned)(ms_cull_fog(&cu, sx_view[i][2]) >> 3);
        const unsigned ao = spr_op[i];
        const int x0 = cx0 - half < 0 ? 0 : cx0 - half;
        const int x1 = cx0 + half >= MS_R3D_W ? MS_R3D_W - 1 : cx0 + half;
        const int y0 = cy0 - half < 0 ? 0 : cy0 - half;
        const int y1 = cy0 + half >= MS_R3D_H ? MS_R3D_H - 1 : cy0 + half;
        if (x1 < x0 || y1 < y0) continue;
        const ms_fix step = (ms_fix)(((int64_t)(MS_R3D_TEXDIM - 1) << 16) / (half * 2 + 1));
        const uint16_t *sp = pbase(w, spr[i].tex);
        for (int x = x0; x <= x1; x++) {
            /* A wall in front of this billboard hides it from the wall's own top
             * edge DOWN, not the whole column. Clipping the column was the old
             * behaviour and it threw away the fronds above a waist-high barrier --
             * a palm standing behind the rail lost its crown to a wall it was
             * taller than. Column depth answers "is a wall in front"; row answers
             * "from where down does it hide". */
            const int walled = r->depth[x] < sx_view[i][2];
            const int wtop = r->wtop[x];
            const int u = (int)(((ms_fix)(x - (cx0 - half)) * step) >> 16);
            ms_fix vv = (ms_fix)((ms_fix)(y0 - (cy0 - half)) * step);
            for (int y = y0; y <= y1; y++) {
                if (walled && y >= wtop) { r->st.occluded++; vv += step; continue; }
                r->st.sprite_px++;
                const uint16_t t = texel(w, sp, spr[i].tex, u, (int)(vv >> 16));
                if (t != 0) {
                    const size_t o = (size_t)y * MS_R3D_W + x;
                    fb[o] = over(fogmix(t, frow[x], af), fb[o], ao);
                }
                vv += step;
            }
        }
        r->st.fill += (uint32_t)(x1 - x0 + 1) * (uint32_t)(y1 - y0 + 1);
    }
}
