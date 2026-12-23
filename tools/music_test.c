/* SPDX-License-Identifier: Apache-2.0
 * music_test.c -- the sequencer contract (PLAT-053).
 *
 * A cart's music is a Standard MIDI File in ROM. These checks are about time:
 * an event lands on the frame the tempo map names, a tempo change takes effect
 * at its own tick, a held note is not retriggered by every tick it spans, a
 * loop rewinds cleanly, and a real cart's theme is audible for its whole length
 * instead of dying after two ticks.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mosaic/ms_cart.h"
#include "mosaic/ms_audio.h"

static int fails;
static char det[160];

static void check(const char *n, int ok, const char *d)
{
    printf("  %-60s %s   %s\n", n, ok ? "PASS" : "FAIL", d);
    if (!ok) fails++;
}

/* ---- a tiny SMF builder, so the test owns its own timing ------------------ */
static size_t vlq(uint8_t *o, uint32_t v)
{
    uint8_t t[5]; int n = 0;
    do { t[n++] = (uint8_t)(v & 0x7F); v >>= 7; } while (v);
    for (int i = n - 1; i >= 0; i--) *o++ = (uint8_t)(t[i] | (i ? 0x80 : 0));
    return (size_t)n;
}

static uint8_t smf[512];
static size_t smf_bytes;

/* One track: a tempo, then a list of (tick, status, d1, d2) channel events. */
static void build(const uint32_t *tick, const uint8_t *st, const uint8_t *d1,
                  const uint8_t *d2, int n, int qn_per_sec_halved_at)
{
    uint8_t tr[400]; size_t m = 0;
    m += vlq(tr + m, 0);
    tr[m++] = 0xFF; tr[m++] = 0x51; tr[m++] = 3; tr[m++] = 0x07; tr[m++] = 0xA1; tr[m++] = 0x20;
    if (qn_per_sec_halved_at >= 0) {              /* 250000 us at that tick */
        m += vlq(tr + m, (uint32_t)qn_per_sec_halved_at);
        tr[m++] = 0xFF; tr[m++] = 0x51; tr[m++] = 3; tr[m++] = 0x03; tr[m++] = 0xD0; tr[m++] = 0x90;
    }
    uint32_t last = (qn_per_sec_halved_at > 0) ? (uint32_t)qn_per_sec_halved_at : 0;
    for (int i = 0; i < n; i++) {
        /* the events are given in tick order */
        const uint32_t t = (tick[i] < last) ? last : tick[i];
        m += vlq(tr + m, t - last); last = t;
        tr[m++] = st[i];
        tr[m++] = d1[i];
        if ((st[i] & 0xF0) != 0xC0 && (st[i] & 0xF0) != 0xD0) tr[m++] = d2[i];
    }
    m += vlq(tr + m, 0);
    tr[m++] = 0xFF; tr[m++] = 0x2F; tr[m++] = 0x00;

    size_t o = 0;
    memcpy(smf + o, "MThd", 4); o += 4;
    smf[o++] = 0; smf[o++] = 0; smf[o++] = 0; smf[o++] = 6;
    smf[o++] = 0; smf[o++] = 0;                    /* format 0 */
    smf[o++] = 0; smf[o++] = 1;                    /* one track */
    smf[o++] = 0x01; smf[o++] = 0xE0;              /* 480 ppqn */
    memcpy(smf + o, "MTrk", 4); o += 4;
    smf[o++] = (uint8_t)(m >> 24); smf[o++] = (uint8_t)(m >> 16);
    smf[o++] = (uint8_t)(m >> 8);  smf[o++] = (uint8_t)m;
    memcpy(smf + o, tr, m); o += m;
    smf_bytes = o;
}

static ms_synth_t syn;
static int16_t out[256 * 2];

static int live(const ms_synth_t *s)
{
    int n = 0;
    for (int i = 0; i < s->voices; i++) if (s->v[i].active) n++;
    return n;
}

/* Render exactly `frames`, in blocks no larger than the frame budget, and
 * return the peak sample seen. */
static int play(int frames, int *blocks_live)
{
    int peak = 0, done = 0;
    if (blocks_live) *blocks_live = 0;
    while (done < frames) {
        int n = frames - done > 256 ? 256 : frames - done;
        ms_synth_render(&syn, out, n);
        if (blocks_live && live(&syn)) (*blocks_live)++;
        for (int k = 0; k < n * 2; k++) {
            const int v = out[k] < 0 ? -out[k] : out[k];
            if (v > peak) peak = v;
        }
        done += n;
    }
    return peak;
}

