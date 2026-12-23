/* SPDX-License-Identifier: Apache-2.0 */
/* Preferences acceptance test (PLAT-024, docs/46): the 16-byte record, where it
 * lives, what wins when the console and the cart disagree, and what a power cut
 * in the middle of writing one leaves behind. */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_device.h"
#include "mosaic/ms_prefs.h"
#include "mosaic/ms_save.h"

static int fails = 0;
static char buf[256];

static void check(const char *name, int ok, const char *detail)
{
    printf("  %-58s %s   %s\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) fails++;
}

#define IMG MS_SAVE_BYTES

static ms_save_id_t mkid(void)
{
    ms_save_id_t id;
    memset(&id, 0, sizeof id);
    id.dev_id = 0x11111111u; id.app_id = 0x22222222u;
    id.loc = MS_SAVE_LOC_CONSOLE; id.dev_key = "studio";
    return id;
}

/* Read prefs the way a game does at boot: open, read, decode, defaults on empty. */
static int read_prefs(const uint8_t *image, ms_prefs_t *p)
{
    ms_save_id_t id = mkid();
    ms_save_t s; unsigned fl = 0;
    if (ms_save_open(&s, (void *)image, IMG, &id, &fl) != MS_SAVE_OK) return -1;
    uint8_t body[MS_PREFS_BYTES]; size_t bl = 0;
    const int rc = ms_save_prefs_read(&s, body, sizeof body, &bl);
    if (rc == MS_SAVE_E_EMPTY) { ms_prefs_default(p); return 0; }
    if (rc != MS_SAVE_OK) return rc;
    return ms_prefs_decode(p, body, bl) == 0 ? 0 : -2;
}

int main(void)
{
    /* 1. defaults, round trip, and clamping of nonsense */
    {
        ms_prefs_t p, q;
        uint8_t enc[MS_PREFS_BYTES];
        ms_prefs_default(&p);
        const int enc_ok = ms_prefs_encode(&p, enc) == 0;
        ms_prefs_default(&q);
        q.sens_q8[0] = 5000; q.sens_q8[1] = 1; q.sens_q8[2] = 999;
        q.invert_mask = 0xFF; q.flags = 0xFF;
        ms_prefs_clamp(&q);
        snprintf(buf, sizeof buf, "sens %d/%d/%d, invert %02x, flags %02x",
                 q.sens_q8[0], q.sens_q8[1], q.sens_q8[2], q.invert_mask, q.flags);
        check("a record round-trips, and nonsense is clamped not refused",
              enc_ok && enc[0] == MS_PREFS_VER &&
              q.sens_q8[0] == MS_PREFS_SENS_MAX && q.sens_q8[1] == MS_PREFS_SENS_MIN &&
              q.sens_q8[2] == 999 && q.invert_mask == 0x07 &&
              q.flags == MS_PREFS_F_MOTION_OFF, buf);
    }

    /* 2. a version from the future is refused, so a settings screen cannot
     *    silently reset itself by misreading a layout it does not know */
    {
        ms_prefs_t p;
        uint8_t enc[MS_PREFS_BYTES];
        ms_prefs_default(&p);
        ms_prefs_encode(&p, enc);
        enc[0] = 2;
        const int v2 = ms_prefs_decode(&p, enc, sizeof enc);
        ms_prefs_encode(&p, enc);
        enc[15] = 1;
        const int res = ms_prefs_decode(&p, enc, sizeof enc);
        snprintf(buf, sizeof buf, "future version -> %d, reserved byte set -> %d", v2, res);
        check("a record this build does not understand is refused", v2 == -1 && res == -1, buf);
    }

    /* 3. the save home: write, then read back through a brand-new handle */
    {
        static uint8_t img[IMG], keep[IMG];
        ms_prefs_t p, q;
        memset(img, 0, IMG);
        ms_save_id_t id = mkid();
        ms_save_t s; unsigned fl = 0;
        const int fmt = ms_save_format(&s, img, IMG, &id, MS_SAVE_SLOTS, &fl);
        ms_prefs_default(&p);
        p.sens_q8[1] = 384;              /* steering 1.5x */
        p.flags = MS_PREFS_F_MOTION_OFF;
        p.invert_mask = 0x02;            /* invert the flight axis */
        uint8_t enc[MS_PREFS_BYTES];
        ms_prefs_encode(&p, enc);
        const int wr = ms_save_prefs_write(&s, enc, sizeof enc);
        memcpy(keep, img, IMG);
        const int empty = read_prefs(img, &q);      /* before the write lands? no: fresh image */
        (void)empty;
        memset(&s, 0, sizeof s);
        const int rd = read_prefs(img, &q);
        snprintf(buf, sizeof buf, "v%u, header %u, sens %d, flags %02x, invert %02x",
                 (unsigned)MS_SAVE_VERSION, (unsigned)MS_SAVE_HDR, q.sens_q8[1],
                 q.flags, q.invert_mask);
        check("prefs live in the save image and survive a power cycle",
              fmt == 0 && wr == 0 && rd == 0 && MS_SAVE_VERSION == 3u &&
              MS_SAVE_HDR == 88u && q.sens_q8[1] == 384 &&
              q.flags == MS_PREFS_F_MOTION_OFF && q.invert_mask == 0x02, buf);
        memcpy(img, keep, IMG);
    }

    /* 4. a power cut in the middle of a prefs write is old-or-new, never a mix */
    {
        static uint8_t img[IMG], pre[IMG], post[IMG];
        memset(img, 0, IMG);
        ms_save_id_t id = mkid();
        ms_save_t s; unsigned fl = 0;
        ms_save_format(&s, img, IMG, &id, MS_SAVE_SLOTS, &fl);

        ms_prefs_t a, b;
        ms_prefs_default(&a); a.sens_q8[0] = 300;
        ms_prefs_default(&b); b.sens_q8[0] = 700;
        uint8_t ea[MS_PREFS_BYTES], eb[MS_PREFS_BYTES];
        ms_prefs_encode(&a, ea);
        ms_prefs_encode(&b, eb);
        ms_save_prefs_write(&s, ea, sizeof ea);
        memcpy(pre, img, IMG);
        ms_save_prefs_write(&s, eb, sizeof eb);
        memcpy(post, img, IMG);

        int lo = -1, hi = -1;
        for (int i = 0; i < IMG; i++) if (pre[i] != post[i]) { if (lo < 0) lo = i; hi = i; }
        int bad = 0, trials = 0;
        for (int k = lo; k <= hi && lo >= 0; k++) {
            ms_prefs_t got;
            uint8_t ge[MS_PREFS_BYTES];
            memcpy(img, pre, IMG);
            memcpy(img + lo, post + lo, (size_t)(k - lo + 1));
            const int rc = read_prefs(img, &got);
            ms_prefs_encode(&got, ge);
            const int good = rc == 0 &&
                (!memcmp(ge, ea, sizeof ea) || !memcmp(ge, eb, sizeof eb));
            if (!good) bad++;
            trials++;
        }
        snprintf(buf, sizeof buf, "%d offsets from +%d, %d unreadable", trials, lo, bad);
        check("a prefs write cut at every byte is the old one or the new one",
              lo > 0 && bad == 0, buf);
        memcpy(img, post, IMG);
    }

    /* 5. sensitivity scales RANGE, and the deadband always wins */
    {
        ms_axis_cfg_t st, cfg;
        ms_motion_preset(&st, MS_USE_STEER);
        ms_prefs_t p;
        ms_prefs_default(&p);
        p.sens_q8[MS_USE_STEER] = 512;
        cfg = st;
        ms_prefs_apply(&p, MS_USE_STEER, &cfg);
        const int32_t twice = cfg.full_mdeg, db = cfg.db_mdeg;
        p.sens_q8[MS_USE_STEER] = 128;
        cfg = st;
        ms_prefs_apply(&p, MS_USE_STEER, &cfg);
        const int32_t half = cfg.full_mdeg;

        ms_axis_cfg_t tight; ms_motion_preset(&tight, MS_USE_STEER);
        tight.db_mdeg = 4000; tight.full_mdeg = 5000;
        p.sens_q8[MS_USE_STEER] = MS_PREFS_SENS_MAX;
        ms_prefs_apply(&p, MS_USE_STEER, &tight);
        snprintf(buf, sizeof buf, "512 -> full %d, 128 -> %d, deadband %d; 4x on a 5 deg range -> %d",
                 twice, half, db, tight.full_mdeg);
        check("sensitivity moves full lock, the deadband is untouched",
              twice == st.full_mdeg / 2 && half == st.full_mdeg * 2 && db == st.db_mdeg &&
              tight.full_mdeg == tight.db_mdeg + 1, buf);
    }

    /* 6. invert and expo are per use, so a cockpit and a kart differ */
    {
        ms_axis_cfg_t aim, fly, st;
        ms_motion_preset(&aim, MS_USE_AIM);
        ms_motion_preset(&fly, MS_USE_FLIGHT);
        ms_motion_preset(&st, MS_USE_STEER);
        ms_prefs_t p;
        ms_prefs_default(&p);
        p.invert_mask = (uint8_t)(1u << MS_USE_FLIGHT);
        p.expo_q8[MS_USE_STEER] = 128;
        ms_prefs_apply(&p, MS_USE_AIM, &aim);
        ms_prefs_apply(&p, MS_USE_FLIGHT, &fly);
        ms_prefs_apply(&p, MS_USE_STEER, &st);
        snprintf(buf, sizeof buf, "invert aim %d fly %d, steer expo %d",
                 aim.invert, fly.invert, st.expo_q8);
        check("invert and expo apply to one use, not the whole console",
              aim.invert == 0 && fly.invert == 1 && st.expo_q8 == 128, buf);
    }

    /* 7. the console's opinion is a veto, and it comes from device.conf */
    {
        ms_device_t d;
        const char *conf = "name=bench\nmotion=off\nmotion_sens=384\n";
        const int parsed = ms_device_parse(&d, conf, strlen(conf)) == 0;
        ms_prefs_t dev, cart;
        ms_prefs_from_device(&d, &dev);
        ms_prefs_default(&cart);
        const int veto = ms_prefs_motion_on(&cart, &dev);
        cart.flags = MS_PREFS_F_MOTION_OFF;
        ms_device_t d2;
        ms_device_parse(&d2, "name=bench\n", 11);
        ms_prefs_t dev2;
        ms_prefs_from_device(&d2, &dev2);
        const int cart_off = ms_prefs_motion_on(&cart, &dev2);
        const int both_on = ms_prefs_motion_on(NULL, &dev2);
        snprintf(buf, sizeof buf, "device off -> %d, cart off -> %d, neither -> %d, sens %d",
                 veto, cart_off, both_on, dev.sens_q8[0]);
        check("either side can turn motion off, only both can turn it on",
              parsed && d.motion_on == 0 && veto == 0 && cart_off == 0 && both_on == 1 &&
              dev.sens_q8[0] == 384 && dev.flags == MS_PREFS_F_MOTION_OFF, buf);
    }

    /* 8. an older image still opens for its slots and refuses prefs, rather than
     *    writing a record through a layout it does not have */
    {
        static uint8_t img[IMG];
        memset(img, 0, IMG);
        img[0] = 'M'; img[1] = 'O'; img[2] = 'S'; img[3] = '1';
        img[4] = 2; img[5] = 0;                       /* v2 */
        img[6] = (uint8_t)(IMG & 0xFF); img[7] = (uint8_t)(IMG >> 8);
        img[8] = MS_SAVE_SLOTS; img[9] = MS_SAVE_LOC_CONSOLE;
        img[12] = 0x22; img[13] = 0x22; img[14] = 0x22; img[15] = 0x22;
        img[16] = 0x11; img[17] = 0x11; img[18] = 0x11; img[19] = 0x11;
        ms_save_id_t id = mkid();
        ms_save_t s; unsigned fl = 0;
        const int rc = ms_save_open(&s, img, IMG, &id, &fl);
        uint8_t body[MS_PREFS_BYTES]; size_t bl = 0;
        ms_prefs_t p;
        ms_prefs_default(&p);
        uint8_t enc[MS_PREFS_BYTES];
        ms_prefs_encode(&p, enc);
        const int rd = ms_save_prefs_read(&s, body, sizeof body, &bl);
        const int wr = ms_save_prefs_write(&s, enc, sizeof enc);
        snprintf(buf, sizeof buf, "open %d (v%u), read %d, write %d", rc, s.ver, rd, wr);
        check("a v2 image opens but will not take preferences",
              rc == 0 && s.ver == 2u && rd == MS_SAVE_E_PREFVER &&
              wr == MS_SAVE_E_PREFVER, buf);
    }

    /* 9. and a read-only image cannot be edited through the prefs path */
    {
        static uint8_t img[IMG];
        memset(img, 0, IMG);
        ms_save_id_t id = mkid();
        ms_save_t s; unsigned fl = 0;
        ms_save_format(&s, img, IMG, &id, MS_SAVE_SLOTS, &fl);
        ms_save_t r;
        ms_save_open_raw(&r, img, IMG, &fl);
        ms_prefs_t p;
        ms_prefs_default(&p);
        uint8_t enc[MS_PREFS_BYTES];
        ms_prefs_encode(&p, enc);
        const int wr = ms_save_prefs_write(&r, enc, sizeof enc);
        snprintf(buf, sizeof buf, "raw handle -> %d (%s)", wr, ms_save_err_str(wr));
        check("prefs cannot be written through an inspection handle", wr == MS_SAVE_E_RO, buf);
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "all checks passed",
           fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
