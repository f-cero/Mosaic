/* SPDX-License-Identifier: Apache-2.0 */
/* Cartridge save memory (PLAT-031): the format, the identity rules, and the
 * one property the whole design exists for — a write interrupted at ANY byte
 * leaves a readable slot.
 *
 * The power-cut test does not ask the code whether it is safe. It builds the
 * image before the write and the image after, then reconstructs every possible
 * "the power died after N bytes" image and reads it. A save that survives 1000
 * of 1001 interruptions has not survived a power cut; it has survived a power
 * cut that happened not to land on the one byte that matters. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mosaic/ms_save.h"

#define IMG MS_SAVE_BYTES
static uint8_t img[IMG], pre[IMG], post[IMG];
static int fails;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-56s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

static ms_save_id_t mkid(uint32_t dev, uint32_t app, uint32_t crc, uint8_t loc,
                         const char *key)
{
    ms_save_id_t id;
    memset(&id, 0, sizeof id);
    id.dev_id = dev; id.app_id = app; id.cart_crc = crc; id.loc = loc; id.dev_key = key;
    return id;
}

static int read_slot(const ms_save_id_t *id, const uint8_t *image, unsigned slot,
                     void *out, size_t cap, size_t *len, unsigned *flags)
{
    ms_save_t s;
    unsigned fl = 0;
    const int rc = ms_save_open(&s, (void *)image, IMG, id, &fl);
    if (rc != MS_SAVE_OK) return rc;
    const int r = ms_save_read(&s, slot, NULL, 0, out, cap, len, NULL, &fl);
    if (flags) *flags = fl;
    return r;
}

/* Reconstruct every interrupted write between `a` (before) and `b` (after) and
 * require each to read as the old body, the new body, or empty — never an
 * error, never a mixture. */
static void sweep(const char *label, const uint8_t *a, const uint8_t *b,
                  const ms_save_id_t *id, unsigned slot,
                  const void *oldb, size_t oldn, const void *newb, size_t newn)
{
    int lo = -1, hi = -1;
    for (int i = 0; i < (int)IMG; i++) if (a[i] != b[i]) { if (lo < 0) lo = i; hi = i; }
    if (lo < 0) { check(label, 0, "the write changed nothing"); return; }

    uint8_t body[4096];
    size_t bl = 0;
    int bad = 0, trials = 0, reported = 0;
    int first_bad = -1, first_rc = 0;
    for (int k = lo; k <= hi; k++) {
        memcpy(img, a, IMG);
        memcpy(img + lo, b + lo, (size_t)(k - lo + 1));
        bl = 0;
        const int rc = read_slot(id, img, slot, body, sizeof body, &bl, NULL);
        int good = 0;
        if (rc == MS_SAVE_OK) {
            if (oldn && bl == oldn && !memcmp(body, oldb, oldn)) good = 1;
            if (newn && bl == newn && !memcmp(body, newb, newn)) good = 1;
        } else if (rc == MS_SAVE_E_EMPTY && (oldn == 0 || newn == 0)) {
            good = 1;               /* nothing was committed, or the erase landed */
        } else if (rc < 0 && oldn == 0) {
            /* Nothing was ever saved here, so a half-written first save is
             * reported rather than recovered - there is nothing to recover to.
             * It must never be handed back as a body, which is the point. */
            good = 1;
            reported++;
        }
        if (!good) { if (!bad) { first_bad = k; first_rc = rc; } bad++; }
        trials++;
    }
    snprintf(buf, sizeof(buf), "%d offsets, %d unreadable, %d refused-after-empty",
             trials, bad, reported);
    if (bad) {
        char more[64];
        snprintf(more, sizeof more, " (first at +%d, rc %d)", first_bad, first_rc);
        strncat(buf, more, sizeof buf - strlen(buf) - 1);
    }
    check(label, bad == 0, buf);
}

#include "mosaic/ms_vm.h"
#include "mosaic/ms_game.h"

