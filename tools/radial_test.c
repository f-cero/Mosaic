/* SPDX-License-Identifier: Apache-2.0 */
/* ms_radial acceptance test (PLAT-063, docs/61). The encoder radial: a ring a
 * player turns with the knob and commits with its push, while the game runs. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_radial.h"
#include "mosaic/ms_game.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) fails++;
}

static uint8_t tiles[8 * 4 * 32];
static uint8_t sframes[8 * 8];
static ms_sheet_t sheet;
static uint8_t sprt[128];            /* a priority-0 sprite for the overlay test */
static uint16_t fb[320 * 240];

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

/* Read the 8 px cells at (col,row) as characters (builtin font: tile -> char). */
static int read_cells(const ms_text_t *t, int col_, int row, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < cap - 1 && col_ + i < (int)MS_TEXT_COLS; i++) {
        int tile = t->map[(unsigned)row * MS_TEXT_MAP_W + (unsigned)(col_ + i)] & MS_TEXT_TILE_MASK;
        if (!tile) break;
        if (tile >= 96) tile -= 96;
        out[n++] = (char)(tile + 32);
    }
    out[n] = 0;
    return n;
}

static void make_sheet(void)
{
    memset(tiles, 0, sizeof tiles);
    sheet.tiles = tiles; sheet.n_tiles = 32; sheet.n_frames = 8;
    sheet.bpp = 4; sheet.spr1 = 0; sheet.n_pal = 0; sheet.pal = NULL;
    for (int i = 0; i < 8; i++) {
        uint8_t *f = sframes + i * 8;                    /* SPR2 frame: tile_base u16, wt, ht, px, py, flags, res */
        f[0] = (uint8_t)(i * 4); f[1] = 0; f[2] = 2; f[3] = 2;     /* 16x16: 2x2 tiles at tile i*4 */
        f[4] = 0; f[5] = 0; f[6] = 0; f[7] = 0;
    }
    sheet.frames_raw = sframes;
}

