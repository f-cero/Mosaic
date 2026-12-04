/* SPDX-License-Identifier: Apache-2.0 */
#include "ms_flashjob.h"

#include <stdio.h>
#include <string.h>

#include "ms_proto.h"

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int ms_job_flash(ms_esp_t *t, const ms_mrom_t *m, ms_progress_fn cb, void *ctx,
                 char *err, size_t errcap)
{
    uint64_t total = ms_mrom_span(m);
    uint64_t done = 0;

    for (uint16_t i = 0; i < m->count; i++) {
        uint32_t size = 0;
        const uint8_t *seg = ms_mrom_segment(m, i, &size);
        uint32_t crc = ms_crc32(seg, size);
        int rc;

        if (crc != m->seg[i].crc) {
            snprintf(err, errcap, "%s: CRC mismatch in the file (%08x, header says %08x)",
                     m->seg[i].name, crc, m->seg[i].crc);
            return -2;
        }
        rc = ms_esp_flash_write(t, m->seg[i].offset, seg, size, NULL, NULL);
        if (rc != 0) {
            snprintf(err, errcap, "%s: %s", m->seg[i].name, ms_esp_strerror(rc));
            return -1;
        }
        done += size;
        if (cb) cb(ctx, (uint32_t)done, (uint32_t)total);
    }
    return ms_job_verify(t, m, err, errcap);
}

int ms_job_verify(ms_esp_t *t, const ms_mrom_t *m, char *err, size_t errcap)
{
    for (uint16_t i = 0; i < m->count; i++) {
        uint32_t size = 0;
        const uint8_t *seg = ms_mrom_segment(m, i, &size);
        uint8_t digest[16];
        char want[33];
        char got[33];

        ms_md5_buf(seg, size, digest);
        ms_md5_hex(digest, want);
        got[0] = 0;
        if (ms_esp_md5(t, m->seg[i].offset, size, got) != 0) {
            snprintf(err, errcap, "%s: the chip would not hash %u bytes at 0x%05x",
                     m->seg[i].name, size, m->seg[i].offset);
            return -1;
        }
        for (int k = 0; k < 32; k++) {
            if (lower((unsigned char)got[k]) != lower((unsigned char)want[k])) {
                snprintf(err, errcap,
                         "%s: flash does not match the file (chip %s, file %s)",
                         m->seg[i].name, got, want);
                return -3;
            }
        }
    }
    return 0;
}
