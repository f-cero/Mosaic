/* SPDX-License-Identifier: Apache-2.0 */
/* mosaic-flash tests: framing and hashes against known vectors, container
 * rejection, then a full write/verify against a simulated chip. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ms_esp.h"
#include "ms_flashjob.h"
#include "ms_mrom.h"
#include "ms_proto.h"
#include "ms_serial.h"

#if !defined(_WIN32)
#include "ms_sim.h"
#endif

static int g_fail;
static int g_pass;

#define CHECK(cond, what)                                                        \
    do {                                                                         \
        if (cond) { g_pass++; }                                                   \
        else {                                                                    \
            g_fail++;                                                             \
            printf("  FAIL %s (line %d)\n", what, __LINE__);                      \
        }                                                                         \
    } while (0)

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* Builds a .mrom in memory: header, segment table, then the payloads. */
static size_t build_mrom(uint8_t *out, size_t cap, const char *chip, uint8_t node,
                         const uint8_t *a, uint32_t alen, uint32_t aoff,
                         const uint8_t *b, uint32_t blen, uint32_t boff)
{
    size_t hlen = 48, segs = 40, off;
    memset(out, 0, cap);
    memcpy(out, MS_MROM_MAGIC, 6);
    wr16(out + 8, 1);
    wr16(out + 10, (uint16_t)hlen);
    snprintf((char *)out + 12, 15, "%s", chip);
    out[28] = node;
    wr32(out + 32, 0xdb974429u);
    wr16(out + 40, 2);
    off = hlen + segs * 2;
    wr32(out + hlen, aoff);
    wr32(out + hlen + 4, alen);
    wr32(out + hlen + 8, ms_crc32(a, alen));
    wr32(out + hlen + 12, (uint32_t)off);
    snprintf((char *)out + hlen + 16, MS_MROM_NAME - 1, "bootloader");
    memcpy(out + off, a, alen);
    off += (alen + 15u) & ~15u;
    wr32(out + hlen + segs, boff);
    wr32(out + hlen + segs + 4, blen);
    wr32(out + hlen + segs + 8, ms_crc32(b, blen));
    wr32(out + hlen + segs + 12, (uint32_t)off);
    snprintf((char *)out + hlen + segs + 16, MS_MROM_NAME - 1, "app");
    memcpy(out + off, b, blen);
    off += blen;
    return off;
}

static void test_proto(void)
{
    uint8_t in[8] = {0x00, 0xC0, 0xDB, 0x07, 0xC0, 0xDB, 0x01, 0xC0};
    uint8_t enc[64], dec[64];
    size_t n = ms_slip_encode(in, sizeof in, enc, sizeof enc);
    long d;
    CHECK(n > sizeof in, "slip encodes escapes");
    d = ms_slip_decode(enc, n, dec, sizeof dec);
    CHECK(d == (long)sizeof in && memcmp(in, dec, sizeof in) == 0, "slip roundtrip");

    {
        uint8_t payload[3] = {'a', 'b', 'c'};
        uint8_t pkt[64];
        uint8_t body[64];
        long bn;
        size_t pn = ms_packet_build(pkt, sizeof pkt, MS_OP_SYNC, payload, 3,
                                    ms_checksum(payload, 3));
        CHECK(pn > 0 && pkt[pn - 1] == MS_SLIP_END, "packet ends with END");
        bn = ms_slip_decode(pkt, pn, body, sizeof body);
        CHECK(bn == 11, "packet body is 8 byte header plus payload");
        CHECK(body[1] == MS_OP_SYNC && body[2] == 3, "packet op and length");
        CHECK(ms_checksum(payload, 3) == (0xEF ^ 'a' ^ 'b' ^ 'c'), "xor checksum");
    }

    CHECK(ms_crc32("123456789", 9) == 0xCBF43926u, "crc32 known vector");

    {
        uint8_t dg[16];
        char hex[33];
        ms_md5_buf("abc", 3, dg);
        ms_md5_hex(dg, hex);
        CHECK(strcmp(hex, "900150983cd24fb0d6963f7d28e17f72") == 0, "md5 known vector");
        ms_md5_buf("", 0, dg);
        ms_md5_hex(dg, hex);
        CHECK(strcmp(hex, "d41d8cd98f00b204e9800998ecf8427e") == 0, "md5 empty vector");
    }
}

