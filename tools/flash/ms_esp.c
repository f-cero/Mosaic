/* SPDX-License-Identifier: Apache-2.0 */
#include "ms_esp.h"

#include <stdio.h>
#include <string.h>

#include "ms_proto.h"

#define FLASH_BLOCK 0x1000u

static int send_cmd(ms_esp_t *t, uint8_t op, const void *payload, size_t n,
                    uint8_t *out, size_t cap, uint32_t *value, int timeout_ms)
{
    uint8_t frame[MS_FRAME_MAX];
    size_t len = ms_packet_build(frame, sizeof frame, op, payload, n,
                                 ms_checksum((const uint8_t *)payload, n));
    if (!len) return -2;
    if (ms_ser_write(t->ser, frame, (int)len) != (int)len) return -3;

    uint8_t acc[MS_FRAME_MAX];
    size_t used = 0;
    for (int guard = 0; guard < 128; guard++) {
        uint8_t chunk[1024];
        int rc = ms_ser_read(t->ser, chunk, (int)sizeof chunk, timeout_ms);
        if (rc < 0) return -4;
        if (rc == 0) return -5;
        for (int i = 0; i < rc; i++) {
            if (chunk[i] == MS_SLIP_END) {
                uint8_t body[MS_PKT_MAX + 8];
                long n2;
                if (!used) continue;
                n2 = ms_slip_decode(acc, used, body, sizeof body);
                used = 0;
                if (n2 < 8) continue;
                {
                    uint8_t dir = 0, rop = 0;
                    int got = ms_packet_parse(body, (size_t)n2, &dir, &rop, value, out, cap);
                    if (got < 0) continue;
                    if (rop == op) return got;
                }
            } else if (used < sizeof acc) {
                acc[used++] = chunk[i];
            }
        }
        timeout_ms = 200;
    }
    return -6;
}

int ms_esp_sync(ms_esp_t *t, int attempts)
{
    static const uint8_t magic[4] = {0x07, 0x07, 0x12, 0x20};
    uint8_t out[16];
    for (int i = 0; i < attempts; i++) {
        uint32_t value = 0;
        int got = send_cmd(t, MS_OP_SYNC, magic, sizeof magic, out, sizeof out,
                           &value, 250);
        if (got >= 0 && value == 0) return 0;
        ms_ser_flush(t->ser);
        ms_ser_sleep_ms(60);
    }
    return -10;
}

int ms_esp_connect(ms_esp_t *t, ms_serial_t *ser, int baud, int reset)
{
    memset(t, 0, sizeof *t);
    t->ser = ser;
    t->baud = baud;
    if (reset) {
        /* Classic auto-reset: EN low, IO0 low, release EN, release IO0. Boards
         * without the transistor pair ignore this and stay in the app. */
        ms_ser_dtr_rts(ser, 0, 1);
        ms_ser_sleep_ms(100);
        ms_ser_dtr_rts(ser, 1, 1);
        ms_ser_sleep_ms(50);
        ms_ser_dtr_rts(ser, 0, 0);
        ms_ser_sleep_ms(50);
    }
    ms_ser_flush(ser);
    return ms_esp_sync(t, 12);
}

int ms_esp_read_reg(ms_esp_t *t, uint32_t addr, uint32_t *value)
{
    uint8_t req[4];
    uint8_t out[8];
    req[0] = (uint8_t)(addr & 0xFF);
    req[1] = (uint8_t)((addr >> 8) & 0xFF);
    req[2] = (uint8_t)((addr >> 16) & 0xFF);
    req[3] = (uint8_t)((addr >> 24) & 0xFF);
    int got = send_cmd(t, MS_OP_READ_REG, req, 4, out, sizeof out, value, 300);
    if (got < 0) return got;
    if (*value != 0) return -20;
    if (got < 4) return -21;
    *value = (uint32_t)out[0] | ((uint32_t)out[1] << 8) | ((uint32_t)out[2] << 16) |
             ((uint32_t)out[3] << 24);
    return 0;
}

int ms_esp_change_baud(ms_esp_t *t, int baud)
{
    uint8_t req[4];
    uint8_t out[8];
    uint32_t value = 0;
    req[0] = (uint8_t)(baud & 0xFF);
    req[1] = (uint8_t)((baud >> 8) & 0xFF);
    req[2] = (uint8_t)((baud >> 16) & 0xFF);
    req[3] = (uint8_t)((baud >> 24) & 0xFF);
    int got = send_cmd(t, MS_OP_CHANGE_BAUD, req, 4, out, sizeof out, &value, 500);
    if (got < 0 || value != 0) return -30;
    if (ms_ser_set_baud(t->ser, baud) != 0) return -31;
    ms_ser_sleep_ms(50);
    t->baud = baud;
    return ms_esp_sync(t, 10);
}

int ms_esp_erase(ms_esp_t *t, uint32_t offset, uint32_t size)
{
    uint8_t req[20];
    uint8_t out[8];
    uint32_t value = 0;
    memset(req, 0, sizeof req);
    req[0] = (uint8_t)(size & 0xFF);
    req[1] = (uint8_t)((size >> 8) & 0xFF);
    req[2] = (uint8_t)((size >> 16) & 0xFF);
    req[3] = (uint8_t)((size >> 24) & 0xFF);
    req[4] = (uint8_t)(offset & 0xFF);
    req[5] = (uint8_t)((offset >> 8) & 0xFF);
    req[6] = (uint8_t)((offset >> 16) & 0xFF);
    req[7] = (uint8_t)((offset >> 24) & 0xFF);
    int got = send_cmd(t, MS_OP_ERASE, req, 16, out, sizeof out, &value, 120000);
    if (got < 0 || value != 0) return -40;
    return 0;
}

