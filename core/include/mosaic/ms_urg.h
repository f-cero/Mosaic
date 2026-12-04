/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_urg.h: urgency arbitration, not priority.
 *
 * Every queued item carries a saturating counter that grows once per tick. The
 * rate is derived from the item's deadline, so the counter means "how far past
 * its patience this is" instead of an arbitrary rank someone assigned once and
 * never revisited. Input and physics climb fast enough to be alarming; audio and
 * draw instructions may slide; bulk may starve. Nothing droppable is ever
 * dispatched late, and nothing undroppable is ever silently discarded: the frame
 * slips and says so. */
#ifndef MOSAIC_MS_URG_H
#define MOSAIC_MS_URG_H
#include <stdint.h>

#define MS_URG_MAX        255
#define MS_URG_ITEMS      64
#define MS_URG_DISPATCH   160   /* dispatch once at least this urgent          */
#define MS_URG_IDLE        64   /* ...or when nothing else is above this       */
#define MS_TICK_MS        17    /* 60 Hz, integer ms for the rate table        */

enum {
    MS_URG_DROPPABLE = 1,   /* may be discarded once the deadline is blown     */
    MS_URG_COALESCE  = 2,   /* may be replaced by a newer item with the same id */
    MS_URG_STARVABLE = 4    /* may sit at the bottom indefinitely (bulk)       */
};

typedef struct {
    uint8_t  svc;
    uint8_t  rate;
    uint8_t  flags;
    uint8_t  urgency;
} ms_urg_item_t;

typedef struct {
    ms_urg_item_t items[MS_URG_ITEMS];
    uint8_t  count;
    uint32_t dispatched, dropped, slipped, coalesced;
} ms_urg_t;

/* urgency per tick for a deadline: 255 at one tick, 128 at two, 32 at eight */
uint8_t ms_urg_rate(uint16_t deadline_ms);

void ms_urg_init(ms_urg_t *q);
/* returns 0 on success, -1 when the queue is full */
int  ms_urg_push(ms_urg_t *q, uint8_t svc, uint16_t deadline_ms, uint8_t flags);
/* one tick: saturating increment, then prune blown droppables */
void ms_urg_tick(ms_urg_t *q);
/* highest effective urgency, or -1 */
int  ms_urg_pick(const ms_urg_t *q);
/* tick + prune + pick + pop. Returns svc, or -1 for idle.
 * When the pick is undroppable and already blown, the frame slipped: it is
 * returned anyway and slipped is incremented, because a late input is still the
 * truth and pretending otherwise corrupts the replay hash. */
int  ms_urg_run(ms_urg_t *q);

#endif
