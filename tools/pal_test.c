/* SPDX-License-Identifier: Apache-2.0 */
/* Palette cycling and per-plane palette swap (PLAT-036).
 *
 * Two things worth asserting, and one worth asserting very carefully:
 *   1. a cycle rotates exactly its range, at its own rate, and nothing else;
 *   2. a plane's shift moves every pixel of that plane to another bank;
 *   3. two cycles on two banks do not interfere, because a bank is the unit of
 *      ownership and the moment that is false, a waterfall animates the walls.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_pal.h"

static int fails, checks;
static char buf[220];

static void check(const char *name, int ok, const char *detail)
{
    checks++;
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

/* Palette entries are their own index, so a rotation is readable in a dump. */
static void fill(ms_ppu_t *ppu)
{
    memset(ppu, 0, sizeof *ppu);
    for (int i = 0; i < MS_PAL_ENTRIES; i++) {
        ppu->pal_bg[i] = (uint16_t)i;
        ppu->pal_spr[i] = (uint16_t)(0x100 + i);
    }
}

static int same(const uint16_t *a, int first, int last, const int *want)
{
    for (int i = first; i <= last; i++) if (a[i] != (uint16_t)want[i - first]) return 0;
    return 1;
}

int main(void)
{
    printf("ms_pal: cycling a bank, and moving a plane to another bank\n\n");
    ms_ppu_t ppu;

    /* 1. one rotation of one range ------------------------------------- */
    {
        fill(&ppu);
        ms_pal_rotate(&ppu, 0, 4, 7);
        const int want[4] = { 7, 4, 5, 6 };
        snprintf(buf, sizeof buf, "4..7 -> %u %u %u %u",
                 ppu.pal_bg[4], ppu.pal_bg[5], ppu.pal_bg[6], ppu.pal_bg[7]);
        check("a rotation moves the range forward and wraps", same(ppu.pal_bg, 4, 7, want), buf);
        check("... and touches nothing outside the range",
              ppu.pal_bg[3] == 3 && ppu.pal_bg[8] == 8, "neighbours intact");
    }

    /* 2. n rotations are a rotation by n --------------------------------- */
    {
        fill(&ppu);
        for (int i = 0; i < 4; i++) ms_pal_rotate(&ppu, 0, 4, 7);
        const int want[4] = { 4, 5, 6, 7 };
        check("four rotations of four entries is the identity", same(ppu.pal_bg, 4, 7, want),
              "period of the range, not of the game");
    }

    /* 3. the rate is frames, not calls ---------------------------------- */
    {
        fill(&ppu);
        ms_pal_cycle_t c;
        check("a cycle is configured", ms_pal_cycle_init(&c, 0, 100, 103, 3) == 0, "period 3");
        int rot = 0;
        for (int f = 0; f < 9; f++) rot += ms_pal_tick(&ppu, &c, 1);
        snprintf(buf, sizeof buf, "%d rotations in 9 frames at period 3", rot);
        check("period 3 rotates three times in nine frames", rot == 3, buf);
        /* start from a known palette: three rotations of four entries is not the
         * identity, and the check below is about the rate, not about the residue
         * of the check above. */
        fill(&ppu);
        ms_pal_cycle_t d;
        ms_pal_cycle_init(&d, 0, 100, 103, 1);
        ms_pal_tick(&ppu, &d, 1);
        check("a period-1 cycle advances on the very first frame", ppu.pal_bg[100] == 103,
              "entry 100 now holds 103");
    }

    /* 4. two banks, two cycles, no interference -------------------------- */
    {
        fill(&ppu);
        ms_pal_cycle_t c[2];
        ms_pal_cycle_init(&c[0], 0, 16, 19, 1);      /* background bank   */
        ms_pal_cycle_init(&c[1], 1, 16, 19, 2);      /* sprite bank       */
        for (int f = 0; f < 4; f++) ms_pal_tick(&ppu, c, 2);
        const int want_bg[4] = { 16, 17, 18, 19 };
        const int want_sp[4] = { 0x100 + 18, 0x100 + 19, 0x100 + 16, 0x100 + 17 };
        snprintf(buf, sizeof buf, "bg[16]=%u spr[16]=%u", ppu.pal_bg[16], ppu.pal_spr[16]);
        check("a bg cycle and a sprite cycle keep to their own banks",
              same(ppu.pal_bg, 16, 19, want_bg) && same(ppu.pal_spr, 16, 19, want_sp), buf);
    }

    /* 5. refusals ------------------------------------------------------- */
    {
        ms_pal_cycle_t c;
        const int a = ms_pal_cycle_init(&c, 0, 8, 8, 1);      /* one entry  */
        const int b = ms_pal_cycle_init(&c, 0, 9, 8, 1);      /* inverted   */
        const int d = ms_pal_cycle_init(&c, 2, 0, 8, 1);      /* no bank 2  */
        const int e = ms_pal_cycle_init(&c, 0, 250, 999, 1);  /* past 256   */
        snprintf(buf, sizeof buf, "single=%d inverted=%d bank2=%d past=%d", a, b, d, e);
        check("an empty, inverted, unknown or out-of-range cycle is refused",
              a == -1 && b == -1 && d == -1 && e == -1, buf);
        fill(&ppu);
        const int before = ppu.pal_bg[4];
        ms_pal_rotate(&ppu, 0, 4, 4);
        check("a one-entry rotation is a no-op, not a corruption",
              ppu.pal_bg[4] == before, "unchanged");
    }

    /* 6. per-plane palette swap ----------------------------------------- */
    {
        ms_bg_t bg;
        memset(&bg, 0, sizeof bg);
        bg.bpp = 4; bg.pal_slot = 0;
        const unsigned a = ms_bg_pal_index(&bg, 1, 3);
        bg.pal_slot = 2;
        const unsigned b = ms_bg_pal_index(&bg, 1, 3);
        snprintf(buf, sizeof buf, "slot1+shift0=%u slot1+shift2=%u", a, b);
        check("a plane's shift moves its tiles to another 16-colour bank",
              a == 1 * 16 + 3 && b == 3 * 16 + 3, buf);

        bg.bpp = 8; bg.pal_slot = 5;
        check("8bpp ignores the shift, because there is no bank to shift",
              ms_bg_pal_index(&bg, 0, 37) == 37, "index passed through");

        bg.bpp = 4; bg.pal_slot = 15;
        check("the bank wraps inside 16 slots rather than running off the table",
              ms_bg_pal_index(&bg, 3, 1) == 2 * 16 + 1, "3 + 15 = 18 & 0xF = 2");
    }

    /* 7. the manifest is the source ------------------------------------- */
    {
        const char *man =
            "title=Test\n"
            "cycle=0,240,247,6\n"
            "cycle=1,16,31,2\n"
            "# a comment, and a line that is not a cycle\n"
            "bg_pal=1,3\n"
            "bg_pal=0,7\n";
        ms_pal_cycle_t c[MS_PAL_MAX_CYCLES];
        uint8_t shift[MS_MAX_BG];
        const int n = ms_pal_declare(man, c, MS_PAL_MAX_CYCLES, shift, MS_MAX_BG);
        snprintf(buf, sizeof buf, "n=%d c0=%d,%d,%d,%d c1 bank=%d shift=%u,%u",
                 n, c[0].first, c[0].last, c[0].period, c[0].bank, c[1].bank,
                 shift[0], shift[1]);
        check("cycle= and bg_pal= lines configure the runtime",
              n == 2 && c[0].bank == 0 && c[0].first == 240 && c[0].last == 247 &&
              c[0].period == 6 && c[1].bank == 1 && c[1].period == 2 &&
              shift[0] == 7 && shift[1] == 3, buf);

        const char *bad = "cycle=0,9,8,1\ncycle=nonsense\ncycle=0,1,2\n";
        const int nb = ms_pal_declare(bad, c, MS_PAL_MAX_CYCLES, shift, MS_MAX_BG);
        check("a malformed or short cycle line is skipped, not fatal", nb == 0, "cart still plays");

        const char *many = "cycle=0,1,2,1\ncycle=0,3,4,1\ncycle=0,5,6,1\n";
        check("asking for more cycles than fit is a refusal, not an overflow",
              ms_pal_declare(many, c, 2, shift, MS_MAX_BG) == -1, "cap 2, three lines");
    }

    /* 8. determinism ----------------------------------------------------- */
    {
        ms_ppu_t a, b;
        fill(&a); fill(&b);
        ms_pal_cycle_t ca[2], cb[2];
        for (int i = 0; i < 2; i++) {
            ms_pal_cycle_init(&ca[i], 0, 32, 47, 3 + i);
            ms_pal_cycle_init(&cb[i], 0, 32, 47, 3 + i);
        }
        for (int f = 0; f < 60; f++) { ms_pal_tick(&a, ca, 2); ms_pal_tick(&b, cb, 2); }
        check("sixty frames of the same cycles land on the same palette",
              memcmp(a.pal_bg, b.pal_bg, sizeof a.pal_bg) == 0, "frame-counted, not timed");
    }

    printf("\n  %d checks, %d failures\n", checks, fails);
    if (!fails) printf("  all checks passed (0 failures)\n");
    return fails ? 1 : 0;
}
