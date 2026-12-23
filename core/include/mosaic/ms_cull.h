/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_cull.h: draw distance as a derived quantity.
 *
 * THE IDEA, in one paragraph. A draw distance in units of length is a number the
 * artist guesses, and it is wrong in both directions: too short and the world is
 * a fog bank with four walls in it, too long and the frame is spent on things
 * nobody can see. What a frame can actually afford is *things* — columns and
 * billboards — so the budget is counted in them, and the distance is whatever
 * the last affordable thing turned out to be. The far plane is therefore an
 * OUTPUT of this module, never an input.
 *
 * And because it is an output, fog can be defined from it instead of tuned
 * beside it. `ms_cull_fog` returns full opacity exactly at the far plane, so a
 * thing crossing the cut is already invisible when it crosses: the cut cannot
 * pop. The usual pop is not caused by the metric, it is caused by having two
 * independent knobs (where you stop drawing, where fog goes opaque) that are
 * tuned by different people for different reasons. Here there is one knob.
 *
 * The one rule that makes it airtight: **the backdrop is the fog colour.** If
 * nothing is drawn past the far plane and the buffer was cleared to the fog
 * colour, "culled" and "fogged out" are the same pixels, so there is nothing to
 * see at the boundary at all -- not even a hole where geometry should be.
 *
 * Cost is in pixels written, not items, because a full-height wall column and a
 * 4-pixel billboard are not the same object to a rasteriser. Both caps apply:
 * an item cap (the "max things drawn" the design asks for) and a fill cap (what
 * the frame can pay for). Whichever runs out first sets the far plane.
 *
 * One thing the caller owes this module: do not offer what cannot be seen. A
 * billboard behind a pillar writes no pixel, so offering it spends budget on
 * nothing and drags the far plane out to a depth nothing can look at. Visibility
 * is the renderer's business -- only it has the wall depths -- but the count is
 * only worth trusting because it does that filtering first.
 */
#ifndef MOSAIC_MS_CULL_H
#define MOSAIC_MS_CULL_H
#include "mosaic/ms_types.h"

/* 96 objects per frame is not a compromise, it is about where a 320x240 frame
 * stops being able to tell them apart: at 96 items the average item covers 800
 * px, which is a 28x28 blob. A fourfold overdraw budget covers the rest. */
#define MS_CULL_MAX   96
#define MS_CULL_STEP  8      /* far plane quantization, px (one cell)        */
#define MS_CULL_FADE  52     /* fog starts at 52/64 of the far plane         */

enum { MS_CULL_WALL = 0, MS_CULL_SPRITE = 1 };

/* What the caller knows about one candidate before it is drawn. Depths are
 * forward distance (view-space z), because that is what sorts and what depth is. */
typedef struct {
    ms_fix   depth;       /* the nearest depth it contributes a pixel at  */
    ms_fix   reach;       /* the deepest depth it contributes one at      */
    int16_t  x, w;        /* screen span, px                              */
    int16_t  y, h;        /* the vertical extent that will actually be drawn */
    uint8_t  kind, id;    /* kind is MS_CULL_*, id is the caller's         */
} ms_cand_t;

typedef struct {
    uint16_t max_items;   /* how many things a frame may show             */
    uint32_t max_px;      /* and how many pixels it may write             */
    uint8_t  fade;        /* 0 = no fog, 64 = fog from the eye outward    */
} ms_cull_cfg_t;

typedef struct {
    ms_cull_cfg_t cfg;
    ms_cand_t     c[MS_CULL_MAX];   /* nearest-first, bounded             */
    uint16_t      n;
    uint32_t      overflow;         /* candidates that lost to the nearest-first rule */
} ms_cull_t;

typedef struct {
    uint16_t n;           /* objects to draw: the prefix of the list      */
    ms_fix   far;         /* emitted draw distance, quantized down        */
    ms_fix   fade_from;   /* depth where fog starts                       */
    uint32_t px;          /* fill spent                                   */
    uint32_t overflow;    /* passed through for the counter               */
    uint16_t rejected;    /* candidates that existed but were not drawn   */
    uint8_t  limited;     /* 0 = the world ran out, 1 = items, 2 = fill   */
} ms_cull_res_t;

void ms_cull_begin(ms_cull_t *c, const ms_cull_cfg_t *cfg);

/* Offer one candidate. Returns 1 when it was kept in the bounded list, 0 when it
 * was farther than everything already held (the common case in a scene walked
 * near-to-far, which is why this is cheap). Candidates behind the near plane must
 * not be offered: a negative depth would sort first and eat the budget. */
int  ms_cull_add(ms_cull_t *c, ms_fix depth, int x, int y, int w, int h,
                 int kind, int id);

/* Offer something that spans a range of depths -- a wall face receding from 8 px
 * away to the end of the corridor is one object, not a column at a time. It is
 * ORDERED by `depth` (a near wall must never lose its budget to a far one) and
 * ACCOUNTED to `reach` (the far plane has to cover the deepest pixel an accepted
 * object writes, or the budget buys a wall and the fog cuts the far half of it:
 * that cut is the seam this exists to remove). `reach < depth` is clamped. */
int  ms_cull_add_span(ms_cull_t *c, ms_fix depth, ms_fix reach, int x, int y,
                      int w, int h, int kind, int id);

/* Decide. The result's `n` is the prefix of the list to draw, in order. */
ms_cull_res_t ms_cull_end(ms_cull_t *c);

const ms_cand_t *ms_cull_at(const ms_cull_t *c, uint16_t i);

/* Fog alpha 0..255 for a depth, from the emitted far plane: 0 at `fade_from`,
 * 255 at `far` and beyond. This is the only fog function in the engine, so the
 * renderer cannot drift away from the cull and reintroduce a pop. */
unsigned ms_cull_fog(const ms_cull_res_t *r, ms_fix depth);

/* The fill budget in pixels a scene of `items` things would take if each were
 * `avg_px` -- a helper for tools that want to derive max_px from a frame budget
 * instead of picking a number. */
uint32_t ms_cull_budget_px(uint16_t items, uint32_t avg_px);

#endif