static void test_mrom(void)
{
    uint8_t buf[4096];
    uint8_t a[64], b[128];
    size_t n;
    ms_mrom_t m;
    memset(a, 0x11, sizeof a);
    memset(b, 0x22, sizeof b);

    n = build_mrom(buf, sizeof buf, "esp32-p4", 1, a, sizeof a, 0, b, sizeof b, 0x8000);
    CHECK(ms_mrom_parse(buf, n, &m) == 0, "valid mrom parses");
    CHECK(m.count == 2 && m.node == 1 && !strcmp(m.chip, "esp32-p4"), "mrom header fields");
    CHECK(ms_mrom_span(&m) == 0x8000 + sizeof b, "span covers the last segment");

    buf[0] = 'X';
    CHECK(ms_mrom_parse(buf, n, &m) != 0, "bad magic rejected");
    buf[0] = 'M';
    CHECK(ms_mrom_parse(buf, n - 200, &m) != 0, "truncated file rejected");

    /* Two overlapping segments must be refused, not written. */
    {
        uint8_t dup[4096];
        size_t dn = build_mrom(dup, sizeof dup, "esp32-p4", 1, a, 64, 0x1000, b, 128, 0x1020);
        CHECK(ms_mrom_parse(dup, dn, &m) != 0, "overlapping segments rejected");
    }
}

#if !defined(_WIN32)
static void test_against_sim(void)
{
    ms_sim_t *sim = ms_sim_new(1u << 20);
    ms_serial_t ser;
    ms_esp_t esp;
    uint8_t a[9000], b[5000];
    uint8_t *flash;
    uint32_t fsize = 0;
    int rc;

    CHECK(sim != NULL, "simulated chip starts");
    if (!sim) return;

    for (size_t i = 0; i < sizeof a; i++) a[i] = (uint8_t)(i * 7 + 3);
    for (size_t i = 0; i < sizeof b; i++) b[i] = (uint8_t)(255 - (i & 0xFF));

    rc = ms_ser_open(&ser, ms_sim_path(sim), 115200);
    CHECK(rc == 0, "opens the simulated port");
    if (rc == 0) {
        char err[256] = "";
        uint8_t mrombuf[32768];
        size_t n = build_mrom(mrombuf, sizeof mrombuf, "esp32-p4", 1, a, sizeof a, 0x0000,
                              b, sizeof b, 0x10000);
        ms_mrom_t m;

        CHECK(ms_esp_connect(&esp, &ser, 115200, 0) == 0, "syncs with the loader");
        CHECK(ms_mrom_parse(mrombuf, n, &m) == 0, "mrom for flashing parses");

        rc = ms_job_flash(&esp, &m, NULL, NULL, err, sizeof err);
        if (rc != 0) printf("    flash error: %s\n", err);
        CHECK(rc == 0, "flash writes and verifies");

        flash = ms_sim_flash(sim, &fsize);
        CHECK(fsize == (1u << 20), "sim flash size");
        CHECK(memcmp(flash, a, sizeof a) == 0, "first segment landed byte for byte");
        CHECK(memcmp(flash + 0x10000, b, sizeof b) == 0, "second segment landed at its offset");

        rc = ms_job_verify(&esp, &m, err, sizeof err);
        CHECK(rc == 0, "verify passes on intact flash");

        ms_sim_lie_about_md5(sim, 1);
        rc = ms_job_verify(&esp, &m, err, sizeof err);
        CHECK(rc == -3, "verify fails when the chip's hash disagrees");
        ms_sim_lie_about_md5(sim, 0);

        /* A file whose CRC does not match must be refused before any write. */
        m.seg[0].crc ^= 1u;
        rc = ms_job_flash(&esp, &m, NULL, NULL, err, sizeof err);
        CHECK(rc == -2, "crc mismatch refused before writing");
        m.seg[0].crc ^= 1u;

        ms_ser_close(&ser);
        ms_sim_free(sim);
    } else {
        ms_sim_free(sim);
    }
}
#endif

int main(void)
{
    printf("mosaic-flash tests\n");
    test_proto();
    test_mrom();
#if !defined(_WIN32)
    test_against_sim();
#endif
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
