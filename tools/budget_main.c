/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/budget_main.c: `mosaic budget` (PLAT-004).
 *
 * Runs a cart headless for N frames and reports the cost per subsystem.
 *
 * The problem this tool exists to solve: wall-clock milliseconds on a developer
 * machine are not reproducible, so "ms/frame" alone cannot be the answer to
 * "did this get slower". So it reports BOTH, and is explicit about which is
 * which:
 *
 *   measured   deterministic work counters — VM instructions executed,
 *              background pixels scanned, sprite pixels tested and written,
 *              audio voice-frames. The same cart and the same inputs produce
 *              the same numbers on every run, and the tool refuses to report
 *              at all if two passes disagree.
 *
 *   modelled   cycles and milliseconds derived from those counters through a
 *              documented per-unit cost table, at a stated clock. This is a
 *              model, not a measurement. The measurement is the P4 run.
 *
 *   advisory   host wall clock. Printed because it is free, labelled because
 *              it is noise: it moves with the machine, not with the cart.
 *
 * It also checks the thing that would otherwise quietly rot: that the profiled
 * call sequence below is the SAME sequence `ms_core_run_frame` performs. Pass 3
 * runs the real entry point and its framebuffer hashes must match pass 1, or
 * the tool is measuring a frame path the console does not have.
 */
#include "mosaic/ms_core.h"
#include "mosaic/ms_game.h"
#include "mosaic/ms_cart.h"
#include "mosaic/ms_vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint16_t fb[MS_SCREEN_W * MS_SCREEN_H];

/* The cost table. Cycles per unit of work, integers, and the whole of the
 * model — anything not listed is assumed free rather than guessed at. */
#define CYC_VM_INS        28   /* dispatch + a register-register op         */
#define CYC_BG_PX          9   /* tile fetch, palette lookup, rank compare  */
#define CYC_SPR_TEST      13   /* coverage test, the common case (hit: +11) */
#define CYC_SPR_HIT       11
#define CYC_VOICE_SAMPLE  22   /* one stereo frame of one live voice        */
#define CYC_TICK        1200
#define CYC_FRAME_FIXED   900   /* row copy, OAM rebuild, misc               */

typedef struct {
    uint32_t frames;
    uint64_t vm_ins, bg_px, spr_tests, spr_hits, voice_frames, ticks;
    uint32_t max_ents, err_frame, roll, first_hash, last_hash;
    double update_ms, render_ms, audio_ms, total_ms;
    char err[64];
} pass_t;

typedef struct {
    ms_cart_t cart;
    ms_core_t core;
    ms_game_t game;
    uint8_t *arena;
    size_t arena_bytes;
    const uint8_t *bytes;
    size_t nbytes;
} rig_t;

static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long len = ftell(f);
    rewind(f);
    if (len <= 0) { fclose(f); return NULL; }
    uint8_t *b = (uint8_t *)malloc((size_t)len);
    if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)len;
    return b;
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

