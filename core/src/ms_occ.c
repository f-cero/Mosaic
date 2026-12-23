/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_occ.c: the one occlusion query (PLAT-026/030). See ms_occ.h for
 * the contract; this file is the arithmetic that implements it.
 *
 * Everything is int32 world pixels in, int64 intermediate, 16.16 along the
 * segment. The three tests are:
 *
 *   grid   a DDA walk from cell to cell (Amanatides-Woo), so a wall one cell
 *          thick cannot be stepped over however thin the ray is
 *   rect   Liang-Barsky clip of the segment against four half-planes
 *   poly   the same clip against every edge of a convex polygon
 *
 * None of the three divides by a length, so none of them needs a square root
 * in its inner loop; the two places a length is genuinely required (an angle,
 * and a step in pixels) get an integer square root and nothing else.
 */
#include "mosaic/ms_occ.h"
#include <string.h>

/* Work counters (see ms_occ.h): cells crossed, rays cast. */
static ms_occ_stat_t s_stat;
void ms_occ_stat_reset(void) { s_stat.rays = s_stat.cells = 0; }
ms_occ_stat_t ms_occ_stat_get(void) { return s_stat; }

#define T_ONE 65536

static int64_t idiv_floor(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) q--;
    return q;
}

static uint32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, bit = 1ull << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

/* cos(degrees) * 4096, 0..90. Baked rather than computed, because a libm call
 * is the one thing in this file that could differ between a host and a client,
 * and the whole point is that they agree. */
static const int16_t k_cos[91] = {
     4096,  4095,  4094,  4090,  4086,  4080,  4074,  4065,  4056,  4046,
     4034,  4021,  4006,  3991,  3974,  3956,  3937,  3917,  3896,  3873,
     3849,  3824,  3798,  3770,  3742,  3712,  3681,  3650,  3617,  3582,
     3547,  3511,  3474,  3435,  3396,  3355,  3314,  3271,  3228,  3183,
     3138,  3091,  3044,  2996,  2946,  2896,  2845,  2793,  2741,  2687,
     2633,  2578,  2522,  2465,  2408,  2349,  2290,  2231,  2171,  2110,
     2048,  1986,  1923,  1860,  1796,  1731,  1666,  1600,  1534,  1468,
     1401,  1334,  1266,  1198,  1129,  1060,   991,   921,   852,   782,
      711,   641,   570,   499,   428,   357,   286,   214,   143,    71,
        0,
};

/* ---- builders ------------------------------------------------------------ */

void ms_occ_none(ms_occ_world_t *w) { if (w) memset(w, 0, sizeof *w); }

void ms_occ_grid_world(ms_occ_world_t *w, const uint8_t *cells, int w_cells,
                       int h_cells, int cell_px, uint32_t blocks)
{
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->kind = MS_OCC_GRID;
    w->u.grid.cells = cells;
    w->u.grid.w = w_cells;
    w->u.grid.h = h_cells;
    w->u.grid.cell_px = cell_px;
    w->u.grid.blocks = blocks;
}

void ms_occ_rect_world(ms_occ_world_t *w, const ms_occ_rect_t *r, int n)
{
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->kind = r && n > 0 ? MS_OCC_RECTS : MS_OCC_NONE;
    w->u.rects.r = r;
    w->u.rects.n = n > 0 ? (n > MS_OCC_MAX_RECTS ? MS_OCC_MAX_RECTS : n) : 0;
}

void ms_occ_poly_world(ms_occ_world_t *w, const int32_t *x, const int32_t *y, int n)
{
    if (!w) return;
    memset(w, 0, sizeof *w);
    if (!x || !y || n < 3) return;
    if (n > MS_OCC_MAX_POLY) n = MS_OCC_MAX_POLY;
    w->kind = MS_OCC_POLY;
    w->u.poly.n = (uint8_t)n;
    for (int i = 0; i < n; i++) { w->u.poly.x[i] = x[i]; w->u.poly.y[i] = y[i]; }
}