int ms_esp_flash_write(ms_esp_t *t, uint32_t offset, const uint8_t *data, uint32_t len,
                       ms_progress_fn cb, void *ctx)
{
    uint8_t req[24];
    uint8_t out[16];
    uint32_t value = 0;
    uint32_t blocks = (len + FLASH_BLOCK - 1) / FLASH_BLOCK;
    uint8_t buf[FLASH_BLOCK + 16];

    if (!len) return 0;

    memset(req, 0, sizeof req);
    req[0] = (uint8_t)(len & 0xFF);
    req[1] = (uint8_t)((len >> 8) & 0xFF);
    req[2] = (uint8_t)((len >> 16) & 0xFF);
    req[3] = (uint8_t)((len >> 24) & 0xFF);
    req[4] = (uint8_t)(blocks & 0xFF);
    req[5] = (uint8_t)((blocks >> 8) & 0xFF);
    req[6] = (uint8_t)((blocks >> 16) & 0xFF);
    req[7] = (uint8_t)((blocks >> 24) & 0xFF);
    req[8] = (uint8_t)(FLASH_BLOCK & 0xFF);
    req[9] = (uint8_t)((FLASH_BLOCK >> 8) & 0xFF);
    req[12] = (uint8_t)(offset & 0xFF);
    req[13] = (uint8_t)((offset >> 8) & 0xFF);
    req[14] = (uint8_t)((offset >> 16) & 0xFF);
    req[15] = (uint8_t)((offset >> 24) & 0xFF);
    if (send_cmd(t, MS_OP_FLASH_BEGIN, req, 20, out, sizeof out, &value, 30000) < 0 ||
        value != 0)
        return -50;

    for (uint32_t seq = 0; seq < blocks; seq++) {
        uint32_t at = seq * FLASH_BLOCK;
        uint32_t take = len - at < FLASH_BLOCK ? len - at : FLASH_BLOCK;
        uint32_t pad = (take + 15u) & ~15u;
        memset(buf, 0xFF, sizeof buf);
        memcpy(buf + 16, data + at, take);
        buf[0] = (uint8_t)(take & 0xFF);
        buf[1] = (uint8_t)((take >> 8) & 0xFF);
        buf[2] = (uint8_t)((take >> 16) & 0xFF);
        buf[3] = (uint8_t)((take >> 24) & 0xFF);
        buf[4] = (uint8_t)(seq & 0xFF);
        buf[5] = (uint8_t)((seq >> 8) & 0xFF);
        buf[6] = (uint8_t)((seq >> 16) & 0xFF);
        buf[7] = (uint8_t)((seq >> 24) & 0xFF);
        value = 0;
        if (send_cmd(t, MS_OP_FLASH_DATA, buf, 16 + pad, out, sizeof out, &value, 15000) < 0 ||
            value != 0)
            return -51;
        if (cb) cb(ctx, at + take, len);
    }

    memset(req, 0, sizeof req); /* reboot = 0: stay in the loader */
    value = 0;
    if (send_cmd(t, MS_OP_FLASH_END, req, 4, out, sizeof out, &value, 30000) < 0 ||
        value != 0)
        return -52;
    return 0;
}

int ms_esp_md5(ms_esp_t *t, uint32_t offset, uint32_t size, char out[33])
{
    uint8_t req[16];
    uint8_t buf[64];
    uint32_t value = 0;
    memset(req, 0, sizeof req);
    req[0] = (uint8_t)(offset & 0xFF);
    req[1] = (uint8_t)((offset >> 8) & 0xFF);
    req[2] = (uint8_t)((offset >> 16) & 0xFF);
    req[3] = (uint8_t)((offset >> 24) & 0xFF);
    req[4] = (uint8_t)(size & 0xFF);
    req[5] = (uint8_t)((size >> 8) & 0xFF);
    req[6] = (uint8_t)((size >> 16) & 0xFF);
    req[7] = (uint8_t)((size >> 24) & 0xFF);
    int got = send_cmd(t, MS_OP_MD5, req, 16, buf, sizeof buf, &value, 15000);
    if (got < 32) return -60;
    memcpy(out, buf, 32);
    out[32] = 0;
    return 0;
}

int ms_esp_reset(ms_esp_t *t)
{
    uint8_t req[4] = {1, 0, 0, 0}; /* reboot after flash end */
    uint8_t out[8];
    uint32_t value = 0;
    int got = send_cmd(t, MS_OP_FLASH_END, req, 4, out, sizeof out, &value, 5000);
    return got < 0 ? -70 : 0;
}

const char *ms_esp_strerror(int code)
{
    switch (code) {
    case 0: return "ok";
    case -1: return "port open failed";
    case -2: return "packet too large";
    case -3: return "write failed";
    case -4: return "read failed";
    case -5: return "no response (wrong port, or board not in download mode)";
    case -6: return "unexpected response";
    case -10: return "sync failed — board did not answer the ROM loader";
    case -20: return "command rejected";
    case -21: return "short register reply";
    case -30: return "baud change rejected";
    case -31: return "host failed to switch baud";
    case -40: return "erase rejected";
    case -50: return "flash begin rejected";
    case -51: return "flash block rejected";
    case -52: return "flash end rejected";
    case -60: return "md5 region rejected";
    case -70: return "reset command failed";
    default: return "unknown error";
    }
}
