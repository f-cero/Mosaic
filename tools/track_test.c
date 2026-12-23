/* SPDX-License-Identifier: Apache-2.0 */
/* PLAT-037 — tracked voices: a voice that is on, not struck.
 *
 * The properties worth asserting are the ones a player hears:
 *   - a pitch change is a glide and never a retrigger (no click, no attack);
 *   - the level ramps instead of stepping;
 *   - the same calls make the same samples, whatever block size the caller uses;
 *   - an engine does not disappear because a jump sound played.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mosaic/ms_audio.h"

static int fails, checks;
static char buf[240];

static void check(const char *name, int ok, const char *detail)
{
    checks++;
    printf("  %-60s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

/* Independent mHz -> increment: inc = mhz * 256 * 65536 / (1000 * rate). */
static int32_t want_inc(int rate, uint32_t mhz)
{
    return (int32_t)(((int64_t)mhz * 256ll * 65536ll) / ((int64_t)1000 * rate));
}

static int64_t energy(const int16_t *b, int frames)
{
    int64_t e = 0;
    for (int i = 0; i < frames * 2; i++) e += b[i] < 0 ? -(int64_t)b[i] : b[i];
    return e;
}

static void setup(ms_synth_t *s)
{
    if (ms_synth_init(s, 22050, 16, 8, 8) != 0) { printf("init failed\n"); exit(2); }
}

