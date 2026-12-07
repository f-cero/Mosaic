/* SPDX-License-Identifier: Apache-2.0 */
#include "ms_mrom.h"

#include <stdio.h>
#include <string.h>

#include "ms_proto.h"

#define HDR 48
#define SEG 40

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int ms_mrom_parse(const void *buf, size_t n, ms_mrom_t *out)
{
    const uint8_t *p = (const uint8_t *)buf;
    uint16_t hlen;
    uint64_t end;

    memset(out, 0, sizeof *out);
    if (n < HDR || memcmp(p, MS_MROM_MAGIC, 6) != 0) return -1;
    if (rd16(p + 8) != 1) return -2;
    hlen = rd16(p + 10);
    if (hlen < HDR || hlen > n) return -3;

    memcpy(out->chip, p + 12, 15);
    out->chip[15] = 0;
    out->node = p[28];
    out->rom_id = rd32(p + 32);
    out->flags = rd32(p + 36);
    out->count = rd16(p + 40);
    if (out->count == 0 || out->count > MS_MROM_MAX_SEG) return -4;
    if ((size_t)hlen + (size_t)out->count * SEG > n) return -5;

    for (uint16_t i = 0; i < out->count; i++) {
        const uint8_t *s = p + hlen + (size_t)i * SEG;
        ms_mrom_seg_t *g = &out->seg[i];
        g->offset = rd32(s);
        g->size = rd32(s + 4);
        g->crc = rd32(s + 8);
        g->file = rd32(s + 12);
        memcpy(g->name, s + 16, MS_MROM_NAME - 1);
        g->name[MS_MROM_NAME - 1] = 0;
        if (g->size == 0) return -6;
        if ((uint64_t)g->file + g->size > n) return -9;
        end = (uint64_t)g->offset + g->size;
        if (end > 0x1000000ull) return -7;      /* 16 MB ceiling */
        for (uint16_t k = 0; k < i; k++) {
            uint64_t a0 = g->offset, a1 = end;
            uint64_t b0 = out->seg[k].offset;
            uint64_t b1 = b0 + out->seg[k].size;
            if (a0 < b1 && b0 < a1) return -8;
        }
    }
    out->total = n;
    out->data = p;
    return 0;
}

const uint8_t *ms_mrom_segment(const ms_mrom_t *m, int i, uint32_t *size)
{
    if (i < 0 || i >= m->count) return NULL;
    if (size) *size = m->seg[i].size;
    return m->data + m->seg[i].file;
}

uint64_t ms_mrom_span(const ms_mrom_t *m)
{
    uint64_t hi = 0;
    for (uint16_t i = 0; i < m->count; i++) {
        uint64_t e = (uint64_t)m->seg[i].offset + m->seg[i].size;
        if (e > hi) hi = e;
    }
    return hi;
}

int ms_mrom_write(const char *path, const char *chip, uint8_t node, uint32_t rom_id,
                  const ms_mrom_in_t *seg, uint16_t count, char *err, size_t errcap)
{
    uint8_t hdr[HDR];
    FILE *f;

    if (count == 0 || count > MS_MROM_MAX_SEG) {
        snprintf(err, errcap, "segment count %u out of range", count);
        return -1;
    }
    for (uint16_t i = 0; i < count; i++) {
        uint64_t end = (uint64_t)seg[i].offset + seg[i].size;
        if (!seg[i].size) { snprintf(err, errcap, "%s: empty segment", seg[i].name); return -1; }
        if (seg[i].offset % 16) {
            snprintf(err, errcap, "%s: offset 0x%x is not 16-byte aligned", seg[i].name, seg[i].offset);
            return -1;
        }
        if (end > 0x1000000ull) {
            snprintf(err, errcap, "%s: runs past the 16 MB ceiling", seg[i].name);
            return -1;
        }
        for (uint16_t k = 0; k < i; k++) {
            uint64_t b0 = seg[k].offset, b1 = b0 + seg[k].size;
            if ((uint64_t)seg[i].offset < b1 && b0 < end) {
                snprintf(err, errcap, "%s overlaps %s", seg[i].name, seg[k].name);
                return -1;
            }
        }
    }
    if (strlen(chip) > 15) { snprintf(err, errcap, "chip name too long"); return -1; }

    memset(hdr, 0, sizeof hdr);
    memcpy(hdr, MS_MROM_MAGIC, 6);
    hdr[8] = 1;                      /* version */
    hdr[10] = (uint8_t)HDR;          /* header length */
    memcpy(hdr + 12, chip, strlen(chip));
    hdr[28] = node;
    for (int i = 0; i < 4; i++) hdr[32 + i] = (uint8_t)(rom_id >> (8 * i));
    hdr[40] = (uint8_t)count;

    f = fopen(path, "wb");
    if (!f) { snprintf(err, errcap, "cannot write %s", path); return -1; }
    if (fwrite(hdr, 1, sizeof hdr, f) != sizeof hdr) goto io;
    {
        uint32_t file = HDR + (uint32_t)count * SEG;
        char table[MS_MROM_MAX_SEG * SEG];
        memset(table, 0, sizeof table);
        for (uint16_t i = 0; i < count; i++) {
            uint8_t *s = (uint8_t *)table + (size_t)i * SEG;
            uint32_t crc = ms_crc32(seg[i].data, seg[i].size);
            for (int b = 0; b < 4; b++) {
                s[b]     = (uint8_t)(seg[i].offset >> (8 * b));
                s[4 + b] = (uint8_t)(seg[i].size >> (8 * b));
                s[8 + b] = (uint8_t)(crc >> (8 * b));
                s[12 + b] = (uint8_t)(file >> (8 * b));
            }
            snprintf((char *)s + 16, MS_MROM_NAME, "%s", seg[i].name);
            file += seg[i].size;
        }
        if (fwrite(table, 1, (size_t)count * SEG, f) != (size_t)count * SEG) goto io;
    }
    for (uint16_t i = 0; i < count; i++) {
        if (fwrite(seg[i].data, 1, seg[i].size, f) != seg[i].size) goto io;
    }
    if (fclose(f) != 0) { snprintf(err, errcap, "short write to %s", path); return -1; }
    return 0;
io:
    fclose(f);
    remove(path);
    snprintf(err, errcap, "I/O error writing %s", path);
    return -1;
}