int main(int argc, char **argv)
{
    ms_synth_init(&syn, 32000, 16, 12, 4);

    /* 1. an event lands on the frame the tempo map names: 480 ppqn, 500 ms per
     *    quarter, 32 kHz -> one quarter is 16000 frames, so tick 480 is 16000. */
    {
        const uint32_t tick[] = { 480, 960 };
        const uint8_t  st[] = { 0x90, 0x80 };
        const uint8_t  d1[] = { 60, 60 }, d2[] = { 100, 0 };
        build(tick, st, d1, d2, 2, -1);
        static ms_song_t song;
        check("a hand-built SMF parses", ms_song_load(&song, smf, smf_bytes) == 0, "");
        ms_synth_init(&syn, 32000, 16, 12, 4);
        ms_player_start(&syn, &song, 0);
        const int early = play(15900, NULL);
        const int n_early = live(&syn);
        const int late = play(300, NULL);
        const int n_late = live(&syn);
        (void)early; (void)late;
        snprintf(det, sizeof det, "15900 frames: %d voices, 16200: %d", n_early, n_late);
        check("a note at tick 480 starts on frame 16000, not on a block edge",
              n_early == 0 && n_late == 1, det);
    }

    /* 2. tempo: 480 ticks at 500 ms/quarter, then 480 at 250 ms -> tick 960 is
     *    frame 24000, not 32000. */
    {
        const uint32_t tick[] = { 960, 1440 };
        const uint8_t  st[] = { 0x90, 0x80 };
        const uint8_t  d1[] = { 64, 64 }, d2[] = { 100, 0 };
        build(tick, st, d1, d2, 2, 480);
        static ms_song_t song;
        ms_song_load(&song, smf, smf_bytes);
        ms_synth_init(&syn, 32000, 16, 12, 4);
        ms_player_start(&syn, &song, 0);
        play(23900, NULL);
        const int n_early = live(&syn);
        play(400, NULL);
        const int n_late = live(&syn);
        snprintf(det, sizeof det, "23900 frames: %d, 24300: %d (map says 24000)", n_early, n_late);
        check("a tempo change takes effect at its own tick", n_early == 0 && n_late == 1, det);
    }

    /* 3. a held note is not retriggered by the ticks it spans */
    {
        const uint32_t tick[] = { 0, 1920 };            /* 2 s */
        const uint8_t  st[] = { 0x90, 0x80 };
        const uint8_t  d1[] = { 57, 57 }, d2[] = { 100, 0 };
        build(tick, st, d1, d2, 2, -1);
        static ms_song_t song;
        ms_song_load(&song, smf, smf_bytes);
        ms_synth_init(&syn, 32000, 16, 12, 4);
        ms_player_start(&syn, &song, 0);
        play(1000, NULL);
        const uint32_t age0 = syn.age;
        const uint8_t note0 = syn.v[0].active ? syn.v[0].note : 255;
        play(40000, NULL);
        const uint32_t age1 = syn.age;
        snprintf(det, sizeof det, "age %u -> %u over 1.25 s of one held note", age0, age1);
        check("a held note is voiced once, not once per tick",
              age0 == age1 && note0 == 57 && live(&syn) == 1, det);
        play(30000, NULL);
        snprintf(det, sizeof det, "%d voices after the note-off", live(&syn));
        check("and it releases when the file says so", live(&syn) == 0, det);
    }

    /* 4. a loop rewinds: the player keeps playing and the events come round */
    {
        const uint32_t tick[] = { 0, 480 };
        const uint8_t  st[] = { 0x90, 0x80 };
        const uint8_t  d1[] = { 60, 60 }, d2[] = { 100, 0 };
        build(tick, st, d1, d2, 2, -1);                 /* 0.5 s long */
        static ms_song_t song;
        ms_song_load(&song, smf, smf_bytes);
        ms_synth_init(&syn, 32000, 16, 12, 4);
        ms_player_start(&syn, &song, 1);
        const int peak = play(64000, NULL);              /* four times the length */
        snprintf(det, sizeof det, "peak %d, playing %d, ticks %u", peak, (int)syn.player.playing,
                 (unsigned)syn.stat_ticks);
        check("a looping song comes round instead of stopping", peak > 0 &&
              syn.player.playing == 1 && syn.stat_ticks >= 8, det);
    }

    /* 5. a program change before the first note is the one the note plays */
    {
        const uint32_t tick[] = { 0, 0, 480 };
        const uint8_t  st[] = { 0xC1, 0x91, 0x81 };
        const uint8_t  d1[] = { 33, 48, 48 }, d2[] = { 0, 100, 0 };
        build(tick, st, d1, d2, 3, -1);
        static ms_song_t song;
        ms_song_load(&song, smf, smf_bytes);
        ms_synth_init(&syn, 32000, 16, 12, 4);
        ms_player_start(&syn, &song, 0);
        play(1000, NULL);
        int prog = -1;
        for (int i = 0; i < syn.voices; i++) if (syn.v[i].active) prog = syn.v[i].program;
        snprintf(det, sizeof det, "program %d on channel 1", prog);
        check("a program change at tick 0 survives to the first note", prog == 33, det);
    }

    /* 6. the real thing: a cart's theme, over its whole length */
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        if (!f) { printf("  cannot open %s\n", argv[1]); fails++; }
        else {
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            uint8_t *img = malloc((size_t)n);
            if (!img || fread(img, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 1; }
            fclose(f);
            static ms_cart_t cart;
            ms_asset_t a;
            if (ms_cart_mount(&cart, img, (size_t)n) != 0 ||
                ms_cart_find_kind(&cart, MS_A_MIDI, &a) != 0) {
                check("the cart carries a MIDI asset", 0, "");
            } else {
                static ms_song_t song;
                const int lr = ms_song_load(&song, a.data, a.size);
                ms_synth_init(&syn, 32000, 16, 12, 4);
                ms_player_start(&syn, &song, 1);
                int blocks_live = 0;
                const int peak = play(32000 * 8, &blocks_live);   /* 8 s */
                snprintf(det, sizeof det, "%d tracks, peak %d, %d of 1000 blocks voiced, %u events",
                         song.tracks, peak, blocks_live, (unsigned)syn.stat_ticks);
                check("the cart's theme plays through 8 seconds, not two ticks",
                      lr == 0 && song.tracks == 5 && peak > 500 &&
                      blocks_live > 500 && syn.stat_ticks > 100, det);
                snprintf(det, sizeof det, "%u voice-frames over 256000 frames",
                         (unsigned)syn.stat_voice_frames);
                check("and it keeps voices busy", syn.stat_voice_frames > 256000u * 2u, det);
            }
            free(img);
        }
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
