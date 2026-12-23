/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_occ.h: one occlusion query, three shapes of world (PLAT-026/030).
 *
 * The same question is asked by four things that should never be allowed to
 * disagree about the answer:
 *
 *   a husk deciding whether it can see the player      (UB-004)
 *   a third-person camera deciding how far it may sit  (PLAT-009/030)
 *   the host deciding whether a client may be told
 *   where another player is                            (anti-position-leak)
 *   a renderer deciding a column of world is hidden     (PLAT-007)
 *
 * So there is one raycast, and each of those is a thin wrapper over it. If the
 * husk and the host disagreed about what blocks sight, a player could be shot
 * by something that "couldn't see" them, and a cheat could subtract the two
 * behaviours to learn through a wall. One function is the only way to make
 * that impossible rather than unlikely.
 *
 * Arithmetic is integer end to end: int32 world pixels in, int64 in every
 * intermediate, 16.16 fixed point for the parameter along the segment. No
 * floating point, no libm, no platform-dependent rounding. A host and a client
 * on different CPUs classify the same wall the same way, which for the network
 * filter is not a nicety — it is the whole point.
 *
 * Boundary rules, stated once because everything inherits them:
 *   - the query is CLOSED: a segment that grazes a surface is blocked. Erring
 *     toward "something is in the way" costs a camera a few pixels and never
 *     leaks a position.
 *   - a blocker exactly AT the far endpoint (t == 1.0) does not block. A body
 *     standing on a floor is not occluded by the floor it stands on.
 *   - the cell you are standing in is not an occluder, and neither is the cell
 *     you are looking at. A camera inside a wall's own cell must not pull in to
 *     zero, and a target inside geometry is a physics bug, not a sight rule.
 *   - a world with no occluders sees everything. That is the correct answer for
 *     the arcade carts, which have no room.
 */
#ifndef MOSAIC_MS_OCC_H
#define MOSAIC_MS_OCC_H
#include <stdint.h>

#define MS_OCC_MAX_RECTS 32
#define MS_OCC_MAX_POLY  8

/* Axis-aligned box. x0 <= x1 and y0 <= y1; the builder does not sort, so a
 * caller that assembles one from a sprite's corners normalises first. */
typedef struct { int32_t x0, y0, x1, y1; } ms_occ_rect_t;

/* A convex polygon, up to eight vertices, either winding. Anything concave
 * gets the convex hull's answer, which is not the same shape — the source
 * geometry has to be convex for this test to mean anything, and 3D world cells
 * are convex by construction. */
typedef struct {
    uint8_t n;
    int32_t x[MS_OCC_MAX_POLY], y[MS_OCC_MAX_POLY];
} ms_occ_poly_t;

/* A tile grid, one byte per cell. `blocks` is a bitmask over cell VALUES: bit N
 * set means a cell whose byte is N stops sight. The platformer passes
 * ~(SOLID | SLOPE_R | SLOPE_L) and nothing else, so a husk can see over a
 * one-way platform at chest height, which is what a one-way platform is for. */
typedef struct {
    const uint8_t *cells;
    int w, h, cell_px;
    uint32_t blocks;
} ms_occ_grid_t;

enum { MS_OCC_NONE = 0, MS_OCC_GRID = 1, MS_OCC_RECTS = 2, MS_OCC_POLY = 3 };

typedef struct {
    int kind;
    union {
        ms_occ_grid_t grid;
        struct { const ms_occ_rect_t *r; int n; } rects;
        ms_occ_poly_t poly;
    } u;
} ms_occ_world_t;

/* What was hit. `t` is 16.16 of the segment: 0 at the origin, 65536 at the far
 * end. `nx`/`ny` are an axis normal in {-1,0,1} pointing back toward the
 * origin, for sliding and for knowing which face of a cell was met. */
typedef struct {
    int32_t  x, y;
    uint16_t t;
    int8_t   nx, ny;
    uint8_t  kind;
} ms_occ_hit_t;

void ms_occ_none(ms_occ_world_t *w);
void ms_occ_grid_world(ms_occ_world_t *w, const uint8_t *cells, int w_cells,
                       int h_cells, int cell_px, uint32_t blocks);
void ms_occ_rect_world(ms_occ_world_t *w, const ms_occ_rect_t *r, int n);
void ms_occ_poly_world(ms_occ_world_t *w, const int32_t *x, const int32_t *y, int n);

/* The question the callers actually ask: is the straight line from A to B
 * clear? 1 = clear, 0 = something is in the way. */
int ms_occ_clear(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                 int32_t bx, int32_t by);

/* ---- work counters ------------------------------------------------------- *
 * The raycast is a DDA walk, so its cost is the number of cells it crosses, and
 * only the walk itself knows that number. Counters here let `mosaic budget`
 * charge sight honestly instead of pretending an actor's eyes are free. The
 * renderer will want the same number when it starts using this query per column
 * (PLAT-007).
 *
 * Observational only, and one query is live at a time in every caller. */
typedef struct { uint64_t rays, cells; } ms_occ_stat_t;
void ms_occ_stat_reset(void);
ms_occ_stat_t ms_occ_stat_get(void);

/* The same ray, reporting the nearest blocker. 0 = clear (hit untouched),
 * 1 = blocked. This is the form the camera needs, because "blocked" is not
 * enough — it has to know how far it may sit. */
int ms_occ_ray(const ms_occ_world_t *w, int32_t ax, int32_t ay,
               int32_t bx, int32_t by, ms_occ_hit_t *hit);

/* Vision cone: in range, inside the half-angle, and clear. `dx,dy` is the
 * facing vector and need not be normalised. The half-angle has 1-degree
 * resolution and is clamped to 0..90; a cone wider than 180 degrees is not a
 * cone, it is a room. A target exactly on the edge may fall either way, and
 * falls the same way on every machine. */
int ms_occ_cone(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                int32_t dx, int32_t dy, int32_t range, int half_deg,
                int32_t bx, int32_t by);

/* Is any part of a sprite's box visible from A? A box is visible if its centre
 * or any corner is: a shoulder poking out from behind a pillar is visible, which
 * is what a player expects and what a cheat cannot use. */
int ms_occ_box_visible(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                       const ms_occ_rect_t *box);

/* Third-person camera placement (PLAT-009/030). `*px,*py` is the camera the
 * game would like; it is moved toward A until a disc of `radius` fits without
 * touching geometry. Exact for grid and rect worlds; a polygon world gets the
 * un-inflated pull-in, because offsetting an arbitrary convex polygon inward is
 * a different (and unnecessary) piece of geometry. */
void ms_occ_pull_in(const ms_occ_world_t *w, int32_t ax, int32_t ay,
                    int32_t *px, int32_t *py, int32_t radius);

#endif