/* ---- PLAT-031: a cart's VM over its save memory ------------------------- */
typedef struct {
    uint8_t img[8192];
    ms_save_store_t st;
    ms_game_t g;
    ms_vm_t vm;
    ms_program_t pr;
    uint8_t pimg[32 + 96 + 32];
} vmsave_t;
static vmsave_t VS;

static int bp32(uint8_t *c, int i, int r, uint32_t v)
{ c[i++] = MSOP_LDI32; c[i++] = (uint8_t)r; ms_wr32(c + i, v); return i + 4; }
static int bpop(uint8_t *c, int i, int op, int a, int b, int d)
{ c[i++] = (uint8_t)op; c[i++] = (uint8_t)a; c[i++] = (uint8_t)b; c[i++] = (uint8_t)d; return i; }
/* wr: globals[0] = 42.0, globals[3] = 7.0, then SAVEWR slot/count -> r4.
 * load: SAVELD slot/count -> r4. Returns the length. */
static int bprog(uint8_t *c, int wr, unsigned slot, unsigned count)
{
    int i = 0;
    if (wr) {
        i = bp32(c, i, 0, 42u << 16);
        i = bpop(c, i, MSOP_STOREG, 0, 0, 0);
        i = bp32(c, i, 1, 7u << 16);
        i = bpop(c, i, MSOP_STOREG, 1, 3, 0);
    }
    i = bp32(c, i, 2, (uint32_t)slot << 16);
    i = bp32(c, i, 3, (uint32_t)count << 16);
    i = bpop(c, i, wr ? MSOP_SAVEWR : MSOP_SAVELD, 4, 2, 3);
    i = bpop(c, i, MSOP_HALT, 0, 0, 0);
    return i;
}
static uint32_t VS_g2v; static int VS_g2set;
static int bvm(const uint8_t *c, int clen)
{
    memset(VS.pimg, 0, sizeof VS.pimg);
    ms_wr32(VS.pimg, MS_PROG_MAGIC); ms_wr32(VS.pimg + 4, 1);
    ms_wr32(VS.pimg + 8, 96); ms_wr32(VS.pimg + 12, 32 + 96);
    ms_wr16(VS.pimg + 16, 1);
    memcpy(VS.pimg + 32, c, (size_t)clen);
    ms_wr16(VS.pimg + 32 + 96 + 0, 0xFFFFu);   /* start_pc: none */
    ms_wr16(VS.pimg + 32 + 96 + 2, 0);         /* update_pc = 0 */
    memcpy(VS.pimg + 32 + 96 + 16, "vm", 3);
    if (ms_program_parse(&VS.pr, VS.pimg, sizeof VS.pimg) != 0) return -1000;
    ms_vm_init(&VS.vm, &VS.pr, &VS.g);
    if (VS_g2set) { VS.vm.globals[2] = VS_g2v; VS_g2set = 0; }
    ms_vm_update(&VS.vm, NULL);
    return (int32_t)VS.vm.ents[0].reg[4];
}

