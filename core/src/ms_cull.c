/* SPDX-License-Identifier: Apache-2.0 */
/* ms_cull.c — draw distance as a derived quantity (PLAT-055). See ms_cull.h. */
#include "mosaic/ms_cull.h"
#include <string.h>

void ms_cull_begin(ms_cull_t *c, const ms_cull_cfg_t *cfg)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    if (cfg) c->cfg = *cfg;
    if (c->cfg.max_items == 0 || c->cfg.max_items > MS_CULL_MAX)
        c->cfg.max_items = MS_CULL_MAX;
    if (c->cfg.fade > 64) c->cfg.fade = 64;
}

int ms_cull_add(ms_cull_t *c, ms_fix depth, int x, int y, int w, int h,
                int kind, int id)
{
    return ms_cull_add_span(c, depth, depth, x, y, w, h, kind, id);
}

int ms_cull_add_span(ms_cull_t *c, ms_fix depth, ms_fix reach, int x, int y,
                     int w, int h, int kind, int id)
{
    if (!c || depth <= 0 || w <= 0 || h <= 0) return 0;
    if (reach < depth) reach = depth;
    /* Full: the new candidate only matters if it is in front of the farthest
     * thing held, and then the farthest thing is what gets dropped. Without
     * this the list would either be unbounded or biased to whatever was added
     * first, and a budget over an unrepresentative sample is not a budget. */
    if (c->n >= MS_CULL_MAX) {
        if (depth >= c->c[MS_CULL_MAX - 1].depth) { c->overflow++; return 0; }
        c->n = MS_CULL_MAX - 1;
        c->overflow++;
    }
    /* Insertion into a sorted-by-depth array. A scene walked near to far is
     * already in order, so this breaks out on the first comparison; the worst
     * case is a scene walked far to near, which costs one shift per candidate
     * and is still cheaper than sorting 96 entries at the end. */
    int i = (int)c->n;
    while (i > 0 && c->c[i - 1].depth > depth) {
        c->c[i] = c->c[i - 1];
        i--;
    }
    ms_cand_t *d = &c->c[i];
    d->depth = depth;
    d->reach = reach;
    d->x = (int16_t)x; d->y = (int16_t)y;
    d->w = (int16_t)w; d->h = (int16_t)h;
    d->kind = (uint8_t)kind; d->id = (uint8_t)id;
    c->n++;
    return 1;
}

ms_cull_res_t ms_cull_end(ms_cull_t *c)
{
    ms_cull_res_t r;
    memset(&r, 0, sizeof(r));
    if (!c || c->n == 0) return r;
    r.overflow = c->overflow;

    /* Walk depth order, accumulate, stop at the first thing that does not fit.
     * Stopping (rather than skipping it) is the whole point: skipping would put
     * a hole at that depth with drawable things behind it, which is the one
     * artifact a fog-anchored cut is supposed to make impossible. */
    uint32_t px = 0;
    uint16_t i;
    ms_fix cut = 0;
    for (i = 0; i < c->n; i++) {
        const ms_cand_t *k = &c->c[i];
        const uint32_t cost = (uint32_t)k->w * (uint32_t)k->h;
        if (i >= c->cfg.max_items) { r.limited = 1; break; }
        if (px + cost > c->cfg.max_px) { r.limited = 2; break; }
        px += cost;
        /* The cut is the deepest pixel the accepted set writes, not the depth of
         * the last thing accepted. For a billboard those are the same number; for
         * a wall face they are not, and using the near one is what cut walls in
         * half and called the result fog. */
        if (k->reach > cut) cut = k->reach;
    }
    r.rejected = (uint16_t)(c->n - i + c->overflow);
    if (i == 0) return r;                 /* nothing fits at all */
    /* Quantize the far plane DOWN to a whole cell, because the fog ramp is
     * scaled from it: an unquantized far plane wobbles a few pixels per frame as
     * things cross the budget, and a ramp scaled by a wobbling denominator
     * shimmers. One cell of wobble is below what fog looks like.
     *
     * Downward, not to nearest: the emitted far plane must never be farther than
     * the last accepted item, or something would be drawn past the point where
     * fog is opaque and the invariant would be a lie.
     *
     * No hysteresis, deliberately. Hysteresis needs state; state makes the frame
     * depend on the frames before it, and `budget`, `run --script` and the tests
     * all promise a frame is a function of the frame. Quantization already bounds
     * the motion to one cell, which is the artifact hysteresis would have fixed. */
    const ms_fix step = MS_CULL_STEP * MS_FIX_ONE;
    ms_fix far = (cut / step) * step;
    if (far < step) far = step;

    /* The prefix that lies within the emitted far plane. An item between the
     * quantized far plane and the true cut is dropped: it is fogged out anyway,
     * and dropping it keeps "drawn" and "not fogged" the same set. */
    uint16_t n = 0;
    px = 0;
    for (uint16_t k = 0; k < i; k++) {
        if (c->c[k].depth > far) break;
        n++;
        px += (uint32_t)c->c[k].w * (uint32_t)c->c[k].h;
    }
    if (n == 0) { n = 1; far = c->c[0].reach; px = (uint32_t)c->c[0].w * (uint32_t)c->c[0].h; }

    r.n = n;
    r.far = far;
    r.px = px;
    r.fade_from = (ms_fix)(((int64_t)far * (int64_t)c->cfg.fade) / 64);
    return r;
}

const ms_cand_t *ms_cull_at(const ms_cull_t *c, uint16_t i)
{
    if (!c || i >= c->n) return NULL;
    return &c->c[i];
}

unsigned ms_cull_fog(const ms_cull_res_t *r, ms_fix depth)
{
    if (!r || r->fade_from >= r->far) return depth >= r->far ? 255u : 0u;
    if (depth <= r->fade_from) return 0u;
    if (depth >= r->far) return 255u;
    /* 32.16 division: (depth - from) / (far - from) in 0..65536, then scaled to
     * 0..255 by >> 8. Integer end to end, and exact at both ends: the two
     * comparisons above mean the ramp never has to be trusted at its limits. */
    const int64_t num = (int64_t)(depth - r->fade_from) << 16;
    const int64_t den = (int64_t)(r->far - r->fade_from);
    return (unsigned)((num / den) >> 8);
}

uint32_t ms_cull_budget_px(uint16_t items, uint32_t avg_px)
{
    return (uint32_t)items * avg_px;
}