/* ---- grid ---------------------------------------------------------------- */

/* Outside the grid is a wall: you cannot see past the edge of the world, and a
 * camera has no business there either. An unknown cell VALUE is not a wall —
 * the mask is the entire contract, so a new decorative cell kind added later
 * does not silently start blocking sight. */
static int grid_blocks(const ms_occ_grid_t *g, int64_t cx, int64_t cy)
{
    s_stat.cells++;
    if (!g || !g->cells || cx < 0 || cy < 0 || cx >= g->w || cy >= g->h) return 1;
    const unsigned k = g->cells[(size_t)cy * (size_t)g->w + (size_t)cx];
    return k < 32u && ((g->blocks >> k) & 1u);
}

static void hit_fill(ms_occ_hit_t *h, int64_t t, int32_t ax, int32_t ay,
                     int64_t dx, int64_t dy, int8_t nx, int8_t ny, uint8_t kind)
{
    if (!h) return;
    h->t = (uint16_t)t;
    h->x = ax + (int32_t)((dx * t + T_ONE / 2) >> 16);
    h->y = ay + (int32_t)((dy * t + T_ONE / 2) >> 16);
    h->nx = nx; h->ny = ny;
    h->kind = kind;
}

/* When the ray crosses the next cell boundary on one axis, as 16.16 of the
 * whole segment. Recomputed at every step rather than accumulated: an
 * accumulator loses up to one unit per cell crossed, and after forty cells that
 * is a visible half-pixel of drift in a hit point. */
static int64_t axis_t(int64_t c, int s, int64_t cell, int32_t a, int64_t d)
{
    if (!d) return INT64_MAX / 4;
    return (((s > 0 ? (c + 1) * cell : c * cell) - a) * T_ONE) / d;
}

static int ray_grid(const ms_occ_grid_t *g, int32_t ax, int32_t ay,
                    int32_t bx, int32_t by, ms_occ_hit_t *hit)
{
    s_stat.rays++;
    if (!g || !g->cells || g->cell_px <= 0 || g->w <= 0 || g->h <= 0) return 0;

    const int64_t cell = g->cell_px;
    const int64_t dx = (int64_t)bx - ax, dy = (int64_t)by - ay;
    int64_t cx = idiv_floor(ax, cell), cy = idiv_floor(ay, cell);
    const int64_t ex = idiv_floor(bx, cell), ey = idiv_floor(by, cell);
    if (cx == ex && cy == ey) return 0;          /* same cell: nothing between */

    const int sx = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
    const int sy = dy > 0 ? 1 : (dy < 0 ? -1 : 0);

    int64_t tmx = axis_t(cx, sx, cell, ax, dx);
    int64_t tmy = axis_t(cy, sy, cell, ay, dy);

    int64_t steps = (ex > cx ? ex - cx : cx - ex) + (ey > cy ? ey - cy : cy - ey) + 2;
    for (int64_t i = 0; i < steps; i++) {
        int64_t t;
        int8_t nx = 0, ny = 0;
        if (tmx < tmy) { t = tmx; cx += sx; tmx = axis_t(cx, sx, cell, ax, dx); nx = (int8_t)-sx; }
        else if (tmy < tmx) { t = tmy; cy += sy; tmy = axis_t(cy, sy, cell, ay, dy); ny = (int8_t)-sy; }
        else {
            /* Exactly through a corner: step diagonally and test neither of the
             * two cells the line only touches at a point. Documented in the
             * header; the alternative makes a diagonal wall jitter a camera. */
            t = tmx; cx += sx; cy += sy;
            tmx = axis_t(cx, sx, cell, ax, dx); tmy = axis_t(cy, sy, cell, ay, dy);
            nx = (int8_t)-sx; ny = (int8_t)-sy;
        }
        if (t >= T_ONE) break;                    /* blocked only at the end: clear */
        if (cx == ex && cy == ey) break;          /* the target cell is not a wall */
        if (grid_blocks(g, cx, cy)) {
            hit_fill(hit, t, ax, ay, dx, dy, nx, ny, 1);
            return 1;
        }
    }
    return 0;
}