int main(void)
{
    printf("ms_radial (PLAT-063)\n");
    make_sheet();

    /* 1. the `radial=` record -------------------------------------------------- */
    {
        ms_radial_cfg_t c;
        const int rc = ms_radial_cfg_parse(&c, "frames=4,5,6,7 sheet=1 radius=40 hipal=2 detents=2 idle=30 cx=100 cy=80");
        snprintf(buf, sizeof buf, "rc %d: n %d frames %d,%d,%d,%d sheet %d radius %d hipal %d detents %d idle %d cx %d cy %d",
                 rc, c.n, c.frames[0], c.frames[1], c.frames[2], c.frames[3], c.sheet, c.radius,
                 c.hipal, c.detents, c.idle_frames, c.cx, c.cy);
        check("radial= sets every key it names",
              rc == 0 && c.n == 4 && c.frames[0] == 4 && c.frames[3] == 7 && c.sheet == 1 &&
              c.radius == 40 && c.hipal == 2 && c.detents == 2 && c.idle_frames == 30 &&
              c.cx == 100 && c.cy == 80, buf);

        const int prc = ms_radial_cfg_parse(&c, "frames=0,1,2");
        snprintf(buf, sizeof buf, "rc %d: n %d radius %d hipal %d detents %d idle %d cx %d",
                 prc, c.n, c.radius, c.hipal, c.detents, c.idle_frames, c.cx);
        check("radial= with just frames keeps the defaults (radius 56, hipal 1, idle 45, centre)",
              prc == 0 && c.n == 3 && c.radius == 56 && c.hipal == 1 && c.detents == 1 &&
              c.idle_frames == 45 && c.cx == -1 && c.cy == -1, buf);

        ms_radial_cfg_t keep; ms_radial_defaults(&keep); keep.radius = 33;
        const ms_radial_cfg_t before = keep;
        const int b1 = ms_radial_cfg_parse(&keep, "radius=40");
        snprintf(buf, sizeof buf, "rc %d radius still %d", b1, keep.radius);
        check("radial= without frames= is refused and changes nothing", b1 < 0 && keep.radius == before.radius, buf);

        const int b2 = ms_radial_cfg_parse(&keep, "frames=1,2,3 wobble=4");
        snprintf(buf, sizeof buf, "rc %d", b2);
        check("radial= refuses an unknown key", b2 < 0 && keep.radius == before.radius, buf);

        char big[200]; int o = snprintf(big, sizeof big, "frames=0");
        for (int i = 1; i < 25; i++) o += snprintf(big + o, sizeof big - (size_t)o, ",%d", i % 8);
        const int b3 = ms_radial_cfg_parse(&keep, big);
        snprintf(buf, sizeof buf, "rc %d (25 frames)", b3);
        check("radial= refuses more than 24 entries", b3 < 0, buf);

        const int b4 = ms_radial_cfg_parse(&keep, "frames=1,x");
        const int b5 = ms_radial_cfg_parse(&keep, "frames=1,2 detents=0");
        snprintf(buf, sizeof buf, "junk rc %d, detents=0 rc %d", b4, b5);
        check("radial= refuses junk in the frame list and a zero detent step", b4 < 0 && b5 < 0, buf);
    }

    /* 2. the ring: open, turn, wrap ------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7");
        ms_radial_t r; ms_radial_init(&r);
        const int lit = ms_radial_open(&r, &c, 0);
        snprintf(buf, sizeof buf, "open -> lit %d, n %d", lit, r.n);
        check("open lights the start entry", lit == 0 && r.open == 1 && r.n == 8 && ms_radial_lit(&r) == 0, buf);

        const int s1 = ms_radial_step(&r, &c, 1, 0);
        const int s2 = ms_radial_step(&r, &c, 0, 0);
        snprintf(buf, sizeof buf, "one detent -> %d, then still -> %d (lit %d)", s1, s2, ms_radial_lit(&r));
        check("one detent moves one entry", s1 == MS_RADIAL_OPEN && s2 == MS_RADIAL_OPEN && ms_radial_lit(&r) == 1, buf);

        ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, -1, 0);
        snprintf(buf, sizeof buf, "from 0, one left -> lit %d (want 7)", ms_radial_lit(&r));
        check("turning left from the top wraps to the last entry", ms_radial_lit(&r) == 7, buf);

        ms_radial_step(&r, &c, 1, 0);
        ms_radial_step(&r, &c, 1, 0);
        snprintf(buf, sizeof buf, "right twice from 7 -> lit %d (want 1)", ms_radial_lit(&r));
        check("turning right from the last entry wraps to 0", ms_radial_lit(&r) == 1, buf);

        ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, 3, 0);
        snprintf(buf, sizeof buf, "delta 3 -> lit %d (want 3)", ms_radial_lit(&r));
        check("a flick of three detents moves three entries", ms_radial_lit(&r) == 3, buf);
    }

    /* 3. detents per entry ------------------------------------------------------ */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3 detents=2");
        ms_radial_t r; ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, 1, 0);
        const int a = ms_radial_lit(&r);
        ms_radial_step(&r, &c, 1, 0);
        const int b = ms_radial_lit(&r);
        ms_radial_step(&r, &c, -2, 0);
        const int d = ms_radial_lit(&r);
        snprintf(buf, sizeof buf, "after 1 detent lit %d, after 2 lit %d, after -2 lit %d", a, b, d);
        check("detents=2 needs two clicks per entry and keeps the leftover", a == 0 && b == 1 && d == 0, buf);
    }

    /* 4. commit ----------------------------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7");
        ms_radial_t r; ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        /* the opening frame has the knob down: that press must not commit */
        const int p0 = ms_radial_step(&r, &c, 0, 1);
        const int p0b = ms_radial_step(&r, &c, 0, 1);           /* still held */
        const int up = ms_radial_step(&r, &c, 0, 0);            /* let go */
        ms_radial_step(&r, &c, 1, 0); ms_radial_step(&r, &c, 1, 0);   /* lit 2 */
        const int commit = ms_radial_step(&r, &c, 0, 1);
        const int after = ms_radial_step(&r, &c, 0, 1);
        snprintf(buf, sizeof buf, "opening press -> %d/%d, release -> %d, press -> %d, after -> %d",
                 p0, p0b, up, commit, after);
        check("the opening press never commits; a later press commits the lit entry",
              p0 == MS_RADIAL_OPEN && p0b == MS_RADIAL_OPEN && up == MS_RADIAL_OPEN &&
              commit == 2 && r.open == 0 && after == MS_RADIAL_CLOSED, buf);

        const int resumed = ms_radial_open(&r, &c, -1);
        snprintf(buf, sizeof buf, "reopen with start<0 -> lit %d (want last 2)", resumed);
        check("the next open resumes at the last committed entry", resumed == 2 && ms_radial_lit(&r) == 2, buf);

        ms_radial_open(&r, &c, 0);
        const int forced = ms_radial_lit(&r);
        snprintf(buf, sizeof buf, "explicit start=0 -> lit %d", forced);
        check("start= overrides the remembered entry", forced == 0, buf);
    }

    /* 5. the still clock -------------------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7");
        ms_radial_t r; ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, 1, 0); ms_radial_step(&r, &c, 1, 0);   /* lit 2, idle 0 */
        int still = 0, committed = MS_RADIAL_OPEN, at = -1;
        for (int f = 1; f <= 60; f++) {
            const int res = ms_radial_step(&r, &c, 0, 0);
            if (res == MS_RADIAL_OPEN) still++;
            else { committed = res; at = f; break; }
        }
        snprintf(buf, sizeof buf, "lit %d committed after %d still frames (want 2 at 45)", committed, at);
        check("a flick and let go commits the lit entry after 45 still frames", committed == 2 && at == 45 && still == 44, buf);

        /* moving resets the clock */
        ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, 1, 0);
        int res = MS_RADIAL_OPEN;
        for (int f = 0; f < 30; f++) res = ms_radial_step(&r, &c, 0, 0);
        if (res == MS_RADIAL_OPEN) ms_radial_step(&r, &c, 1, 0);       /* move at 30: resets */
        int after_move = -1;
        for (int f = 1; f <= 50; f++) { const int x = ms_radial_step(&r, &c, 0, 0); if (x != MS_RADIAL_OPEN) { after_move = f; break; } }
        snprintf(buf, sizeof buf, "still %d after the second move (want 45)", after_move);
        check("turning the knob resets the still clock", after_move == 45, buf);

        /* a held knob never times out: the ring opens on the press and the knob
         * stays down (push=1 every frame) — that press is the opening one, so it
         * neither commits nor lets the still clock run */
        ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        int held_open = 1;
        for (int f = 0; f < 120; f++) if (ms_radial_step(&r, &c, 0, 1) != MS_RADIAL_OPEN) held_open = 0;
        snprintf(buf, sizeof buf, "120 frames held: %s", held_open ? "still open" : "committed early");
        check("a player holding the knob down is never timed out", held_open == 1, buf);
        ms_radial_step(&r, &c, 0, 0);                                   /* release: idle 1, commit armed */
        int rel_at = -1;
        for (int f = 1; f <= 60; f++) if (ms_radial_step(&r, &c, 0, 0) != MS_RADIAL_OPEN) { rel_at = f; break; }
        snprintf(buf, sizeof buf, "committed %d frames after release (want 44: 45 since the release frame)", rel_at);
        check("the still clock starts when the knob is let go", rel_at == 44, buf);

        /* idle=0 turns the auto-commit off: only a press commits */
        ms_radial_cfg_t ci; ms_radial_cfg_parse(&ci, "frames=0,1,2,3 idle=0");
        ms_radial_init(&r); ms_radial_open(&r, &ci, 0);
        int stayed = 1;
        for (int f = 0; f < 300; f++) if (ms_radial_step(&r, &ci, 0, 0) != MS_RADIAL_OPEN) stayed = 0;
        snprintf(buf, sizeof buf, "idle=0: 300 still frames -> %s", stayed ? "still open" : "committed");
        check("idle=0 leaves the ring up until a press commits it", stayed == 1 && r.open == 1, buf);
    }

    /* 6. the 1.5 s budget -------------------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7");
        ms_radial_t r; ms_radial_init(&r);
        int frame = 0, committed = MS_RADIAL_OPEN;
        ms_radial_open(&r, &c, 0);
        for (frame = 1; frame <= 120; frame++) {
            const int16_t d = (frame >= 2 && frame <= 4) ? 1 : 0;       /* three clicks, 50 ms apart */
            committed = ms_radial_step(&r, &c, d, 0);
            if (committed >= 0) break;
        }
        snprintf(buf, sizeof buf, "open -> committed entry %d at frame %d (%.2f s)", committed, frame, frame / 60.0);
        check("open, three clicks and let go commits in under 1.5 s (90 frames)", committed == 3 && frame <= 90, buf);
    }

    /* 7. determinism ------------------------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7");
        ms_radial_t a, b; ms_radial_init(&a); ms_radial_init(&b);
        ms_radial_open(&a, &c, 0); ms_radial_open(&b, &c, 0);
        int diff = 0, last = 0;
        for (int f = 0; f < 200; f++) {
            const int16_t d = (int16_t)((f % 7) - 3);
            const uint8_t p = (uint8_t)(f >= 60 && f < 70);
            const int ra = ms_radial_step(&a, &c, d, p), rb = ms_radial_step(&b, &c, d, p);
            if (ra != rb || ms_radial_lit(&a) != ms_radial_lit(&b)) diff++;
            last = ra;
            if (ra >= 0) ms_radial_open(&a, &c, -1), ms_radial_open(&b, &c, -1);
        }
        snprintf(buf, sizeof buf, "%d of 200 frames differ (last result %d)", diff, last);
        check("two rings fed the same knob agree on every frame", diff == 0, buf);
    }

    /* 8. geometry ---------------------------------------------------------------- */
    {
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3,4,5,6,7 radius=56");
        int16_t x, y;
        ms_radial_xy(&c, 0, 320, 240, &x, &y); const int x0 = x, y0 = y;
        ms_radial_xy(&c, 2, 320, 240, &x, &y); const int x2 = x, y2 = y;
        ms_radial_xy(&c, 4, 320, 240, &x, &y); const int x4 = x, y4 = y;
        ms_radial_xy(&c, 6, 320, 240, &x, &y); const int x6 = x, y6 = y;
        snprintf(buf, sizeof buf, "0=(%d,%d) 2=(%d,%d) 4=(%d,%d) 6=(%d,%d)", x0, y0, x2, y2, x4, y4, x6, y6);
        check("entry 0 is at the top, clockwise: right, bottom, left",
              x0 == 160 && y0 == 64 && x2 == 216 && y2 == 120 && x4 == 160 && y4 == 176 && x6 == 104 && y6 == 120, buf);
        const int bad = ms_radial_xy(&c, 8, 320, 240, &x, &y);
        snprintf(buf, sizeof buf, "index 8 of 8 -> rc %d", bad);
        check("ms_radial_xy refuses an index that is not on the ring", bad < 0, buf);
    }

    /* 9. the ring drawn into OAM -------------------------------------------------- */
    {
        ms_ppu_t ppu; ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        ms_radial_cfg_t c; ms_radial_cfg_parse(&c, "frames=0,1,2,3 radius=56");
        ms_radial_t r; ms_radial_init(&r); ms_radial_open(&r, &c, 0);
        ms_radial_step(&r, &c, 1, 0);                               /* lit 1 */
        ms_radial_draw(&ppu, &r, &c, &sheet);
        snprintf(buf, sizeof buf, "oam_count %u; [0] (%d,%d) pal %u; [1] (%d,%d) pal %u; [2] (%d,%d)",
                 (unsigned)ppu.oam_count, ppu.oam[0].x, ppu.oam[0].y, (unsigned)ppu.oam[0].pal_slot,
                 ppu.oam[1].x, ppu.oam[1].y, (unsigned)ppu.oam[1].pal_slot, ppu.oam[2].x, ppu.oam[2].y);
        check("four entries draw four 16x16 sprites centred on the ring",
              ppu.oam_count == 4 && ppu.oam[0].x == 152 && ppu.oam[0].y == 56 &&
              ppu.oam[2].x == 152 && ppu.oam[2].y == 168 && ppu.oam[0].w == 16 && ppu.oam[0].h == 16, buf);
        check("the lit entry carries the highlight palette slot, the rest none",
              ppu.oam[1].pal_slot == 1 && ppu.oam[0].pal_slot == 0 && ppu.oam[2].pal_slot == 0, buf);
        snprintf(buf, sizeof buf, "[1].tiles - tiles = %ld (want 128: frame 1, 4 tiles of 32 B)",
                 (long)(ppu.oam[1].tiles - sheet.tiles));
        check("each entry draws its own frame from the sheet", ppu.oam[1].tiles == sheet.tiles + 128, buf);

        ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        r.open = 0;
        ms_radial_draw(&ppu, &r, &c, &sheet);
        snprintf(buf, sizeof buf, "closed ring drew %u sprites", (unsigned)ppu.oam_count);
        check("a closed ring draws nothing", ppu.oam_count == 0, buf);
    }

    /* 10. the opcode seam: a cart opens and steps the ring (PLAT-063) -------- */
    {
        static ms_game_t gm;
        memset(&gm, 0, sizeof gm);
        ms_radial_cfg_parse(&gm.rad_cfg, "frames=0,1,2,3");
        ms_radial_init(&gm.rad);

        /* A: RADOPN r0, start=0 ; RET */
        uint8_t a[32 + 8 + 32];
        memset(a, 0, sizeof a);
        ms_wr32(a, MS_PROG_MAGIC); ms_wr32(a + 4, 1);
        ms_wr32(a + 8, 8); ms_wr32(a + 12, 32 + 8);
        ms_wr16(a + 16, 1);
        a[32] = MSOP_RADOPN; a[33] = 0; a[34] = 0; a[35] = 0;
        a[36] = MSOP_RET;
        ms_wr16(a + 32 + 8 + 0, 0xFFFF); ms_wr16(a + 32 + 8 + 2, 0);
        memcpy(a + 32 + 8 + 16, "rad", 3);
        ms_program_t pr; ms_vm_t vm;
        const int arc = ms_program_parse(&pr, a, sizeof a);
        ms_vm_init(&vm, &pr, &gm);
        ms_input_t in; memset(&in, 0, sizeof in);
        ms_vm_update(&vm, &in);
        const int32_t opened = (int32_t)vm.ents[0].reg[0];
        snprintf(buf, sizeof buf, "parse %d; RADOPN -> %d, ring open %d, n %d", arc, (int)opened, gm.rad.open, gm.rad_cfg.n);
        check("RADOPN opens the cart's ring and returns the lit entry",
              arc == 0 && opened == 0 && gm.rad.open == 1 && gm.rad_cfg.n == 4, buf);

        /* B: RADSTP r0 ; RADIDX r1 ; RET — over a ring opened by hand */
        ms_radial_init(&gm.rad);
        ms_radial_open(&gm.rad, &gm.rad_cfg, 0);
        uint8_t b[32 + 12 + 32];
        memset(b, 0, sizeof b);
        ms_wr32(b, MS_PROG_MAGIC); ms_wr32(b + 4, 1);
        ms_wr32(b + 8, 12); ms_wr32(b + 12, 32 + 12);
        ms_wr16(b + 16, 1);
        b[32] = MSOP_RADSTP; b[33] = 0; b[36] = MSOP_RADIDX; b[37] = 1; b[40] = MSOP_RET;
        ms_wr16(b + 32 + 12 + 0, 0xFFFF); ms_wr16(b + 32 + 12 + 2, 0);
        memcpy(b + 32 + 12 + 16, "rad", 3);
        const int brc = ms_program_parse(&pr, b, sizeof b);
        ms_vm_init(&vm, &pr, &gm);
        memset(&in, 0, sizeof in); in.enc_delta = 1;            /* one detent, knob up */
        ms_vm_update(&vm, &in);
        const int32_t s1 = (int32_t)vm.ents[0].reg[0], i1 = (int32_t)vm.ents[0].reg[1];
        memset(&in, 0, sizeof in); in.enc_push = 1;             /* press: commit lit 1 */
        ms_vm_update(&vm, &in);
        const int32_t s2 = (int32_t)vm.ents[0].reg[0];
        ms_vm_update(&vm, &in);                                 /* still closed */
        const int32_t s3 = (int32_t)vm.ents[0].reg[0];
        snprintf(buf, sizeof buf, "parse %d; detent -> %d (lit %d), push -> %d, after -> %d", brc, (int)s1, (int)i1, (int)s2, (int)s3);
        check("RADSTP returns -1 while lit, the committed index on a push, then -2",
              brc == 0 && s1 == MS_RADIAL_OPEN && i1 == 1 && s2 == 1 && s3 == MS_RADIAL_CLOSED && gm.rad.open == 0, buf);
    }

    /* ---- PLAT-063 labels: the record, the layout, the overlay plane --------- */
    {
        ms_radial_cfg_t c;
        const int rc = ms_radial_cfg_parse(&c, "frames=0,1,2 labels=ALPHA,BETA,GAMMA lslot=4");
        snprintf(buf, sizeof buf, "rc %d: n_labels %d '%s' '%s' '%s' lslot %d", rc, c.n_labels,
                 c.labels[0], c.labels[1], c.labels[2], c.lslot);
        check("labels= sets one label per entry and lslot= the palette slot",
              rc == 0 && c.n_labels == 3 && !strcmp(c.labels[0], "ALPHA") && !strcmp(c.labels[1], "BETA") &&
              !strcmp(c.labels[2], "GAMMA") && c.lslot == 4, buf);

        const int r1 = ms_radial_cfg_parse(&c, "frames=0,1,2 labels=ONE");
        const int r2 = ms_radial_cfg_parse(&c, "frames=0,1 labels=A,B,C");
        const int r3 = ms_radial_cfg_parse(&c, "frames=0 labels=ABCDEFGHIJKLMNOP");
        const int r4 = ms_radial_cfg_parse(&c, "frames=0 labels=A\x7f" "B");
        const int r5 = ms_radial_cfg_parse(&c, "frames=0,1 labels=A lslot=7");
        const int r6 = ms_radial_cfg_parse(&c, "frames=0,1 labels=,B");
        snprintf(buf, sizeof buf, "fewer %d, too many %d, too long %d, bad char %d, lslot 7 %d, empty first %d ('%s' '%s')",
                 r1, r2, r3, r4, r5, r6, r6 == 0 ? c.labels[0] : "?", r6 == 0 ? c.labels[1] : "?");
        check("labels=: fewer ok, empty item ok; too many / >15 chars / non-printable / lslot 7 refused",
              r1 == 0 && c.n == 2 && c.labels[0][0] == 0 && !strcmp(c.labels[1], "B") &&
              r2 == -1 && r3 == -1 && r4 == -1 && r5 == -1 && r6 == 0, buf);
    }
    {
        ms_radial_cfg_t c;
        ms_radial_cfg_parse(&c, "frames=0,1,2,3 labels=NORTH,EAST,SOUTH,WEST radius=56 lslot=2");
        ms_radial_t r; ms_radial_init(&r);
        ms_radial_open(&r, &c, 1);                     /* lit = EAST */
        ms_text_t lt; ms_text_init(&lt);
        const int wrote = ms_radial_labels(&lt, &r, &c, &sheet, 320, 240);
        int wt = 0, tt = 0, wn = 0, tn = 0;
        ms_font_glyph(&ms_font_builtin, 0, 1, 'E', &wt, &tt);   /* shadow, 8 px, 1 cell */
        ms_font_glyph(&ms_font_builtin, 0, 1, 'N', &wn, &tn);
        const uint16_t east = lt.map[16u * MS_TEXT_MAP_W + 25u];
        const uint16_t north = lt.map[9u * MS_TEXT_MAP_W + 17u];
        snprintf(buf, sizeof buf, "wrote %d; EAST %#06x (want %#06x), NORTH %#06x (want %#06x), face %d shadow %d",
                 wrote, east, (unsigned)(tt | (3u << MS_TEXT_SLOT_SHIFT)), north,
                 (unsigned)(tn | (2u << MS_TEXT_SLOT_SHIFT)), lt.face, lt.shadow);
        check("labels: 4 written at 8 px shadow; centred under the icons; lit entry in slot lslot+1",
              wrote == 4 && lt.enabled == 1 && lt.face == 0 && lt.shadow == 1 &&
              east == (uint16_t)(tt | (3u << MS_TEXT_SLOT_SHIFT)) &&
              north == (uint16_t)(tn | (2u << MS_TEXT_SLOT_SHIFT)), buf);
    }
    {
        ms_radial_cfg_t c;
        ms_radial_cfg_parse(&c, "frames=0,1,2,3 labels=NORTH cx=4 cy=4 radius=8");
        ms_radial_t r; ms_radial_init(&r);
        ms_radial_open(&r, &c, 0);
        ms_text_t lt; ms_text_init(&lt);
        const int wrote = ms_radial_labels(&lt, &r, &c, &sheet, 320, 240);
        char a[8], b[8];
        read_cells(&lt, 0, 0, a, sizeof a);
        read_cells(&lt, 0, 1, b, sizeof b);
        snprintf(buf, sizeof buf, "wrote %d, row0 '%s', row1 '%s' (want '' = no wrap)", wrote, a, b);
        check("a label at the edge is clamped to column 0 and never wraps to the next row",
              wrote == 1 && !strcmp(a, "NORTH") && b[0] == 0, buf);

        ms_radial_step(&r, &c, 0, 0);                  /* release arms the push */
        const int committed = ms_radial_step(&r, &c, 0, 1);
        const int wrote2 = ms_radial_labels(&lt, &r, &c, &sheet, 320, 240);
        snprintf(buf, sizeof buf, "committed %d, wrote %d, enabled %d, cell %u", committed, wrote2, lt.enabled, lt.map[0]);
        check("a closed ring writes no labels and leaves the plane off",
              committed == 0 && wrote2 == 0 && lt.enabled == 0 && lt.map[0] == 0, buf);
    }
    {
        ms_ppu_t ppu; ms_ppu_reset(&ppu, MS_MODE_TEXT, 320, 240);
        ppu.fx.backdrop = col(2, 2, 6);
        ppu.pal_bg[1] = col(31, 31, 31);               /* slot 0: the cart's text ink */
        ppu.pal_bg[2 * 4 + 1] = col(0, 31, 0); ppu.pal_bg[2 * 4 + 2] = col(0, 0, 0);    /* slot 2: normal labels */
        ppu.pal_bg[3 * 4 + 1] = col(31, 31, 0); ppu.pal_bg[3 * 4 + 2] = col(0, 0, 0);   /* slot 3: the lit label */
        ppu.pal_spr[1] = col(31, 0, 31);               /* a sprite under the label */
        memset(sprt, 0x11, sizeof sprt);

        ms_text_t ct; ms_text_init(&ct); ms_text_bind(&ppu, &ct);
        ms_text_set_shadow(&ct, 0);
        ms_text_puts(&ct, "HUD");                      /* the cart's own plane */
        ms_text_sync(&ppu, &ct);

        ms_radial_cfg_t c;
        ms_radial_cfg_parse(&c, "frames=0,1,2,3 labels=NORTH,EAST,SOUTH,WEST radius=56 lslot=2");
        ms_radial_t r; ms_radial_init(&r); ms_radial_open(&r, &c, 1);
        ms_text_t lt; ms_text_init(&lt); ms_text_bind_overlay(&ppu, &lt);
        const int wrote = ms_radial_labels(&lt, &r, &c, &sheet, 320, 240);
        ms_text_sync_overlay(&ppu, &lt);
        /* a priority-0 sprite sitting on the lit label's first cell (lit slot -> it loses) */
        ppu.oam_count = 1;
        memset(&ppu.oam[0], 0, sizeof ppu.oam[0]);
        ppu.oam[0].x = 200; ppu.oam[0].y = 128; ppu.oam[0].w = 32; ppu.oam[0].h = 8;
        ppu.oam[0].bpp = 4; ppu.oam[0].tiles = sprt; ppu.oam[0].priority = 0; ppu.oam[0].affine = -1;
        ms_ppu_render(&ppu, fb);

        int wt = 0, tt = 0, bad = 0, lit_ink = 0;
        ms_font_glyph(&ms_font_builtin, 0, 1, 'E', &wt, &tt);
        const uint8_t *tb = ms_font_tile_base(&ms_font_builtin) + (size_t)tt * 16u;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int v = (tb[y * 2 + (x >> 2)] >> ((x & 3) * 2)) & 3;
            const uint16_t want = v == 1 ? ppu.pal_bg[3 * 4 + 1] : v == 2 ? ppu.pal_bg[3 * 4 + 2] : ppu.pal_spr[1];
            if (fb[(128 + y) * 320 + 200 + x] != want) bad++;
            if (v == 1) lit_ink++;
        }
        snprintf(buf, sizeof buf, "wrote %d; %d mismatches vs (label ink/shadow, else sprite), %d ink pixels", wrote, bad, lit_ink);
        check("overlay plane: the lit label draws over a priority-0 sprite, transparent pixels show it",
              wrote == 4 && bad == 0 && lit_ink > 0, buf);

        int wh = 0, th = 0, hud_bad = 0, hud_ink = 0;
        ms_font_glyph(&ms_font_builtin, 0, 0, 'H', &wh, &th);
        const uint8_t *hb = ms_font_tile_base(&ms_font_builtin) + (size_t)th * 16u;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            const int v = (hb[y * 2 + (x >> 2)] >> ((x & 3) * 2)) & 3;
            if (v == 1) { hud_ink++; if (fb[y * 320 + x] != ppu.pal_bg[1]) hud_bad++; }
        }
        snprintf(buf, sizeof buf, "cart 'HUD' first glyph: %d ink pixels, %d not slot 0, cell %u (want %d)",
                 hud_ink, hud_bad, (unsigned)ct.map[0], th);
        check("the cart's own text plane renders unchanged while the ring's labels are up",
              hud_ink > 0 && hud_bad == 0 && ct.map[0] == (uint16_t)th, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
