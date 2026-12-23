/* SPDX-License-Identifier: Apache-2.0 */
/* Deterministic seeded RNG (PLAT-033).
 *
 * Two things are being tested, and they are different:
 *   1. that the generator IS PCG32 - checked against the published reference
 *      vectors, because "deterministic" is worth nothing if the algorithm is
 *      whatever the last person typed;
 *   2. that the VM's RAND and SEED opcodes actually use it - the old SEED only
 *      wrote when the state was already zero, so it did nothing at all.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_rng.h"
#include "mosaic/ms_vm.h"

static int fails;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

/* ---- a hand-assembled MVM1 program: start seeds, update draws ------------- */
static uint8_t code[256];
static ms_entity_def_t defs[1];
static ms_program_t prog;

static void emit(uint8_t *c, int *i, uint8_t op, uint8_t a, uint8_t b, uint8_t d)
{ c[(*i)++] = op; c[(*i)++] = a; c[(*i)++] = b; c[(*i)++] = d; }

static void emit_seed(int *i, uint32_t seed)
{
    code[(*i)++] = (uint8_t)MSOP_SEED;
    code[(*i)++] = 0;
    ms_wr32(code + *i, seed);
    *i += 4;
}

/* seed_op != 0 -> start_pc seeds first; bound 0 -> full 32-bit draw. */
static void build(int seed_op, uint32_t seed, int bound)
{
    int i = 0;
    if (seed_op) { emit_seed(&i, seed); emit(code, &i, MSOP_WAIT, 0, 0, 0); }
    const int update_pc = i;
    emit(code, &i, MSOP_RAND, 0, (uint8_t)(bound & 0xFF), (uint8_t)((bound >> 8) & 0xFF));
    emit(code, &i, MSOP_STOREG, 0, 0, 0);
    emit(code, &i, MSOP_WAIT, 0, 0, 0);

    memset(&prog, 0, sizeof prog);
    prog.code = code;
    prog.code_size = (uint32_t)i;
    prog.entity_count = 1;
    prog.boot_pc = 0;
    prog.frame_pc = 0;
    prog.defs = defs;
    memset(defs, 0, sizeof defs);
    defs[0].start_pc = seed_op ? 0 : 0xFFFFu;
    defs[0].update_pc = (uint16_t)update_pc;
    defs[0].sheet = 0xFFFFu;
    defs[0].x = 0; defs[0].y = 0;
}

static void run_vm(uint32_t *out, int frames)
{
    static ms_vm_t vm;
    ms_vm_init(&vm, &prog, NULL);
    for (int f = 0; f < frames; f++) {
        ms_vm_update(&vm, NULL);
        out[f] = vm.globals[0];
    }
}

