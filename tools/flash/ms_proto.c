/* SPDX-License-Identifier: Apache-2.0 */
#include "ms_proto.h"

#include <string.h>

size_t ms_slip_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t b = in[i];
        if (b == MS_SLIP_END) {
            if (o + 2 > cap) return 0;
            out[o++] = MS_SLIP_ESC;
            out[o++] = MS_SLIP_ESC_END;
        } else if (b == MS_SLIP_ESC) {
            if (o + 2 > cap) return 0;
            out[o++] = MS_SLIP_ESC;
            out[o++] = MS_SLIP_ESC_ESC;
        } else {
            if (o + 1 > cap) return 0;
            out[o++] = b;
        }
    }
    return o;
}

long ms_slip_decode(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t o = 0;
    int esc = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t b = in[i];
        if (b == MS_SLIP_END) continue;
        if (esc) {
            if (b == MS_SLIP_ESC_END) b = MS_SLIP_END;
            else if (b == MS_SLIP_ESC_ESC) b = MS_SLIP_ESC;
            else return -1;
            esc = 0;
        } else if (b == MS_SLIP_ESC) {
            esc = 1;
            continue;
        }
        if (o >= cap) return -2;
        out[o++] = b;
    }
    if (esc) return -1;
    return (long)o;
}

uint32_t ms_checksum(const uint8_t *p, size_t n)
{
    uint32_t c = 0xEF;
    for (size_t i = 0; i < n; i++) c ^= p[i];
    return c;
}

size_t ms_packet_build(uint8_t *out, size_t cap, uint8_t op, const void *payload,
                       size_t n, uint32_t value)
{
    uint8_t body[MS_PKT_MAX + 8];
    if (n > MS_PKT_MAX || n + 8 > sizeof(body)) return 0;
    body[0] = 0x00;
    body[1] = op;
    body[2] = (uint8_t)(n & 0xFF);
    body[3] = (uint8_t)((n >> 8) & 0xFF);
    body[4] = (uint8_t)(value & 0xFF);
    body[5] = (uint8_t)((value >> 8) & 0xFF);
    body[6] = (uint8_t)((value >> 16) & 0xFF);
    body[7] = (uint8_t)((value >> 24) & 0xFF);
    if (n) memcpy(body + 8, payload, n);
    size_t o = ms_slip_encode(body, n + 8, out, cap - 1);
    if (!o) return 0;
    out[o++] = MS_SLIP_END;
    return o;
}

int ms_packet_parse(const uint8_t *frame, size_t n, uint8_t *dir, uint8_t *op,
                    uint32_t *value, uint8_t *payload, size_t cap)
{
    if (n < 8) return -1;
    size_t size = (size_t)frame[2] | ((size_t)frame[3] << 8);
    if (size + 8 > n) return -1;
    if (size > cap) return -2;
    *dir = frame[0];
    *op = frame[1];
    *value = (uint32_t)frame[4] | ((uint32_t)frame[5] << 8) |
             ((uint32_t)frame[6] << 16) | ((uint32_t)frame[7] << 24);
    if (size) memcpy(payload, frame + 8, size);
    return (int)size;
}

/* CRC32, reflected 0xEDB88320, as used by the ROM containers. */
uint32_t ms_crc32(const void *p, size_t n)
{
    static uint32_t table[256];
    static int ready;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = 1;
    }
    const uint8_t *b = (const uint8_t *)p;
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

/* ---- MD5 --------------------------------------------------------------- */

static uint32_t rol(uint32_t x, int c) { return (x << c) | (x >> (32 - c)); }

static const uint32_t K[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au,
    0xa8304613u, 0xfd469501u, 0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu,
    0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u, 0xf61e2562u, 0xc040b340u,
    0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u,
    0x676f02d9u, 0x8d2a4c8au, 0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu,
    0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u, 0x289b7ec6u, 0xeaa127fau,
    0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u,
    0xffeff47du, 0x85845dd1u, 0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u,
    0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u};

static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                          5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                          4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                          6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

static void md5_block(uint32_t h[4], const uint8_t blk[64])
{
    uint32_t w[16];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)blk[i * 4] | ((uint32_t)blk[i * 4 + 1] << 8) |
               ((uint32_t)blk[i * 4 + 2] << 16) | ((uint32_t)blk[i * 4 + 3] << 24);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        uint32_t t = d;
        d = c;
        c = b;
        b = b + rol(a + f + K[i] + w[g], S[i]);
        a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}

void ms_md5_init(ms_md5_t *m)
{
    m->h[0] = 0x67452301u; m->h[1] = 0xefcdab89u;
    m->h[2] = 0x98badcfeu; m->h[3] = 0x10325476u;
    m->bits = 0; m->used = 0;
}

void ms_md5_update(ms_md5_t *m, const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    m->bits += (uint64_t)n * 8;
    while (n) {
        size_t room = 64 - m->used;
        size_t take = n < room ? n : room;
        memcpy(m->block + m->used, p, take);
        m->used += take; p += take; n -= take;
        if (m->used == 64) { md5_block(m->h, m->block); m->used = 0; }
    }
}

void ms_md5_final(ms_md5_t *m, uint8_t out[16])
{
    uint64_t bits = m->bits;
    uint8_t pad = 0x80;
    ms_md5_update(m, &pad, 1);
    uint8_t zero = 0;
    while (m->used != 56) ms_md5_update(m, &zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++) len[i] = (uint8_t)((bits >> (8 * i)) & 0xFF);
    ms_md5_update(m, len, 8);
    for (int i = 0; i < 4; i++) {
        out[i * 4] = (uint8_t)(m->h[i] & 0xFF);
        out[i * 4 + 1] = (uint8_t)((m->h[i] >> 8) & 0xFF);
        out[i * 4 + 2] = (uint8_t)((m->h[i] >> 16) & 0xFF);
        out[i * 4 + 3] = (uint8_t)((m->h[i] >> 24) & 0xFF);
    }
}

void ms_md5_hex(const uint8_t digest[16], char out[33])
{
    static const char *hx = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i * 2] = hx[digest[i] >> 4];
        out[i * 2 + 1] = hx[digest[i] & 15];
    }
    out[32] = 0;
}

void ms_md5_buf(const void *data, size_t n, uint8_t out[16])
{
    ms_md5_t m;
    ms_md5_init(&m);
    ms_md5_update(&m, data, n);
    ms_md5_final(&m, out);
}
