/* SPDX-License-Identifier: Apache-2.0 */
/* A session with the ESP ROM bootloader: sync, register reads, baud change,
 * flash write and MD5 verification. Everything is synchronous here because
 * the CLI is a foreground tool; the device protocol itself stays async. */
#ifndef MS_ESP_H
#define MS_ESP_H

#include <stdint.h>

#include "ms_serial.h"

typedef struct {
    ms_serial_t *ser;
    int baud;
    int strict_status; /* read the trailing status byte some ROMs send */
} ms_esp_t;

typedef void (*ms_progress_fn)(void *ctx, uint32_t done, uint32_t total);

/* Enters the ROM loader via DTR/RTS and SYNCs. Returns 0 or a negative code. */
int ms_esp_connect(ms_esp_t *t, ms_serial_t *ser, int baud, int reset);
int ms_esp_sync(ms_esp_t *t, int attempts);
int ms_esp_read_reg(ms_esp_t *t, uint32_t addr, uint32_t *value);
int ms_esp_change_baud(ms_esp_t *t, int baud);
int ms_esp_erase(ms_esp_t *t, uint32_t offset, uint32_t size);
int ms_esp_flash_write(ms_esp_t *t, uint32_t offset, const uint8_t *data, uint32_t len,
                       ms_progress_fn cb, void *ctx);
int ms_esp_md5(ms_esp_t *t, uint32_t offset, uint32_t size, char out[33]);
int ms_esp_reset(ms_esp_t *t);

const char *ms_esp_strerror(int code);

#endif