/* ---- rect ---------------------------------------------------------------- */

static int ray_rect(const ms_occ_rect_t *r, int32_t ax, int32_t ay,
                    int32_t bx, int32_t by, ms_occ_hit_t *hit)
{
    const int64_t dx = (int64_t)bx - ax, dy = (int64_t)by - ay;
    int64_t t0 = 0, t1 = T_ONE;
    int8_t nx = 0, ny = 0;

    if (dx == 0) {
        if (ax < r->x0 || ax > r->x1) return 0;
    } else {
        int64_t ta = ((int64_t)r->x0 - ax) * T_ONE / dx;
        int64_t tb = ((int64_t)r->x1 - ax) * T_ONE / dx;
        if (ta > tb) { const int64_t s = ta; ta = tb; tb = s; }
        if (ta > t0) { t0 = ta; nx = dx > 0 ? -1 : 1; ny = 0; }
        if (tb < t1) t1 = tb;
    }
    if (dy == 0) {
        if (ay < r->y0 || ay > r->y1) return 0;
    } else {
        int64_t ta = ((int64_t)r->y0 - ay) * T_ONE / dy;
        int64_t tb = ((int64_t)r->y1 - ay) * T_ONE / dy;
        if (ta > tb) { const int64_t s = ta; ta = tb; tb = s; }
        if (ta > t0) { t0 = ta; nx = 0; ny = dy > 0 ? -1 : 1; }
        if (tb < t1) t1 = tb;
    }

    if (t0 > t1) return 0;        /* misses the box */
    if (t1 < 0) return 0;         /* entirely behind the origin */
    if (t0 >= T_ONE) return 0;    /* meets it only at the far end */
    if (t0 < 0) t0 = 0;
    hit_fill(hit, t0, ax, ay, dx, dy, nx, ny, 2);
    return 1;
}

/* ---- convex polygon ------------------------------------------------------ */

static int ray_poly(const ms_occ_poly_t *p, int32_t ax, int32_t ay,
                    int32_t bx, int32_t by, ms_occ_hit_t *hit)
{
    if (!p || p->n < 3) return 0;
    int64_t area2 = 0;
    for (int i = 0; i < p->n; i++) {
        const int j = (i + 1) % p->n;
        area2 += (int64_t)p->x[i] * p->y[j] - (int64_t)p->x[j] * p->y[i];
    }
    if (area2 == 0) return 0;                    /* degenerate: no inside */
    const int64_t s = area2 > 0 ? 1 : -1;

    const int64_t dx = (int64_t)bx - ax, dy = (int64_t)by - ay;
    int64_t t0 = 0, t1 = T_ONE;
    int8_t nx = 0, ny = 0;

    for (int i = 0; i < p->n; i++) {
        const int j = (i + 1) % p->n;
        const int64_t ex = (int64_t)p->x[j] - p->x[i];
        const int64_t ey = (int64_t)p->y[j] - p->y[i];
        const int64_t f0 = s * (ex * ((int64_t)ay - p->y[i]) - ey * ((int64_t)ax - p->x[i]));
        const int64_t f1 = s * (ex * ((int64_t)by - p->y[i]) - ey * ((int64_t)bx - p->x[i]));
        if (f0 < 0 && f1 < 0) return 0;          /* wholly outside this edge */
        if (f0 >= 0 && f1 >= 0) continue;        /* wholly inside it */
        const int64_t tc = (f0 * T_ONE) / (f0 - f1);
        if (f0 < 0) {
            if (tc > t0) {
                t0 = tc;
                const int64_t ox = s * ey, oy = -(s * ex);   /* outward normal */
                nx = (int8_t)(ox > 0 ? 1 : (ox < 0 ? -1 : 0));
                ny = (int8_t)(oy > 0 ? 1 : (oy < 0 ? -1 : 0));
            }
        } else if (tc < t1) t1 = tc;
        if (t0 > t1) return 0;
    }

    if (t1 < 0) return 0;
    if (t0 >= T_ONE) return 0;
    if (t0 < 0) t0 = 0;
    hit_fill(hit, t0, ax, ay, dx, dy, nx, ny, 3);
    return 1;
}