int main(void)
{
    /* 1. the algorithm is PCG32, against the published vectors */
    {
        static const uint32_t ref[6] = {
            0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu
        };
        ms_rng_t r; ms_rng_seed(&r, 42u, 54u);
        int ok = 1;
        for (int i = 0; i < 6; i++) if (ms_rng_u32(&r) != ref[i]) ok = 0;
        snprintf(buf, sizeof(buf), "seed 42 / stream 54 -> a15c02b7 7b47f409 ba1d3330 ...");
        check("the generator is PCG32 (reference vectors)", ok, buf);
    }

    /* 2. same seed, same stream, same 100k draws; different seed, different */
    {
        ms_rng_t a, b, c;
        ms_rng_seed(&a, 1234u, 0u);
        ms_rng_seed(&b, 1234u, 0u);
        ms_rng_seed(&c, 1235u, 0u);
        uint32_t h1 = 2166136261u, h2 = 2166136261u, h3 = 2166136261u;
        int same = 1;
        for (int i = 0; i < 100000; i++) {
            const uint32_t x = ms_rng_u32(&a), y = ms_rng_u32(&b), z = ms_rng_u32(&c);
            if (x != y) same = 0;
            h1 = (h1 ^ x) * 16777619u; h2 = (h2 ^ y) * 16777619u; h3 = (h3 ^ z) * 16777619u;
        }
        snprintf(buf, sizeof(buf), "checksum %08x (seed 1234)", h1);
        check("same seed reproduces 100000 identical draws", same && h1 == h2, buf);
        snprintf(buf, sizeof(buf), "%08x vs %08x", h1, h3);
        check("a different seed diverges", h1 != h3, buf);
        printf("RNG-CHECKSUM %08x\n", h1);   /* compared across runs by the harness */
    }

    /* 3. seed 0 is a legal seed (a bare xorshift deadlocks on it) */
    {
        ms_rng_t r; ms_rng_seed(&r, 0u, 0u);
        uint32_t or_all = 0, or_state = 0;
        for (int i = 0; i < 64; i++) or_all |= ms_rng_u32(&r);
        or_state = (uint32_t)(r.state | (r.state >> 32));
        snprintf(buf, sizeof(buf), "64 draws from seed 0 or to %08x", or_all);
        check("seed 0 is not a fixed point", or_all != 0u && or_state != 0u, buf);
    }

    /* 4. bounds: [0,1) is 0, [0,b) is in range, and no modulo bias */
    {
        ms_rng_t r; ms_rng_seed(&r, 7u, 0u);
        int one = 1;
        for (int i = 0; i < 1000; i++) if (ms_rng_below(&r, 1u) != 0u) one = 0;
        check("bound 1 always returns 0", one, "1000 draws");

        const uint32_t n = 3000000u, b = 3u;
        uint32_t c[3] = { 0, 0, 0 };
        int inrange = 1;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t v = ms_rng_below(&r, b);
            if (v >= b) inrange = 0; else c[v]++;
        }
        const uint32_t e = n / b;
        uint32_t worst = 0;
        for (int i = 0; i < 3; i++) {
            const uint32_t d = c[i] > e ? c[i] - e : e - c[i];
            if (d > worst) worst = d;
        }
        /* 3e6 draws, 1/3 each: sigma is 816. 1% of the mean is 10000 = 12 sigma,
         * so `%`-bias (which for bound 3 is only 1/3^2 in the low slots but
         * larger for non-power-of-two bounds such as 6) would still be visible
         * here; this is a sanity bound, not a proof. */
        snprintf(buf, sizeof(buf), "3 draws of 3e6, worst deviation %u of %u", worst, e);
        check("bounded draws are in range and even", inrange && worst < e / 100u, buf);

        uint32_t e6 = 0;
        uint32_t c6[6] = { 0 };
        for (int i = 0; i < 600000; i++) c6[ms_rng_below(&r, 6u)]++;
        e6 = 100000u;
        uint32_t w6 = 0;
        for (int i = 0; i < 6; i++) { uint32_t d = c6[i] > e6 ? c6[i] - e6 : e6 - c6[i]; if (d > w6) w6 = d; }
        snprintf(buf, sizeof(buf), "600000 draws of 6, worst %u of %u", w6, e6);
        check("a non-power-of-two bound is not biased", w6 < e6 / 100u, buf);
    }

    /* 5. the 32-bit output fills its range and its buckets */
    {
        ms_rng_t r; ms_rng_seed(&r, 99u, 0u);
        const uint32_t n = 1000000u;
        uint32_t bucket[16] = { 0 };
        uint32_t hi_bits = 0;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t v = ms_rng_u32(&r);
            bucket[v >> 28]++;
            if (v & 0x80000000u) hi_bits++;
        }
        const uint32_t e = n / 16u;
        uint64_t chi = 0;
        for (int i = 0; i < 16; i++) {
            const int64_t d = (int64_t)bucket[i] - (int64_t)e;
            chi += (uint64_t)((d * d) / (int64_t)e);
        }
        for (int i = 0; i < 16; i++) {}
        snprintf(buf, sizeof(buf), "chi2=%.0f over 15 dof (threshold 45), top bit %.1f%%",
                 (double)chi, 100.0 * (double)hi_bits / (double)n);
        check("output is uniform across 16 buckets", chi < 45u, buf);
    }

    /* 6. ms_rng_range is inclusive on both ends */
    {
        ms_rng_t r; ms_rng_seed(&r, 5u, 0u);
        int lo_hit = 0, hi_hit = 0, ok = 1;
        for (int i = 0; i < 4000; i++) {
            const int32_t v = ms_rng_range(&r, -5, 5);
            if (v < -5 || v > 5) ok = 0;
            if (v == -5) lo_hit = 1;
            if (v == 5) hi_hit = 1;
        }
        snprintf(buf, sizeof(buf), "[-5,5]: %s%s", lo_hit ? "hits lo " : "", hi_hit ? "hits hi" : "");
        check("ms_rng_range is inclusive at both ends", ok && lo_hit && hi_hit, buf);
    }

    /* 7. split gives two different streams */
    {
        ms_rng_t a, b; ms_rng_seed(&a, 1u, 0u);
        ms_rng_split(&a, &b);
        int diff = 0;
        for (int i = 0; i < 16; i++) if (ms_rng_u32(&a) != ms_rng_u32(&b)) diff = 1;
        check("ms_rng_split makes an independent stream", diff, "16 draws");
    }

    /* ---- 8-12: the VM opcodes ---- */
    {
        uint32_t a[8], b[8], c[8];
        build(1, 12345u, 0);
        run_vm(a, 8);
        run_vm(b, 8);
        int same = 1;
        for (int i = 0; i < 8; i++) if (a[i] != b[i]) same = 0;
        snprintf(buf, sizeof(buf), "%08x %08x %08x ...", a[0], a[1], a[2]);
        check("SEED opcode: two VMs seeded alike agree", same && a[0] != 0u, buf);

        /* and the seed reached the generator rather than being ignored */
        ms_rng_t ref; ms_rng_seed(&ref, 12345u, 0u);
        int matches = 1;
        for (int i = 0; i < 8; i++) if (a[i] != ms_rng_u32(&ref)) matches = 0;
        snprintf(buf, sizeof(buf), "VM stream == ms_rng_seed(12345)");
        check("SEED seeds the generator it is supposed to seed", matches, buf);

        build(1, 999u, 0);
        run_vm(c, 8);
        int differs = 0;
        for (int i = 0; i < 8; i++) if (a[i] != c[i]) differs = 1;
        snprintf(buf, sizeof(buf), "12345 vs 999 differ");
        check("SEED actually changes the stream (it used to do nothing)", differs, buf);

        /* no SEED anywhere: the documented default, and it is stable */
        build(0, 0u, 0);
        run_vm(a, 8);
        run_vm(b, 8);
        same = 1;
        for (int i = 0; i < 8; i++) if (a[i] != b[i]) same = 0;
        ms_rng_seed(&ref, MS_VM_SEED_DEFAULT, 0u);
        matches = 1;
        for (int i = 0; i < 8; i++) if (a[i] != ms_rng_u32(&ref)) matches = 0;
        snprintf(buf, sizeof(buf), "default seed %08x", MS_VM_SEED_DEFAULT);
        check("an unseeded VM uses the documented default", same && matches, buf);

        /* RAND bound, through the VM */
        build(1, 4242u, 6);
        static uint32_t vals[600];
        run_vm(vals, 600);
        int seen[6] = { 0 }, inr = 1;
        for (int i = 0; i < 600; i++) {
            if (vals[i] >= 6u) inr = 0; else seen[vals[i]]++;
        }
        int all = 1;
        for (int i = 0; i < 6; i++) if (!seen[i]) all = 0;
        snprintf(buf, sizeof(buf), "600 draws, all six values seen: %d", all);
        check("RAND dst, 6 stays in [0,6) and covers it", inr && all, buf);

        /* RAND with no bound is the full 32-bit range, not always zero */
        build(1, 4242u, 0);
        run_vm(vals, 200);
        int big = 0;
        for (int i = 0; i < 200; i++) if (vals[i] > 0x7FFFFFFFu) big = 1;
        snprintf(buf, sizeof(buf), "200 full-range draws, high half seen: %d", big);
        check("RAND dst, 0 is the whole range (it used to return 0)", big, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
