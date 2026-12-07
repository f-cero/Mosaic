/* SPDX-License-Identifier: Apache-2.0 */
/* .mrom: one file that says what to write where, with a CRC per segment so a
 * truncated download or a bad SD copy is caught before anything is erased. */
#ifndef MS_MROM_H
#define MS_MROM_H

#include <stddef.h>
#include <stdint.h>

#define MS_MROM_MAGIC "MSROM1"
#define MS_MROM_MAX_SEG 16
#define MS_MROM_NAME 24

typedef struct {
    uint32_t offset;   /* where it goes in flash */
    uint32_t size;
    uint32_t crc;
    uint32_t file;     /* where it sits inside the .mrom */
    char name[MS_MROM_NAME];
} ms_mrom_seg_t;

typedef struct {
    char chip[16];
    uint8_t node;
    uint32_t rom_id;      /* the id `ms build` prints for this composition */
    uint32_t flags;
    uint16_t count;
    ms_mrom_seg_t seg[MS_MROM_MAX_SEG];
    const uint8_t *data;  /* owned by the caller's buffer */
    size_t total;
} ms_mrom_t;

/* One segment to write: where, what, and what to call it. */
typedef struct {
    uint32_t offset;
    const void *data;
    uint32_t size;
    const char *name;
} ms_mrom_in_t;

/* Writes a .mrom. Rejects overlap, unaligned offsets, empty segments and
 * segments past the 16 MB ceiling before opening the file. */
int ms_mrom_write(const char *path, const char *chip, uint8_t node, uint32_t rom_id,
                  const ms_mrom_in_t *seg, uint16_t count, char *err, size_t errcap);

/* Parses and fully validates: magic, bounds, per-segment CRC, no overlap. */
int ms_mrom_parse(const void *buf, size_t n, ms_mrom_t *out);
const uint8_t *ms_mrom_segment(const ms_mrom_t *m, int i, uint32_t *size);
uint64_t ms_mrom_span(const ms_mrom_t *m);

#endif
