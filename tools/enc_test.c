/* SPDX-License-Identifier: Apache-2.0 */
/* ms_enc acceptance test (PLAT-020). The ten properties docs/24 promises. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_enc.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

int main(void)
{
    /* 1. the 16-bit counter wraps forward without losing counts */
    {
        ms_enc_t e; ms_enc_init(&e, 65534);
        ms_enc_sample(&e, 0, 0); ms_enc_sample(&e, 2, 0);
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "65534 -> 2 across three reads = %d detents", e.delta);
        check("forward wrap is exact", e.delta == 4 && e.pos == 4, buf);
    }

    /* 2. and backward */
    {
        ms_enc_t e; ms_enc_init(&e, 2);
        ms_enc_sample(&e, 0, 0); ms_enc_sample(&e, 65534, 0);
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "2 -> 65534 = %d detents", e.delta);
        check("backward wrap is exact", e.delta == -4 && e.pos == -4, buf);
    }

    /* 3. THE coalescing case: out and back inside one frame */
    {
        ms_enc_t e; ms_enc_init(&e, 100);
        ms_enc_sample(&e, 102, 0);
        ms_enc_sample(&e, 100, 0);
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "delta=%d swing=%d reversals=%d",
                 e.delta, e.swing, e.reversals);
        check("a flick that returns still reports the excursion",
              e.delta == 0 && e.swing == 2 && e.reversals == 1 && e.pos == 0, buf);
    }

    /* 4. several reversals inside one frame */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        const int steps[] = { 3, 0, -3, 0, 3, 0, -3 };
        uint16_t raw = 0;
        for (unsigned i = 0; i < sizeof(steps)/sizeof(steps[0]); i++) {
            raw = (uint16_t)(raw + steps[i]);
            ms_enc_sample(&e, raw, 0);
        }
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "delta=%d swing=%d reversals=%d",
                 e.delta, e.swing, e.reversals);
        check("multiple reversals in one frame are all counted",
              e.delta == 0 && e.swing == 3 && e.reversals == 3, buf);
    }

    /* 5. a slow turn accumulates instead of being lost to rounding */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        for (int i = 1; i <= 8; i++) ms_enc_sample(&e, (uint16_t)i, 0);
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "8 single-detent reads = %d", e.delta);
        check("a slow turn is not rounded away", e.delta == 8, buf);
    }

    /* 6. push produces exactly one edge per press, however long it is held */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        int edges = 0;
        for (int i = 0; i < 20; i++) {
            ms_enc_sample(&e, 0, 1);
            ms_enc_frame(&e);
            edges += e.push_edge;
        }
        snprintf(buf, sizeof(buf), "%d edges over 20 held frames", edges);
        check("push is an edge, not a level", edges == 1 && e.push == 1, buf);
    }

    /* 7. idle costs nothing and reports nothing */
    {
        ms_enc_t e; ms_enc_init(&e, 1234);
        for (int i = 0; i < 100; i++) ms_enc_sample(&e, 1234, 0);
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "delta=%d swing=%d rev=%d pos=%d",
                 e.delta, e.swing, e.reversals, e.pos);
        check("a still encoder reports no movement at all",
              e.delta == 0 && e.swing == 0 && e.reversals == 0 && e.pos == 0, buf);
    }

    /* 8. absolute survives a suspend */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        ms_enc_sample(&e, 40, 0); ms_enc_frame(&e);
        ms_enc_resume(&e, 45);          /* slept, wheel moved 5 detents */
        ms_enc_sample(&e, 47, 0); ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "pos %d after resume (want 47), delta %d",
                 e.pos, e.delta);
        check("position is continuous across a suspend",
              e.pos == 47 && e.delta == 2, buf);
    }

    /* 9. a fast spin never loses a count over many frames */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        uint16_t raw = 0;
        int32_t total = 0;
        for (int f = 0; f < 1000; f++) {
            for (int s = 0; s < 4; s++) { raw = (uint16_t)(raw + 7); ms_enc_sample(&e, raw, 0); }
            ms_enc_frame(&e);
            total += e.delta;
        }
        snprintf(buf, sizeof(buf), "1000 frames x 4 x 7 = %d detents, pos %d",
                 total, e.pos);
        check("a long fast spin accumulates exactly", total == 28000 && e.pos == 28000, buf);
    }

    /* 10. a flick that straddles the frame boundary is still one reversal */
    {
        ms_enc_t e; ms_enc_init(&e, 0);
        ms_enc_sample(&e, 5, 0);
        ms_enc_frame(&e);
        ms_enc_sample(&e, 3, 0);        /* same turn, next frame, reversed */
        ms_enc_frame(&e);
        snprintf(buf, sizeof(buf), "reversals across the boundary: %d", e.reversals);
        check("a reversal is not hidden by the frame boundary", e.reversals == 1, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