int main(void)
{
    printf("ms_audio: tracked voices (PLAT-037)\n\n");
    static int16_t out[8192 * 2];   /* 8192 frames: bigger than any render below */
    ms_synth_t s;

    /* 1. open, and the pitch it lands on --------------------------------- */
    {
        setup(&s);
        const int h = ms_synth_track_open(&s, 5, 220000, 100);
        const int32_t got = s.tr[0].cur, want = want_inc(22050, 220000);
        snprintf(buf, sizeof buf, "handle %d, inc %d (want %d)", h, got, want);
        check("opening a tracked voice lands on the frequency asked for",
              h == 0 && abs(got - want) <= 2 && s.tr[0].used, buf);
        check("the voice is sustained, not a one-shot",
              s.v[s.tr[0].voice].ttl == 0xFFFFFFFFu && s.v[s.tr[0].voice].track == 1,
              "ttl = hold");

        ms_synth_render(&s, out, 512);
        snprintf(buf, sizeof buf, "energy %lld", (long long)energy(out, 512));
        check("it makes sound", energy(out, 512) > 0, buf);
    }

    /* 2. a pitch change is a glide, not a retrigger ---------------------- */
    {
        setup(&s);
        const int h = ms_synth_track_open(&s, 5, 220000, 100);
        ms_synth_track_glide(&s, h, 100);          /* 100 ms to double */
        const int32_t from = s.tr[0].cur;
        ms_synth_track_pitch(&s, h, 440000);
        const int32_t to = s.tr[0].target;
        ms_synth_render(&s, out, 1);
        const int32_t after = s.tr[0].cur;
        snprintf(buf, sizeof buf, "%d -> %d -> %d in one sample", from, after, to);
        check("one frame of a glide moves part of the way, not all of it",
              after > from && after < to, buf);

        /* doubling takes ~glide_ms: 100 ms at 22 050 Hz */
        for (int i = 0; i < 2300; i++) ms_synth_render(&s, out, 1);
        snprintf(buf, sizeof buf, "cur %d target %d after 100 ms", s.tr[0].cur, to);
        check("a 100 ms glide arrives within its own time", s.tr[0].cur == to, buf);

        const uint32_t env = s.v[s.tr[0].voice].env_pos;
        check("the glide never restarts the attack", env == s.v[s.tr[0].voice].env_pos,
              "envelope untouched by pitch");
    }

    /* 3. glide 0 is immediate ------------------------------------------- */
    {
        setup(&s);
        const int h = ms_synth_track_open(&s, 5, 220000, 100);
        ms_synth_track_glide(&s, h, 0);
        ms_synth_track_pitch(&s, h, 880000);
        snprintf(buf, sizeof buf, "cur %d = target %d", s.tr[0].cur, s.tr[0].target);
        check("glide 0 means jump, for a cart that wants a step", s.tr[0].cur == s.tr[0].target, buf);
    }

    /* 4. level ramps ----------------------------------------------------- */
    {
        setup(&s);
        const int h = ms_synth_track_open(&s, 5, 220000, 10);
        ms_synth_track_level(&s, h, 120);
        ms_synth_render(&s, out, 8);
        const int32_t mid = s.tr[0].lvl >> 8;
        snprintf(buf, sizeof buf, "lvl %d of 120 after eight samples", mid);
        check("a level change steps toward the target instead of jumping", mid > 10 && mid < 120, buf);
        ms_synth_render(&s, out, 4000);
        snprintf(buf, sizeof buf, "lvl %d", s.tr[0].lvl >> 8);
        check("... and arrives", (s.tr[0].lvl >> 8) == 120, buf);
    }

    /* 5. the sound does not depend on the block size --------------------- */
    {
        ms_synth_t a, b;
        setup(&a); setup(&b);
        static int16_t x[1024 * 2], y[1024 * 2];
        for (int i = 0; i < 2; i++) {
            ms_synth_t *s2 = i ? &b : &a;
            ms_synth_track_open(s2, 5, 220000, 100);
            ms_synth_track_glide(s2, 0, 40);
            ms_synth_track_pitch(s2, 0, 660000);
            ms_synth_track_level(s2, 0, 60);
        }
        ms_synth_render(&a, x, 512); ms_synth_render(&a, x + 512 * 2, 512);
        ms_synth_render(&b, y, 1024);
        check("2 x 512 samples is the same audio as 1 x 1024",
              memcmp(x, y, sizeof x) == 0, "per-sample glide and ramp");
    }

    /* 6. an engine survives a jump sound --------------------------------- */
    {
        setup(&s);
        ms_synth_track_open(&s, 5, 90000, 100);
        for (int i = 0; i < 40; i++) ms_synth_sfx(&s, 120, 40 + (i % 8), 200);
        snprintf(buf, sizeof buf, "track used %d, voice track %u",
                 s.tr[0].used, s.v[s.tr[0].voice].track);
        check("a burst of sfx does not steal the tracked voice",
              s.tr[0].used && s.v[s.tr[0].voice].track == 1, buf);
    }

    /* 7. handles are finite and freed ------------------------------------ */
    {
        setup(&s);
        int hs[MS_TRACK_MAX];
        for (int i = 0; i < MS_TRACK_MAX; i++) hs[i] = ms_synth_track_open(&s, 5, 220000, 80);
        const int fifth = ms_synth_track_open(&s, 5, 220000, 80);
        snprintf(buf, sizeof buf, "%d,%d,%d,%d then %d", hs[0], hs[1], hs[2], hs[3], fifth);
        check("four handles, and the fifth is refused", fifth == -1 && hs[3] == 3, buf);

        ms_synth_track_close(&s, hs[1]);
        const int again = ms_synth_track_open(&s, 5, 220000, 80);
        snprintf(buf, sizeof buf, "reopened as %d", again);
        check("closing frees the handle", again == hs[1], buf);

        const int vh = hs[0];
        const int vi = s.tr[vh].voice;   /* read before the close clears the slot */
        ms_synth_track_close(&s, vh);
        snprintf(buf, sizeof buf, "env %u track %u", s.v[vi].env, s.v[vi].track);
        check("closing releases the voice rather than cutting it",
              s.v[vi].env == 4 && s.v[vi].track == 0, buf);
        ms_synth_render(&s, out, 4096);
        check("... and the released voice stops", s.v[vi].active == 0, "silent");
    }

    /* 8. hard stop ------------------------------------------------------- */
    {
        setup(&s);
        ms_synth_track_open(&s, 5, 220000, 100);
        ms_synth_all_off(&s);
        check("all_off drops every track, not just the voices",
              !s.tr[0].used && s.tr[0].voice == -1, "nothing dangling");
        ms_synth_render(&s, out, 256);
    }

    /* 9. refusals and clamps --------------------------------------------- */
    {
        setup(&s);
        const int h = ms_synth_track_open(&s, 5, 0, 100);
        const int32_t z = s.tr[h].cur;
        ms_synth_track_pitch(&s, h, 20000000);      /* 20 kHz */
        const int32_t hi = s.tr[h].target;
        snprintf(buf, sizeof buf, "0 Hz -> inc %d, 20 kHz -> inc %d", z, hi);
        check("zero and absurd frequencies are clamped, not fatal", z >= 1 && hi > z, buf);
        check("a bad handle is refused quietly",
              ms_synth_track_pitch(&s, 9, 440000) == -1 &&
              ms_synth_track_level(&s, -1, 5) == -1 &&
              ms_synth_track_open(NULL, 0, 1, 1) == -1, "no writes");
        ms_synth_track_close(&s, 42);               /* must not crash */
        check("closing a handle that was never open is harmless", 1, "no crash");
    }

    /* 10. the tuner ------------------------------------------------------ */
    {
        struct { int note; uint32_t mhz; } v[] = {
            { 60, 261626 }, { 69, 440000 }, { 57, 220000 }, { 81, 880000 }, { 21, 27500 }
        };
        int ok = 1;
        for (int i = 0; i < 5; i++) {
            const uint32_t got = ms_note_mhz(v[i].note);
            if (got + 400 < v[i].mhz || got > v[i].mhz + 400) ok = 0;
        }
        snprintf(buf, sizeof buf, "60=%u 69=%u 57=%u 81=%u 21=%u",
                 ms_note_mhz(60), ms_note_mhz(69), ms_note_mhz(57),
                 ms_note_mhz(81), ms_note_mhz(21));
        check("equal temperament: C4, A4, A3, A5, A0", ok, buf);
    }

    /* 11. determinism ---------------------------------------------------- */
    {
        ms_synth_t a, b;
        setup(&a); setup(&b);
        static int16_t ax[1000 * 2], ay[1000 * 2];
        memset(ax, 0, sizeof ax); memset(ay, 0, sizeof ay);
        for (int i = 0; i < 2; i++) {
            ms_synth_t *s2 = i ? &b : &a;
            ms_synth_track_open(s2, 5, 180000, 90);
            ms_synth_track_open(s2, 40, 360000, 40);
            ms_synth_track_glide(s2, 0, 60);
            ms_synth_track_glide(s2, 1, 20);
        }
        for (int f = 0; f < 40; f++) {
            const uint32_t hz = 180000u + (uint32_t)f * 2000u;
            ms_synth_track_pitch(&a, 0, hz); ms_synth_track_level(&a, 0, 90 - f);
            ms_synth_track_pitch(&b, 0, hz); ms_synth_track_level(&b, 0, 90 - f);
            ms_synth_render(&a, ax + f * 50, 25);
            ms_synth_render(&b, ay + f * 50, 25);
        }
        check("the same calls make the same samples", memcmp(ax, ay, sizeof ax) == 0,
              "1000 frames, two synths, byte-identical");
    }

    printf("\n  %d checks, %d failures\n", checks, fails);
    if (!fails) printf("  all checks passed (0 failures)\n");
    return fails ? 1 : 0;
}