/* ---- the query ----------------------------------------------------------- */

int ms_occ_ray(const ms_occ_world_t *w, int32_t ax, int32_t ay,
               int32_t bx, int32_t by, ms_occ_hit_t *hit)
{
    if (!w) return 0;
    switch (w->kind) {
    case MS_OCC_GRID: return ray_grid(&w->u.grid, ax, ay, bx, by, hit);
    case MS_OCC_RECTS: {
        ms_occ_hit_t best;
        int found = 0;
        for (int i = 0; i < w->u.rects.n; i++) {
            ms_occ_hit_t h;
            if (ray_rect(&w->u.rects.r[i], ax, ay, bx, by, &h) &&
                (!found || h.t < best.t)) { best = h; found = 1; }
        }
        if (found && hit) *hit = best;
        return found;
    }
    case MS_OCC_POLY: return ray_poly(&w->u.poly, ax, ay, bx, by, hit);
    default: return 0;
    }
}

int ms_occ_clear(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                 int32_t bx, int32_t by)
{
    return !ms_occ_ray(w, ax, ay, bx, by, NULL);
}

int ms_occ_cone(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                int32_t dx, int32_t dy, int32_t range, int half_deg,
                int32_t bx, int32_t by)
{
    if (half_deg < 0) half_deg = 0;
    if (half_deg > 90) half_deg = 90;
    if (range < 0) range = 0;

    const int64_t vx = (int64_t)bx - ax, vy = (int64_t)by - ay;
    const int64_t d2 = (int64_t)dx * dx + (int64_t)dy * dy;
    const int64_t v2 = vx * vx + vy * vy;
    if (d2 == 0 || v2 == 0) return 0;                       /* no facing, or on the eye */
    if (v2 > (int64_t)range * range) return 0;

    if (half_deg < 90) {
        const uint32_t ld = isqrt64((uint64_t)d2), lv = isqrt64((uint64_t)v2);
        if (!ld || !lv) return 0;
        const int64_t ux = (int64_t)dx * 4096 / (int64_t)ld, uy = (int64_t)dy * 4096 / (int64_t)ld;
        const int64_t wx = vx * 4096 / (int64_t)lv, wy = vy * 4096 / (int64_t)lv;
        const int64_t cos_m = (ux * wx + uy * wy) >> 12;     /* 4096 == 1.0 */
        if (cos_m < k_cos[half_deg]) return 0;
    }
    return ms_occ_clear(w, ax, ay, bx, by);
}

int ms_occ_box_visible(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                       const ms_occ_rect_t *box)
{
    if (!box) return 0;
    if (ms_occ_clear(w, ax, ay, (box->x0 + box->x1) / 2, (box->y0 + box->y1) / 2)) return 1;
    if (ms_occ_clear(w, ax, ay, box->x0, box->y0)) return 1;
    if (ms_occ_clear(w, ax, ay, box->x1, box->y0)) return 1;
    if (ms_occ_clear(w, ax, ay, box->x0, box->y1)) return 1;
    if (ms_occ_clear(w, ax, ay, box->x1, box->y1)) return 1;
    return 0;
}

/* ---- camera pull-in ------------------------------------------------------ */

static int point_in_poly(const ms_occ_poly_t *p, int32_t px, int32_t py)
{
    if (!p || p->n < 3) return 0;
    int64_t area2 = 0;
    for (int i = 0; i < p->n; i++) {
        const int j = (i + 1) % p->n;
        area2 += (int64_t)p->x[i] * p->y[j] - (int64_t)p->x[j] * p->y[i];
    }
    if (area2 == 0) return 0;
    const int64_t s = area2 > 0 ? 1 : -1;
    for (int i = 0; i < p->n; i++) {
        const int j = (i + 1) % p->n;
        const int64_t ex = (int64_t)p->x[j] - p->x[i];
        const int64_t ey = (int64_t)p->y[j] - p->y[i];
        if (s * (ex * ((int64_t)py - p->y[i]) - ey * ((int64_t)px - p->x[i])) < 0) return 0;
    }
    return 1;
}

