/* SPDX-License-Identifier: Apache-2.0 */
/* Serial port, packets and hashes for mosaic-flash. No dependencies:
 * termios on POSIX, Win32 comm API on Windows. */
#ifndef MS_PROTO_H
#define MS_PROTO_H

#include <stddef.h>
#include <stdint.h>

/* ---- ESP ROM bootloader opcodes ---------------------------------------- */
#define MS_OP_FLASH_BEGIN 0x02
#define MS_OP_FLASH_DATA  0x03
#define MS_OP_FLASH_END   0x04
#define MS_OP_MEM_BEGIN   0x05
#define MS_OP_MEM_END     0x06
#define MS_OP_MEM_DATA    0x07
#define MS_OP_SYNC        0x08
#define MS_OP_WRITE_REG   0x09
#define MS_OP_READ_REG    0x0A
#define MS_OP_SPI_PARAMS  0x0B
#define MS_OP_SPI_ATTACH  0x0D
#define MS_OP_CHANGE_BAUD 0x0F
#define MS_OP_MD5         0x13
#define MS_OP_SEC_INFO    0x14
#define MS_OP_ERASE       0xD0

#define MS_PKT_MAX 8192
#define MS_FRAME_MAX (MS_PKT_MAX * 2 + 16)

/* ---- SLIP -------------------------------------------------------------- */
#define MS_SLIP_END 0xC0
#define MS_SLIP_ESC 0xDB
#define MS_SLIP_ESC_END 0xDC
#define MS_SLIP_ESC_ESC 0xDD

size_t ms_slip_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap);
/* Returns bytes decoded, or -1 on malformed escape, -2 if the output would
 * overflow cap. Input is one frame with or without its END byte. */
long ms_slip_decode(const uint8_t *in, size_t n, uint8_t *out, size_t cap);

/* ---- packets ----------------------------------------------------------- */
/* A request is  <0x00> op size_le16 value_le32 payload...  with value being
 * the checksum of the payload. A response has dir 0x01, the same op, and
 * value 0 for OK or an error code. */
size_t ms_packet_build(uint8_t *out, size_t cap, uint8_t op, const void *payload,
                       size_t n, uint32_t value);
int ms_packet_parse(const uint8_t *frame, size_t n, uint8_t *dir, uint8_t *op,
                    uint32_t *value, uint8_t *payload, size_t cap);

uint32_t ms_checksum(const uint8_t *p, size_t n);
uint32_t ms_crc32(const void *p, size_t n);

/* ---- MD5 (RFC 1321) — used to verify what landed on the chip ----------- */
typedef struct {
    uint32_t h[4];
    uint64_t bits;
    uint8_t block[64];
    size_t used;
} ms_md5_t;

void ms_md5_init(ms_md5_t *m);
void ms_md5_update(ms_md5_t *m, const void *data, size_t n);
void ms_md5_final(ms_md5_t *m, uint8_t out[16]);
void ms_md5_hex(const uint8_t digest[16], char out[33]);
/* One-shot convenience. */
void ms_md5_buf(const void *data, size_t n, uint8_t out[16]);

#endif