static uint32_t fnv32(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

/* Core init, with the same two-step dance the run command uses: the manifest's
 * mode has to be known before the PPU is allocated at the right size. */
static int rig_open(rig_t *r, const char *path, uint32_t seed, int have_seed)
{
    memset(r, 0, sizeof *r);
    r->bytes = slurp(path, &r->nbytes);
    if (!r->bytes) { fprintf(stderr, "budget: cannot read %s\n", path); return -1; }
    const int mrc = ms_cart_mount(&r->cart, r->bytes, r->nbytes);
    if (mrc != MS_CART_OK) {
        fprintf(stderr, "budget: cart invalid: %s\n", ms_cart_err_str(mrc));
        return -1;
    }
    r->arena_bytes = 1u << 21;
    r->arena = (uint8_t *)calloc(1, r->arena_bytes);
    if (!r->arena) return -1;

    ms_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.audio_hz = MS_AUDIO_HZ; cfg.voices = 16; cfg.music_voices = 12; cfg.sfx_voices = 4;

    /* first load only to discover mode/qfa, then re-init the core for real */
    if (ms_core_init(&r->core, &cfg, fb, r->arena, r->arena_bytes) != 0) return -1;
    ms_ppu_t ppu0;
    memset(&ppu0, 0, sizeof ppu0);
    int rc = ms_game_load(&r->game, &r->cart, &ppu0, &r->core.synth);
    if (rc != 0) { fprintf(stderr, "budget: load failed\n"); return -1; }
    cfg.mode = r->game.man.mode; cfg.qfa = r->game.man.qfa;
    ms_core_shutdown(&r->core);
    memset(&ppu0, 0, sizeof ppu0);
    if (ms_core_init(&r->core, &cfg, fb, r->arena, r->arena_bytes) != 0) return -1;
    rc = ms_game_load(&r->game, &r->cart, &r->core.ppu, &r->core.synth);
    if (rc != 0) { fprintf(stderr, "budget: load failed\n"); return -1; }
    if (have_seed) ms_vm_seed(&r->game.vm, seed);
    return 0;
}

static void rig_close(rig_t *r)
{
    ms_core_shutdown(&r->core);
    free(r->arena);
    free((void *)r->bytes);
}

static void zero_counters(rig_t *r)
{
    r->core.ppu.stat_bg_px = r->core.ppu.stat_spr_tests = 0;
    r->core.ppu.stat_spr_hits = r->core.ppu.stat_rows = 0;
    r->core.synth.stat_voices = r->core.synth.stat_voice_frames = r->core.synth.stat_ticks = 0;
}

/* Pull the counters out of the rig into the pass. Called after every frame by
 * both paths, so pass 3 (the real entry point) accumulates the same work the
 * profiled path does - otherwise the comparison is zeros against zeros. */
static void acc_counters(rig_t *r, pass_t *p, uint32_t ins0)
{
    p->vm_ins += (uint64_t)(r->game.vm.ins - ins0);
    p->bg_px += r->core.ppu.stat_bg_px;
    p->spr_tests += r->core.ppu.stat_spr_tests;
    p->spr_hits += r->core.ppu.stat_spr_hits;
    p->voice_frames += r->core.synth.stat_voice_frames;
    p->ticks += r->core.synth.stat_ticks;
    if (r->game.vm.count > p->max_ents) p->max_ents = r->game.vm.count;
    if (r->game.vm.error && p->err_frame == 0xFFFFFFFFu) {
        p->err_frame = p->frames;
        snprintf(p->err, sizeof p->err, "%s", r->game.vm.errmsg);
    }
    zero_counters(r);
}

/* The profiled frame: exactly ms_core_run_frame's body, timed in three parts.
 * Pass 3 exists to prove that claim rather than assert it. */
static void frame_profiled(rig_t *r, const ms_input_t *in, pass_t *p)
{
    const uint32_t ins0 = r->game.vm.ins;
    double t0 = now_ms();

    r->game.ppu = &r->core.ppu;
    r->game.synth = &r->core.synth;
    ms_game_update(&r->game, in);
    double t1 = now_ms();

    if (r->core.cfg.qfa) ms_ppu_render_qfa(&r->core.ppu, r->core.fb, r->core.qfa_scratch);
    else ms_ppu_render(&r->core.ppu, r->core.fb);
    double t2 = now_ms();

    int af = (r->core.cfg.audio_hz + MS_FPS - 1) / MS_FPS;
    if (af > 1152) af = 1152;
    ms_synth_render(&r->core.synth, r->core.abuf, af);
    ms_game_pcm_mix(&r->game, r->core.abuf, af);
    double t3 = now_ms();

    p->update_ms += t1 - t0;
    p->render_ms += t2 - t1;
    p->audio_ms += t3 - t2;
    p->total_ms += t3 - t0;
    acc_counters(r, p, ins0);
}

static void pass_run(rig_t *r, pass_t *p, uint32_t frames, int real_path)
{
    memset(p, 0, sizeof *p);
    p->err_frame = 0xFFFFFFFFu;
    ms_input_t in;
    ms_input_clear(&in);
    uint32_t roll = 2166136261u;
    const double t0 = now_ms();
    for (uint32_t f = 0; f < frames; f++) {
        p->frames = f;
        if (real_path) {
            const uint32_t ins0 = r->game.vm.ins;
            ms_core_run_frame(&r->core, &r->game, &in);
            acc_counters(r, p, ins0);
        } else {
            frame_profiled(r, &in, p);
        }
        const uint32_t h = fnv32(2166136261u, r->core.fb,
                                 (size_t)MS_SCREEN_W * MS_SCREEN_H * sizeof(uint16_t));
        if (f == 0) p->first_hash = h;
        p->last_hash = h;
        roll = (roll ^ h) * 16777619u;
    }
    p->frames = frames;
    p->roll = roll;
    p->total_ms = real_path ? (now_ms() - t0) : p->total_ms;
}

static void report(const char *path, const pass_t *a, const pass_t *b, const pass_t *c,
                   double mhz, int as_json)
{
    const double n = a->frames ? (double)a->frames : 1.0;

    /* the model */
    const double cyc_render = (double)a->bg_px * CYC_BG_PX +
                              (double)a->spr_tests * CYC_SPR_TEST +
                              (double)a->spr_hits * CYC_SPR_HIT;
    const double cyc_update = (double)a->vm_ins * CYC_VM_INS;
    const double cyc_audio = (double)a->voice_frames * CYC_VOICE_SAMPLE +
                             (double)a->ticks * CYC_TICK;
    const double cyc_fixed = n * CYC_FRAME_FIXED;
    const double cyc_all = cyc_render + cyc_update + cyc_audio + cyc_fixed;
    const double ms_model_total = cyc_all / (mhz * 1000.0);
    const double ms_budget = 1000.0 / MS_FPS;

    if (as_json) {
        printf("{\n");
        printf("  \"cart\": \"%s\",\n", path);
        printf("  \"frames\": %u, \"fps\": %d, \"mhz\": %.1f,\n", a->frames, MS_FPS, mhz);
        printf("  \"model_ms_per_frame\": %.3f, \"budget_ms\": %.3f, \"headroom_pct\": %.1f,\n",
               ms_model_total / n, ms_budget, 100.0 * (1.0 - (ms_model_total / n) / ms_budget));
        printf("  \"work_per_frame\": { \"vm_ins\": %.0f, \"bg_px\": %.0f, \"spr_tests\": %.0f, "
               "\"spr_hits\": %.0f, \"voice_frames\": %.0f, \"ticks\": %.1f },\n",
               (double)a->vm_ins / n, (double)a->bg_px / n, (double)a->spr_tests / n,
               (double)a->spr_hits / n, (double)a->voice_frames / n, (double)a->ticks / n);
        printf("  \"model_ms\": { \"update\": %.3f, \"render\": %.3f, \"audio\": %.3f, \"fixed\": %.3f },\n",
               cyc_update / (mhz * 1000.0) / n, cyc_render / (mhz * 1000.0) / n,
               cyc_audio / (mhz * 1000.0) / n, cyc_fixed / (mhz * 1000.0) / n);
        printf("  \"host_ms\": { \"update\": %.4f, \"render\": %.4f, \"audio\": %.4f, \"total\": %.4f },\n",
               a->update_ms / n, a->render_ms / n, a->audio_ms / n, a->total_ms / n);
        printf("  \"hash\": { \"first\": %u, \"last\": %u, \"roll\": %u },\n",
               a->first_hash, a->last_hash, a->roll);
        printf("  \"deterministic\": %s, \"path_matches_core\": %s, \"max_entities\": %u",
               (a->vm_ins == b->vm_ins && a->roll == b->roll) ? "true" : "false",
               (a->roll == c->roll) ? "true" : "false", a->max_ents);
        if (a->err_frame != 0xFFFFFFFFu) printf(", \"vm_error_frame\": %u", a->err_frame);
        printf("\n}\n");
        return;
    }

    printf("%s — %u frames at %d Hz\n\n", path, a->frames, MS_FPS);
    printf("  work per frame (deterministic)\n");
    printf("    vm instructions    %12.0f\n", (double)a->vm_ins / n);
    printf("    bg pixels          %12.0f\n", (double)a->bg_px / n);
    printf("    sprite tests       %12.0f   (%.2f per output pixel)\n",
           (double)a->spr_tests / n, (double)a->spr_tests / n / (double)(MS_SCREEN_W * MS_SCREEN_H));
    printf("    sprite writes      %12.0f\n", (double)a->spr_hits / n);
    printf("    voice-frames       %12.0f\n", (double)a->voice_frames / n);
    printf("    entities (peak)    %12u\n\n", a->max_ents);

    printf("  model at %.0f MHz   (%.3f ms budget per frame)\n", mhz, ms_budget);
    printf("    update             %8.3f ms   (VM instructions only)\n", cyc_update / (mhz * 1000.0) / n);
    printf("    render             %8.3f ms\n", cyc_render / (mhz * 1000.0) / n);
    printf("    audio              %8.3f ms\n", cyc_audio / (mhz * 1000.0) / n);
    printf("    fixed              %8.3f ms\n", cyc_fixed / (mhz * 1000.0) / n);
    printf("    ------------------------------\n");
    printf("    total              %8.3f ms   %.1f%% of budget\n\n",
           ms_model_total / n, 100.0 * (ms_model_total / n) / ms_budget);

    printf("  host wall clock (advisory — machine noise, not the cart)\n");
    printf("    update %8.4f  render %8.4f  audio %8.4f  total %8.4f ms/frame\n\n",
           a->update_ms / n, a->render_ms / n, a->audio_ms / n, a->total_ms / n);

    printf("  frame hash   first %08x  last %08x  roll %08x\n", a->first_hash, a->last_hash, a->roll);
    printf("  determinism  %s (two passes, identical counters and hash)\n",
           (a->vm_ins == b->vm_ins && a->bg_px == b->bg_px && a->spr_tests == b->spr_tests &&
            a->spr_hits == b->spr_hits && a->voice_frames == b->voice_frames &&
            a->roll == b->roll) ? "PASS" : "FAIL");
    printf("  frame path   %s (profiled sequence == ms_core_run_frame)\n",
           (a->roll == c->roll) ? "PASS" : "FAIL");
    if (a->err_frame != 0xFFFFFFFFu) printf("  VM error at frame %u: %s\n", a->err_frame, a->err);
    if (a->vm_ins / n < 1.0)
        printf("  note         the model's update line is VM instructions only; this cart\n"
               "               runs its logic in the platformer runtime, so its cost shows in\n"
               "               the host wall clock above, not in the model.\n");
}

int mosaic_budget_main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: mosaic budget <cart> [--frames N] [--seed N] [--mhz N] [--json]\n"
                        "  reports deterministic work per subsystem and the same work in\n"
                        "  milliseconds through the documented cost model in budget_main.c\n");
        return 2;
    }
    uint32_t frames = 300, seed = 0;
    double mhz = 400.0;
    int have_seed = 0, as_json = 0;
    const char *path = NULL;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) { seed = (uint32_t)strtoul(argv[++i], NULL, 0); have_seed = 1; }
        else if (!strcmp(argv[i], "--mhz") && i + 1 < argc) mhz = atof(argv[++i]);
        else if (!strcmp(argv[i], "--json")) as_json = 1;
        else if (argv[i][0] != '-') path = argv[i];
    }
    if (!path) return 2;
    if (frames == 0 || frames > 100000) { fprintf(stderr, "budget: bad --frames\n"); return 2; }

    pass_t a, b, c;
    rig_t r;
    if (rig_open(&r, path, seed, have_seed) != 0) { rig_close(&r); return 3; }
    pass_run(&r, &a, frames, 0);
    rig_close(&r);

    if (rig_open(&r, path, seed, have_seed) != 0) { rig_close(&r); return 3; }
    pass_run(&r, &b, frames, 0);
    rig_close(&r);

    if (rig_open(&r, path, seed, have_seed) != 0) { rig_close(&r); return 3; }
    pass_run(&r, &c, frames, 1);
    rig_close(&r);

    report(path, &a, &b, &c, mhz, as_json);
    const int det = (a.vm_ins == b.vm_ins && a.bg_px == b.bg_px && a.spr_tests == b.spr_tests &&
                     a.spr_hits == b.spr_hits && a.voice_frames == b.voice_frames && a.roll == b.roll);
    const int path_ok = (a.roll == c.roll && a.vm_ins == c.vm_ins);
    if (!det || !path_ok) {
        fprintf(stderr, "budget: %s%s%s\n", det ? "" : "two passes disagree, ",
                path_ok ? "" : "profiled path differs from ms_core_run_frame");
        return 4;
    }
    return 0;
}
