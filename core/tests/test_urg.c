/* SPDX-License-Identifier: Apache-2.0 */
#include "mosaic/ms_urg.h"
#include "mosaic/ms_in3.h"
#include <assert.h>
#include <stdio.h>

static void test_rates(void)
{
    assert(ms_urg_rate(17) == 255);
    assert(ms_urg_rate(33) == 128);
    assert(ms_urg_rate(133) == 32);
    assert(ms_urg_rate(1000) <= 9);
    assert(ms_urg_rate(0) == 255);
}

static void test_input_first_and_never_dropped(void)
{
    ms_urg_t q; ms_urg_init(&q);
    assert(ms_urg_push(&q, 1, 1000, MS_URG_DROPPABLE | MS_URG_STARVABLE) == 0);
    assert(ms_urg_push(&q, 2, 17, 0) == 0);
    assert(ms_urg_push(&q, 3, 133, MS_URG_DROPPABLE) == 0);
    int first = ms_urg_run(&q);
    assert(first == 2);
    for (int i = 0; i < 3; i++) ms_urg_run(&q);
    assert(q.slipped == 0);          /* input was on time */
    /* after input and audio, only the bulk item is left and it is dispatched
     * last; nothing was dropped and nothing slipped */
    assert(q.count == 0);
    assert(q.dropped == 0);
}

static void test_starve_never_outranks(void)
{
    ms_urg_t q; ms_urg_init(&q);
    assert(ms_urg_push(&q, 9, 5000, MS_URG_STARVABLE) == 0);
    for (int i = 0; i < 400; i++) ms_urg_tick(&q);
    assert(q.items[0].urgency == MS_URG_MAX);
    assert(ms_urg_push(&q, 4, 33, 0) == 0);
    assert(ms_urg_run(&q) == 4);     /* fresh physics beats a 400-tick-old read */
}

static void test_coalesce_replaces(void)
{
    ms_urg_t q; ms_urg_init(&q);
    ms_urg_push(&q, 7, 200, MS_URG_COALESCE);
    for (int i = 0; i < 3; i++) ms_urg_tick(&q);
    ms_urg_push(&q, 7, 200, MS_URG_COALESCE);
    assert(q.count == 1);
    assert(q.coalesced == 1);
    assert(q.items[0].urgency >= 3 * ms_urg_rate(200));
}

static void test_slip_is_counted(void)
{
    ms_urg_t q; ms_urg_init(&q);
    ms_urg_push(&q, 5, 17, 0);
    ms_urg_tick(&q);
    assert(q.slipped == 0);          /* reached its deadline exactly: on time */
    ms_urg_tick(&q);
    assert(q.slipped == 1);          /* waited one more tick: late, and it says so */
    assert(ms_urg_run(&q) == 5);     /* still dispatched, never discarded */
}

static void test_three_input_signals(void)
{
    ms_in3_t in; ms_in3_init(&in);
    ms_in3_wire(&in, 0, MS_SIG_LEVEL);          /* only is_down wired */
    ms_in_event_t ev[8];
    int n = ms_in3_decode(&in, 1u << 0, 41, ev, 8);
    assert(n == 1);
    assert(ev[0].signal == MS_SIG_LEVEL && ev[0].value == 1 && ev[0].tick == 41);
    n = ms_in3_decode(&in, 0, 42, ev, 8);
    assert(n == 1);                              /* level always reports */
    ms_in3_wire(&in, 0, MS_SIG_DOWN | MS_SIG_LIFT);
    n = ms_in3_decode(&in, 1u << 0, 43, ev, 8);
    assert(n == 1 && ev[0].signal == MS_SIG_DOWN);
    n = ms_in3_decode(&in, 0, 44, ev, 8);
    assert(n == 1 && ev[0].signal == MS_SIG_LIFT);
    assert(ms_in3_shipped(&in) == 2);
}

int main(void)
{
    test_rates();
    test_input_first_and_never_dropped();
    test_starve_never_outranks();
    test_coalesce_replaces();
    test_slip_is_counted();
    test_three_input_signals();
    printf("ms_urg + ms_in3: 6/6\n");
    return 0;
}
