/* SPDX-License-Identifier: Apache-2.0 */
#include "mosaic/ms_urg.h"
#include <string.h>

uint8_t ms_urg_rate(uint16_t deadline_ms)
{
    uint16_t ticks = (uint16_t)((deadline_ms + MS_TICK_MS / 2) / MS_TICK_MS);
    if (ticks < 1) ticks = 1;
    /* round, so 33 ms is 128/tick and 133 ms is 32/tick */
    uint16_t r = (uint16_t)((MS_URG_MAX + ticks / 2) / ticks);
    if (r < 1) r = 1;
    if (r > MS_URG_MAX) r = MS_URG_MAX;
    return (uint8_t)r;
}

void ms_urg_init(ms_urg_t *q) { memset(q, 0, sizeof *q); }

int ms_urg_push(ms_urg_t *q, uint8_t svc, uint16_t deadline_ms, uint8_t flags)
{
    uint8_t u = 0;
    if (flags & MS_URG_COALESCE) {
        for (uint8_t i = 0; i < q->count; i++) {
            if (q->items[i].svc == svc && (q->items[i].flags & MS_URG_COALESCE)) {
                if (q->items[i].urgency > u) u = q->items[i].urgency;
                q->items[i] = q->items[--q->count];
                q->coalesced++;
                break;
            }
        }
    }
    if (q->count >= MS_URG_ITEMS) return -1;
    ms_urg_item_t *it = &q->items[q->count++];
    it->svc = svc; it->rate = ms_urg_rate(deadline_ms);
    it->flags = flags; it->urgency = u;
    return 0;
}

void ms_urg_tick(ms_urg_t *q)
{
    for (uint8_t i = 0; i < q->count; i++) {
        /* already at the ceiling and still waiting: this item is late */
        if (q->items[i].urgency == MS_URG_MAX && !(q->items[i].flags & MS_URG_DROPPABLE))
            q->slipped++;
        uint16_t u = (uint16_t)q->items[i].urgency + q->items[i].rate;
        q->items[i].urgency = (uint8_t)(u > MS_URG_MAX ? MS_URG_MAX : u);
    }
    /* a droppable item that has blown its deadline is gone, not late */
    for (int i = q->count - 1; i >= 0; i--) {
        if (q->items[i].urgency == MS_URG_MAX &&
            (q->items[i].flags & (MS_URG_DROPPABLE | MS_URG_COALESCE))) {
            q->items[i] = q->items[--q->count];
            q->dropped++;
        }
    }
}

static uint8_t effective(const ms_urg_item_t *it)
{
    return (it->flags & MS_URG_STARVABLE) && it->urgency >= MS_URG_IDLE
         ? (uint8_t)(MS_URG_IDLE - 1) : it->urgency;
}

int ms_urg_pick(const ms_urg_t *q)
{
    if (q->count == 0) return -1;
    uint8_t best = 0, best_u = 0;
    for (uint8_t i = 0; i < q->count; i++) {
        uint8_t u = effective(&q->items[i]);
        if (u > best_u || i == 0) { best_u = u; best = i; }
    }
    uint8_t floor = MS_URG_IDLE;
    for (uint8_t i = 0; i < q->count; i++)
        if (i != best && effective(&q->items[i]) >= MS_URG_DISPATCH) floor = MS_URG_DISPATCH;
    if (q->count == 1) floor = 0;
    if (effective(&q->items[best]) < floor &&
        !((q->items[best].flags & MS_URG_STARVABLE) && q->count == 1)) return -1;
    return best;
}

int ms_urg_run(ms_urg_t *q)
{
    ms_urg_tick(q);
    int i = ms_urg_pick(q);
    if (i < 0) return -1;
    int svc = q->items[i].svc;
    q->items[i] = q->items[--q->count];
    q->dispatched++;
    return svc;
}