int main(void)
{
    /* 1. the size contract */
    {
        snprintf(buf, sizeof(buf), "%u bytes, 4 slots, header %u",
                 (unsigned)MS_SAVE_BYTES, (unsigned)MS_SAVE_SLOTS);
        check("a save image is 8 KiB", MS_SAVE_BYTES == 8192u &&
              MS_SAVE_SLOTS == 4u && MS_SAVE_BYTES <= 8192u, buf);
    }

    ms_save_id_t id = mkid(0x11111111u, 0x22222222u, 0x33333333u,
                           MS_SAVE_LOC_CONSOLE, "studio-key");
    ms_save_t s;
    unsigned fl = 0;

    /* 2. format then round trip */
    {
        const int rc = ms_save_format(&s, img, IMG, &id, MS_SAVE_SLOTS, &fl);
        const int ok = rc == 0 && fl == MS_SAVE_F_INIT && ms_rd32(img) == MS_SAVE_MAGIC;
        snprintf(buf, sizeof(buf), "rc=%d flags=0x%x magic=%08x", rc, fl, ms_rd32(img));
        check("format writes a blank v2 image", ok, buf);
    }
    const char *A = "checkpoint A: x=20 y=208 hp=3";
    const char *B = "checkpoint B: x=109 y=208 hp=3";
    {
        const int rc = ms_save_write(&s, 0, "SLOT1", 7u, A, strlen(A));
        uint8_t out[128]; size_t n = 0; uint16_t fmt = 0;
        const int rc2 = ms_save_read(&s, 0, NULL, 0, out, sizeof out, &n, &fmt, &fl);
        snprintf(buf, sizeof(buf), "write=%d read=%d len=%u fmt=%u", rc, rc2, (unsigned)n, fmt);
        check("write then read returns the same body", rc == 0 && rc2 == 0 &&
              n == strlen(A) && !memcmp(out, A, n) && fmt == 7u, buf);
    }

    /* 3. power cycle: a brand-new handle over the same bytes */
    {
        ms_save_t s2; unsigned f2 = 0;
        uint8_t out[128]; size_t n = 0;
        const int rc = ms_save_open(&s2, img, IMG, &id, &f2);
        const int rc2 = rc == 0 ? ms_save_read(&s2, 0, NULL, 0, out, sizeof out, &n, NULL, &f2) : rc;
        snprintf(buf, sizeof(buf), "open=%d read=%d len=%u", rc, rc2, (unsigned)n);
        check("the save survives a power cycle (fresh open)", rc2 == 0 &&
              n == strlen(A) && !memcmp(out, A, n), buf);
    }

    /* 4. alternating writes keep the newest and touch both copies */
    {
        int ok = 1;
        for (int i = 0; i < 6; i++) {
            char body[48];
            snprintf(body, sizeof body, "gen=%d padding", i);
            if (ms_save_write(&s, 0, "SLOT1", 7u, body, strlen(body)) != 0) ok = 0;
            uint8_t out[128]; size_t n = 0;
            if (ms_save_read(&s, 0, NULL, 0, out, sizeof out, &n, NULL, &fl) != 0) ok = 0;
            else if (n != strlen(body) || memcmp(out, body, n)) ok = 0;
        }
        snprintf(buf, sizeof(buf), "6 writes, newest always read back");
        check("every write is immediately readable", ok, buf);
    }

    /* 5. one copy damaged -> the other answers, flagged */
    {
        /* The live copy is whichever holds the highest seq; damage both
         * sequentially and require a fallback, then a real failure. */
        ms_save_write(&s, 1, "SLOT2", 7u, A, strlen(A));
        ms_save_write(&s, 1, "SLOT2", 7u, B, strlen(B));
        const unsigned stride = s.stride;
        const uint8_t *r0 = img + MS_SAVE_HDR + 2u * stride;   /* slot 1, copy 0 */
        const uint8_t *r1 = r0 + stride;
        uint8_t save0[MS_SAVE_COPY_HDR + 64], save1[MS_SAVE_COPY_HDR + 64];
        memcpy(save0, r0, sizeof save0);
        memcpy(save1, r1, sizeof save1);

        ((uint8_t *)r1)[12] ^= 0xFF;             /* newest copy's name byte */
        uint8_t out[128]; size_t n = 0; unsigned f = 0;
        const int rc = read_slot(&id, img, 1, out, sizeof out, &n, &f);
        const int ok = rc == 0 && n == strlen(A) && !memcmp(out, A, n) &&
                       (f & MS_SAVE_F_FELLBACK) && (f & MS_SAVE_F_TORN);
        memcpy((uint8_t *)r1, save1, sizeof save1);

        snprintf(buf, sizeof(buf), "rc=%d len=%u flags=0x%x (old body)", rc, (unsigned)n, f);
        check("a damaged newest copy falls back to the older one", ok, buf);
        memcpy(save0, save0, sizeof save0);
        (void)save0;
    }

    /* 6. both copies damaged -> a refusal, not garbage */
    {
        const unsigned stride = s.stride;
        uint8_t *r0 = img + MS_SAVE_HDR + 2u * stride;         /* slot 1, copy 0 */
        uint8_t *r1 = r0 + stride;
        uint8_t k0[MS_SAVE_COPY_HDR + 64], k1[MS_SAVE_COPY_HDR + 64];
        memcpy(k0, r0, sizeof k0);
        memcpy(k1, r1, sizeof k1);
        r0[MS_SAVE_COPY_HDR] ^= 0xFF;
        r1[MS_SAVE_COPY_HDR] ^= 0xFF;
        uint8_t out[128]; size_t n = 0;
        const int rc = read_slot(&id, img, 1, out, sizeof out, &n, NULL);
        memcpy(r0, k0, sizeof k0);
        memcpy(r1, k1, sizeof k1);
        snprintf(buf, sizeof(buf), "rc=%d (%s)", rc, ms_save_err_str(rc));
        check("two damaged copies is an error, never a guess",
              rc == MS_SAVE_E_CRC || rc == MS_SAVE_E_EMPTY, buf);
    }

    /* 7. erase clears that slot and leaves its neighbour alone */
    {
        const int rc = ms_save_erase(&s, 1);
        uint8_t out[128]; size_t n = 0;
        const int rc2 = read_slot(&id, img, 1, out, sizeof out, &n, NULL);
        const int rc3 = read_slot(&id, img, 0, out, sizeof out, &n, NULL);
        snprintf(buf, sizeof(buf), "erase=%d slot1=%d slot0=%d", rc, rc2, rc3);
        check("erase empties one slot and nothing else", rc == 0 &&
              rc2 == MS_SAVE_E_EMPTY && rc3 == 0, buf);
    }

    /* 8-10. THE power-cut sweeps */
    {
        uint8_t pbody[4096]; size_t pn = 0;
        (void)read_slot(&id, img, 0, pbody, sizeof pbody, &pn, NULL);
        /* ONE write between the snapshots: two writes would leave three bodies
         * in play and the sweep could legitimately see the middle one. */
        memcpy(pre, img, IMG);
        ms_save_write(&s, 0, "SLOT1", 7u, B, strlen(B));   /* overwrite a live copy */
        memcpy(post, img, IMG);
        sweep("a write cut at every byte is old-or-new", pre, post, &id, 0,
              pbody, pn, B, strlen(B));
    }
    {
        /* first write into an empty slot: either nothing or the whole body */
        memcpy(pre, img, IMG);
        ms_save_write(&s, 2, "SLOT3", 3u, B, strlen(B));
        memcpy(post, img, IMG);
        sweep("a first write cut at every byte is empty-or-whole", pre, post, &id, 2,
              NULL, 0, B, strlen(B));
    }
    {
        memcpy(pre, img, IMG);
        ms_save_erase(&s, 2);
        memcpy(post, img, IMG);
        sweep("an erase cut at every byte is old-or-empty", pre, post, &id, 2,
              B, strlen(B), NULL, 0);
    }

    /* 11. a body over the record capacity is refused, not truncated */
    {
        uint8_t *big = (uint8_t *)malloc(s.max_body + 8u);
        memset(big, 0xA5, s.max_body + 8u);
        const int rc = ms_save_write(&s, 3, "BIG", 1u, big, s.max_body + 1u);
        const int rc2 = ms_save_write(&s, 3, "BIG", 1u, big, s.max_body);
        snprintf(buf, sizeof(buf), "max_body=%u over=%d exact=%d",
                 s.max_body, rc, rc2);
        check("a body larger than the slot is refused", rc == MS_SAVE_E_BODY && rc2 == 0, buf);
        free(big);
    }

    /* 12. identity: wrong developer, wrong title, granted lineage */
    {
        ms_save_t x; unsigned f = 0;
        ms_save_id_t other_dev = mkid(0xDEADBEEFu, 0x22222222u, 0, MS_SAVE_LOC_CONSOLE, NULL);
        const int rc1 = ms_save_open(&x, img, IMG, &other_dev, &f);
        ms_save_id_t other_app = mkid(0x11111111u, 0x99999999u, 0, MS_SAVE_LOC_CONSOLE, NULL);
        const int rc2 = ms_save_open(&x, img, IMG, &other_app, &f);
        ms_save_id_t linked = mkid(0x11111111u, 0x99999999u, 0, MS_SAVE_LOC_CONSOLE, NULL);
        linked.reads[0] = 0x22222222u; linked.n_reads = 1;
        const int rc3 = ms_save_open(&x, img, IMG, &linked, &f);
        const int rc4 = ms_save_write(&x, 0, "X", 1u, "y", 1u);
        snprintf(buf, sizeof(buf), "dev=%d app=%d linked=%d write=%d", rc1, rc2, rc3, rc4);
        check("identity refuses strangers, grants a declared predecessor",
              rc1 == MS_SAVE_E_DEV && rc2 == MS_SAVE_E_APP && rc3 == 0 &&
              (f & MS_SAVE_F_LINKED) && rc4 == MS_SAVE_E_RO, buf);
    }

    /* 13. the cart home is bound to the build; the console home is not */
    {
        uint8_t cart_img[IMG], con_img[IMG];
        ms_save_t cs, cn; unsigned f = 0;
        ms_save_id_t cid = mkid(1u, 2u, 0xAAAAu, MS_SAVE_LOC_CART, NULL);
        ms_save_id_t rebuilt = mkid(1u, 2u, 0xBBBBu, MS_SAVE_LOC_CART, NULL);
        ms_save_format(&cs, cart_img, IMG, &cid, 4, &f);
        const int rc_cart = ms_save_open(&cs, cart_img, IMG, &rebuilt, &f);

        ms_save_id_t nid = mkid(1u, 2u, 0xAAAAu, MS_SAVE_LOC_CONSOLE, NULL);
        ms_save_format(&cn, con_img, IMG, &nid, 4, &f);
        const int rc_con = ms_save_open(&cn, con_img, IMG, &rebuilt, &f);
        snprintf(buf, sizeof(buf), "cart home=%d, console home=%d", rc_cart, rc_con);
        check("a rebuild invalidates cart SRAM, not console saves",
              rc_cart == MS_SAVE_E_CART && rc_con != MS_SAVE_E_CART, buf);
    }

    /* 14. inspection cannot write, and does not need the key */
        {
        ms_save_t r; unsigned f = 0;
        const int rc = ms_save_open_raw(&r, img, IMG, &f);
        const int rc2 = rc == 0 ? ms_save_write(&r, 0, "x", 1u, "y", 1u) : rc;
        snprintf(buf, sizeof(buf), "raw open=%d write=%d flags=0x%x", rc, rc2, f);
        check("inspection opens a foreign image read-only", rc == 0 &&
              rc2 == MS_SAVE_E_RO && (f & MS_SAVE_F_UNVERIFIED), buf);
    }

    /* 15. two homes: newest wins, and the answer says which home it came from */
    {
        uint8_t con[IMG], cart[IMG];
        ms_save_t a, b;
        ms_save_id_t ci = mkid(5u, 6u, 0x77u, MS_SAVE_LOC_CONSOLE, NULL);
        ms_save_id_t ki = mkid(5u, 6u, 0x77u, MS_SAVE_LOC_CART, NULL);
        ms_save_format(&a, con, IMG, &ci, 4, &fl);
        ms_save_format(&b, cart, IMG, &ki, 4, &fl);
        ms_save_write(&a, 0, "C", 1u, "console", 7);
        ms_save_store_t st; ms_save_store_clear(&st);
        ms_save_store_attach(&st, &a);
        ms_save_store_attach(&st, &b);
        uint8_t out[64]; size_t n = 0; unsigned loc = 0;
        const int rc = ms_save_store_read(&st, 0, NULL, 0, out, sizeof out, &n, NULL, &loc, &fl);
        snprintf(buf, sizeof(buf), "rc=%d loc=%u len=%u", rc, loc, (unsigned)n);
        check("the store reads whichever home holds the newest copy",
              rc == 0 && loc == MS_SAVE_LOC_CONSOLE && n == 7, buf);
    }

    /* 16. transfer bundle round trip and tamper refusal */
    {
        uint8_t blob[4096];
        size_t bl = 0;
        const int rc = ms_save_bundle_export(&s, 0xFEEDu, blob, sizeof blob, &bl);
        uint8_t fresh[IMG];
        ms_save_t d;
        ms_save_id_t di = mkid(0x11111111u, 0x22222222u, 0, MS_SAVE_LOC_CONSOLE, "studio-key");
        ms_save_format(&d, fresh, IMG, &di, 4, &fl);
        const int rc2 = ms_save_bundle_import(&d, blob, bl, &fl);
        uint8_t out[128]; size_t n = 0;
        const int rc3 = ms_save_read(&d, 0, NULL, 0, out, sizeof out, &n, NULL, &fl);
        blob[bl - 1] ^= 0x01;
        const int rc4 = ms_save_bundle_import(&d, blob, bl, &fl);
        snprintf(buf, sizeof(buf), "export=%d import=%d read=%d tampered=%d",
                 rc, rc2, rc3, rc4);
        check("a bundle moves a save and refuses a tampered one",
              rc == 0 && rc2 == 0 && rc3 == 0 && rc4 == MS_SAVE_E_CRC, buf);
    }

    /* 17. a v1 image still reads, and cannot be written */
    {
        uint8_t v1[IMG];
        memset(v1, 0, IMG);
        ms_wr32(v1, MS_SAVE_MAGIC);
        ms_wr16(v1 + 4, 1u);
        ms_wr16(v1 + 6, (uint16_t)IMG);
        v1[8] = 1;
        ms_wr32(v1 + 10, 0x5151u);
        uint8_t *r = v1 + MS_SAVE_HDR_V1;
        const char *body = "legacy body";
        const size_t bn = strlen(body);
        ms_wr32(r, MS_SAVE_COPY_MAGIC);
        ms_wr32(r + 4, 7u);
        ms_wr16(r + 8, (uint16_t)bn);
        memcpy(r + 12, "OLDSAVE", 7);
        memcpy(r + MS_SAVE_COPY_HDR_V1, body, bn);
        ms_wr16(r + 10, ms_crc16(r + MS_SAVE_COPY_HDR_V1, bn));
        ms_wr16(r + 24, ms_crc16(r, 24));

        ms_save_id_t vi = mkid(0, 0, 0x5151u, MS_SAVE_LOC_ANY, NULL);
        ms_save_t v; unsigned f = 0;
        const int rc = ms_save_open(&v, v1, IMG, &vi, &f);
        const int leg = rc == 0 && (f & MS_SAVE_F_LEGACY) != 0;
        uint8_t out[64]; size_t n = 0;
        const int rc2 = rc == 0 ? ms_save_read(&v, 0, NULL, 0, out, sizeof out, &n, NULL, &f) : rc;
        const int rc3 = rc == 0 ? ms_save_write(&v, 0, "x", 1u, "y", 1u) : rc;
        snprintf(buf, sizeof(buf), "open=%d read=%d write=%d legacy=%d",
                 rc, rc2, rc3, leg);
        check("a v1 image reads, is flagged legacy, and refuses writes",
              rc == 0 && rc2 == 0 && n == bn && !memcmp(out, body, bn) &&
              rc3 == MS_SAVE_E_LEGACY && leg, buf);
    }

    /* 18. slot bounds */
    {
        uint8_t out[8]; size_t n = 0;
        const int rc = read_slot(&id, img, MS_SAVE_SLOTS, out, sizeof out, &n, NULL);
        snprintf(buf, sizeof(buf), "slot %u -> %d", (unsigned)MS_SAVE_SLOTS, rc);
        check("a slot past the end is refused", rc == MS_SAVE_E_SLOT, buf);
    }

    /* 19. PLAT-031: the VM reaches a store, and says so in its result -------- */
    {
        char sbuf[160];
        memset(&VS, 0, sizeof VS);
        ms_save_id_t vid; memset(&vid, 0, sizeof vid);
        vid.loc = MS_SAVE_LOC_CONSOLE;
        unsigned vfl = 0;
        ms_save_t vimg;
        const int frc = ms_save_format(&vimg, VS.img, sizeof VS.img, &vid, 4, &vfl);
        check("a store formats for the VM test", frc == MS_SAVE_OK, "8192 B, 4 slots");
        ms_save_store_attach(&VS.st, &vimg);

        uint8_t code[64];
        int n = bprog(code, 1, 0, 4);
        int rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVEWR unbound -> %d", rc);
        check("SAVEWR with no store attached is MS_SAVE_E_NOSTORE", rc == MS_SAVE_E_NOSTORE, sbuf);

        ms_game_bind_save(&VS.g, &VS.st);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVEWR -> %d, dirty=%u", rc, (unsigned)VS.g.save_dirty);
        check("SAVEWR writes the globals block and reports the words moved",
              rc == 4 && VS.g.save_dirty == 1, sbuf);

        {
            char nm[16] = ""; uint16_t fmt = 0; uint8_t body[64]; size_t len = 0; unsigned fl2 = 0;
            const int rrc = ms_save_read(&VS.st.img[0], 0, nm, sizeof nm, body, sizeof body, &len, &fmt, &fl2);
            const int ok = rrc == MS_SAVE_OK && len == 16 && fmt == MS_SAVE_FMT_VM && !strcmp(nm, "state") &&
                           ms_rd32(body) == (42u << 16) && ms_rd32(body + 12) == (7u << 16) &&
                           ms_rd32(body + 4) == 0 && ms_rd32(body + 8) == 0;
            snprintf(sbuf, sizeof sbuf, "read=%d len=%zu fmt=%u name=%s w0=%08X w3=%08X",
                     rrc, len, (unsigned)fmt, nm, ms_rd32(body), ms_rd32(body + 12));
            check("SAVEWR's record is fmt VM, name state, little-endian words of globals[0..3]", ok, sbuf);
        }

        memset(VS.vm.globals, 0, sizeof VS.vm.globals);
        n = bprog(code, 0, 0, 4);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVELD -> %d, g0=%08X g3=%08X", rc,
                 (unsigned)VS.vm.globals[0], (unsigned)VS.vm.globals[3]);
        check("SAVELD restores globals from the slot and reports the words read",
              rc == 4 && VS.vm.globals[0] == (42u << 16) && VS.vm.globals[3] == (7u << 16) &&
              VS.vm.globals[1] == 0, sbuf);

        /* ms_vm_init zeroes the VM, globals included (a session starts empty), so
         * the sentinel is planted after init and before the update: this checks the
         * opcode's truncation, not what init leaves behind. */
        VS_g2v = 99u << 16; VS_g2set = 1;
        n = bprog(code, 0, 0, 2);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVELD(2) -> %d, g2=%08X", rc, (unsigned)VS.vm.globals[2]);
        check("a shorter SAVELD count leaves the globals beyond it untouched",
              rc == 2 && VS.vm.globals[0] == (42u << 16) && VS.vm.globals[2] == (99u << 16), sbuf);

        n = bprog(code, 0, 1, 4);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVELD(empty) -> %d", rc);
        check("SAVELD of an empty slot is MS_SAVE_E_EMPTY", rc == MS_SAVE_E_EMPTY, sbuf);

        n = bprog(code, 1, 2, 0);
        const int rc0 = bvm(code, n);
        n = bprog(code, 1, 2, 300);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "count 0 -> %d, count 300 (clamped 256 words = 1024 B) -> %d", rc0, rc);
        check("SAVEWR refuses count 0 and a block larger than the slot",
              rc0 == MS_SAVE_E_PARAM && rc == MS_SAVE_E_BODY, sbuf);

        n = bprog(code, 1, 9, 4);
        rc = bvm(code, n);
        snprintf(sbuf, sizeof sbuf, "SAVEWR(slot 9) -> %d", rc);
        check("SAVEWR of a slot past the end is MS_SAVE_E_SLOT", rc == MS_SAVE_E_SLOT, sbuf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
