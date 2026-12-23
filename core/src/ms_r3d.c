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

static int iabs(int v) { return v < 0 ? -v : v; }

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
    static uint8_t  face_of[MS_R3D_W];
    ms_cull_t cull;
    ms_cull_begin(&cull, cfg ? &(ms_cull_cfg_t){ cfg->max_items, cfg->max_px, cfg->fade }
                             : &(ms_cull_cfg_t){ MS_CULL_MAX, 400000u, MS_CULL_FADE });
    const ms_fix walk = (cfg && cfg->max_dist) ? cfg->max_dist : FAR_GUARD;

    /* ---- pass 1: cast ---------------------------------------------------- */
    for (int x = 0; x < MS_R3D_W; x++) {
        hit[x].tex = 0; hit[x].depth = walk;
        const ms_fix tx = ms_fix_div((ms_fix)((x - cam->cx) << 16), cam->proj);
        const ms_fix rdx = cam->fwd[0] + ms_fix_mul(cam->right[0], tx);
        const ms_fix rdz = cam->fwd[2] + ms_fix_mul(cam->right[2], tx);
        if (rdx == 0 && rdz == 0) continue;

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
            const ms_fix perp_c = side == 0 ? sdx - ddx : sdz - ddz;    /* cells */
            const ms_fix perp = ms_fix_mul(perp_c, MS_FIX(CELL));       /* px    */
            if (perp > walk) break;
            /* the strike in cells: a whole-cell boundary on the face's axis, the
             * ray's own interpolation on the other */
            const ms_fix cx_c = ((ms_fix)mx << 16) +
                                (side == 0 ? (stx > 0 ? 0 : MS_FIX_ONE)
                                           : (fx - cellx) + ms_fix_mul(perp_c, rdx));
            const ms_fix cz_c = ((ms_fix)mz << 16) +
                                (side == 1 ? (stz > 0 ? 0 : MS_FIX_ONE)
                                           : (fz - cellz) + ms_fix_mul(perp_c, rdz));
            const ms_fix px = ms_fix_mul(cx_c, MS_FIX(CELL));
            const ms_fix pz = ms_fix_mul(cz_c, MS_FIX(CELL));
            hit[x].hitx = px; hit[x].hitz = pz;
            hit[x].perp = perp; hit[x].tex = id; hit[x].side = (uint8_t)side;
hit[x].tex = id; hit[x].side = (uint8_t)side;
            ms_fix p[3] = { px, 0, pz };
            ms_fix v[3];
            ms_cam_view(cam, p, v);
            hit[x].depth = v[2] > cam->near ? v[2] : cam->near;
            break;
        }
    }

    /* ---- pass 2: group columns into faces, and cull ----------------------- */
    uint16_t n_face = 0;
    for (int x = 0; x < MS_R3D_W; ) {
        const uint8_t id = hit[x].tex;
        if (!id) { face_of[x++] = 0xFF; continue; }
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
        ms_fix dmin = hit[x].depth;
        for (int i = x; i < e; i++) if (hit[i].depth < dmin) dmin = hit[i].depth;
        if (ms_cull_add(&cull, dmin, x, y0, e - x, hpx, MS_CULL_WALL, (int)(n_face & 0xFF))) {
            for (int i = x; i < e; i++) face_of[i] = (uint8_t)n_face;
            n_face++;
        } else {
            for (int i = x; i < e; i++) face_of[i] = 0xFF;
        }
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
        if (sx_view[i][2] <= cam->near) continue;
        const ms_fix size = spr[i].size ? spr[i].size : MS_FIX(16);
        const ms_fix wpx = ms_fix_div(ms_fix_mul(size, cam->proj), sx_view[i][2]);
        int cx0 = 0, cy0 = 0;
        proj_view(cam, sx_view[i], &cx0, &cy0);
        const int half = (int)((wpx + 32768) >> 16) / 2;
        if (half <= 0) continue;
        ms_cull_add(&cull, sx_view[i][2], cx0 - half, cy0 - half, half * 2, half * 2,
                    MS_CULL_SPRITE, (int)(0x80 | (i & 0x7F)));
    }

    const ms_cull_res_t cu = ms_cull_end(&cull);
    if (out) *out = cu;

    /* ---- pass 3: draw ---------------------------------------------------- */
    /* the floor and the ceiling first: they are the surface everything sits on,
     * and drawing them first lets a wall simply overwrite its columns */
    for (int y = 0; y < MS_R3D_H; y++) {
        const ms_fix sy16 = (ms_fix)(y << 16);
        ms_fix rl[3], rr[3];
        ms_cam_ray(cam, 0, sy16, rl);
        ms_cam_ray(cam, (ms_fix)((MS_R3D_W - 1) << 16), sy16, rr);
        const int down = rl[1] < 0;                 /* look at the floor, not the sky */
        const ms_fix plane = down ? 0 : w->wall_h;
        if (!down && rl[1] >= 0) continue;
        const ms_fix t0 = ms_fix_div(plane - cam->y, rl[1]);
        const ms_fix t1 = ms_fix_div(plane - cam->y, rr[1]);
        if (t0 <= 0 || t1 <= 0) continue;
        const ms_fix wx0 = cam->x + ms_fix_mul(rl[0], t0);
        const ms_fix wz0 = cam->z + ms_fix_mul(rl[2], t0);
        const ms_fix wx1 = cam->x + ms_fix_mul(rr[0], t1);
        const ms_fix wz1 = cam->z + ms_fix_mul(rr[2], t1);
        /* depth of the row's middle, for the cull's fog and for the plane cut */
        const ms_fix mxp = (wx0 + wx1) / 2, mzp = (wz0 + wz1) / 2;
        ms_fix mp[3] = { mxp, plane, mzp }, mv[3];
        ms_cam_view(cam, mp, mv);
        if (mv[2] > cu.far) continue;               /* fogged out entirely */
        const unsigned a = (unsigned)(ms_cull_fog(&cu, mv[2]) >> 3);
        const ms_fix dx = (wx1 - wx0) / MS_R3D_W, dz = (wz1 - wz0) / MS_R3D_W;
        const uint8_t id = down ? w->floor_id : w->ceil_id;
        const uint16_t *pp = pbase(w, id);
        ms_fix wx = wx0, wz = wz0;
        uint16_t *row = fb + (size_t)y * MS_R3D_W;
        for (int x = 0; x < MS_R3D_W; x++) {
            const int u = (int)(wx >> 16), v = (int)(wz >> 16);
            row[x] = fogmix(texel(w, pp, id, u, v), fog, a);
            wx += dx; wz += dz;
        }
        r->st.planes += MS_R3D_W;
        r->st.fill += MS_R3D_W;
    }

    /* walls */
    for (int x = 0; x < MS_R3D_W; x++) {
        const uint8_t f = face_of[x];
        r->depth[x] = (ms_fix)0x7FFFFFFF;
        if (f == 0xFF) continue;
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
            fb[(size_t)y * MS_R3D_W + x] = fogmix(texel(w, pp, id, u, v), fog, a);
            vv += vstep;
        }
        r->depth[x] = hit[x].depth;
        r->st.cols++;
        r->st.fill += (uint32_t)(ybot - ytop + 1);
    }

    /* billboards: per column, depth-tested against the wall in front of them */
    for (int i = 0; i < n_spr && i < 64; i++) {
        if (sx_view[i][2] <= cam->near || sx_view[i][2] > cu.far) continue;
        const ms_fix size = spr[i].size ? spr[i].size : MS_FIX(16);
        const ms_fix wpx = ms_fix_div(ms_fix_mul(size, cam->proj), sx_view[i][2]);
        int cx0 = 0, cy0 = 0;
        proj_view(cam, sx_view[i], &cx0, &cy0);
        const int half = (int)((wpx + 32768) >> 16) / 2;
        if (half <= 0) continue;
        const unsigned a = (unsigned)(ms_cull_fog(&cu, sx_view[i][2]) >> 3);
        const int x0 = cx0 - half < 0 ? 0 : cx0 - half;
        const int x1 = cx0 + half >= MS_R3D_W ? MS_R3D_W - 1 : cx0 + half;
        const int y0 = cy0 - half < 0 ? 0 : cy0 - half;
        const int y1 = cy0 + half >= MS_R3D_H ? MS_R3D_H - 1 : cy0 + half;
        if (x1 < x0 || y1 < y0) continue;
        const ms_fix step = (ms_fix)(((int64_t)(MS_R3D_TEXDIM - 1) << 16) / (half * 2 + 1));
        const uint16_t *sp = pbase(w, spr[i].tex);
        for (int x = x0; x <= x1; x++) {
            if (r->depth[x] < sx_view[i][2]) { r->st.occluded += (uint32_t)(y1 - y0 + 1); continue; }
            const int u = (int)(((ms_fix)(x - (cx0 - half)) * step) >> 16);
            ms_fix vv = (ms_fix)((ms_fix)(y0 - (cy0 - half)) * step);
            for (int y = y0; y <= y1; y++) {
                const uint16_t t = texel(w, sp, spr[i].tex, u, (int)(vv >> 16));
                if (t != 0) fb[(size_t)y * MS_R3D_W + x] = fogmix(t, fog, a);
                vv += step;
                r->st.sprite_px++;
            }
        }
        r->st.fill += (uint32_t)(x1 - x0 + 1) * (uint32_t)(y1 - y0 + 1);
    }
}