static int disc_blocked(const ms_occ_world_t *w, int32_t px, int32_t py, int32_t r)
{
    if (!w) return 0;
    const int64_t r2 = (int64_t)r * r;

    switch (w->kind) {
    case MS_OCC_RECTS:
        for (int i = 0; i < w->u.rects.n; i++) {
            const ms_occ_rect_t *q = &w->u.rects.r[i];
            const int64_t qx = px < q->x0 ? (int64_t)q->x0 - px : (px > q->x1 ? (int64_t)px - q->x1 : 0);
            const int64_t qy = py < q->y0 ? (int64_t)q->y0 - py : (py > q->y1 ? (int64_t)py - q->y1 : 0);
            if (qx * qx + qy * qy <= r2) return 1;
        }
        return 0;

    case MS_OCC_GRID: {
        const ms_occ_grid_t *g = &w->u.grid;
        if (!g->cells || g->cell_px <= 0) return 0;
        const int64_t cell = g->cell_px;
        const int64_t c0 = idiv_floor((int64_t)px - r, cell), c1 = idiv_floor((int64_t)px + r, cell);
        const int64_t d0 = idiv_floor((int64_t)py - r, cell), d1 = idiv_floor((int64_t)py + r, cell);
        for (int64_t cy = d0; cy <= d1; cy++) {
            for (int64_t cx = c0; cx <= c1; cx++) {
                if (!grid_blocks(g, cx, cy)) continue;
                const int64_t x0 = cx * cell, x1 = x0 + cell - 1;
                const int64_t y0 = cy * cell, y1 = y0 + cell - 1;
                const int64_t qx = px < x0 ? x0 - px : (px > x1 ? px - x1 : 0);
                const int64_t qy = py < y0 ? y0 - py : (py > y1 ? py - y1 : 0);
                if (qx * qx + qy * qy <= r2) return 1;
            }
        }
        return 0;
    }

    case MS_OCC_POLY:
        return point_in_poly(&w->u.poly, px, py);

    default:
        return 0;
    }
}

void ms_occ_pull_in(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                    int32_t *px, int32_t *py, int32_t radius)
{
    if (!w || !px || !py) return;
    if (radius < 0) radius = 0;
    const int32_t bx = *px, by = *py;
    const int64_t dx = (int64_t)bx - ax, dy = (int64_t)by - ay;
    const uint32_t len = isqrt64((uint64_t)(dx * dx + dy * dy));
    if (len == 0) return;
    if (ms_occ_clear(w, ax, ay, bx, by) && !disc_blocked(w, bx, by, radius)) return;

    ms_occ_hit_t h;
    int64_t t = ms_occ_ray(w, ax, ay, bx, by, &h) ? (int64_t)h.t : T_ONE;
    /* Back off from the blocker in half-radius steps until the disc fits. A
     * fixed step is a camera, not a solver: 2 px quantisation at worst, and a
     * branch-free shape that cannot oscillate between two answers. */
    const int32_t step_px = radius > 2 ? radius / 2 : 2;
    const int64_t step = ((int64_t)step_px * T_ONE) / (int64_t)len;
    if (step <= 0) return;

    for (int i = 0; i < 400 && t > 0; i++) {
        t -= step;
        if (t < 0) t = 0;
        const int32_t x = ax + (int32_t)((dx * t) >> 16);
        const int32_t y = ay + (int32_t)((dy * t) >> 16);
        if (!disc_blocked(w, x, y, radius)) { *px = x; *py = y; return; }
    }
    *px = ax; *py = ay;
}
