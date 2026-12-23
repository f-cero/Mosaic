/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_device.h: modular console descriptors (device.conf).
 * A console is a core plus any mix of CYD displays, audio nodes, I/O and
 * storage, each on its own SPI chip-select. */
#ifndef MOSAIC_MS_DEVICE_H
#define MOSAIC_MS_DEVICE_H
#include "mosaic/ms_limits.h"
#include "mosaic/ms_link.h"
#include "mosaic/ms_prefs.h"
#include <stdint.h>
#include <stddef.h>

typedef struct {
    char name[24];
    uint8_t role, cs_pin, irq_pin, caps;
    uint16_t width, height;
} ms_node_t;

typedef struct {
    char name[32], chip[24];
    uint8_t node_count, core_node;
    ms_node_t nodes[MS_LINK_MAX_NODES];
    uint32_t spi_hz;
    uint8_t storage_sd, storage_cart, wifi, bt;
    /* PLAT-024 / docs/46: the console's own motion policy. Comfort belongs to
     * the device and the person, so this can veto a cart and a cart cannot
     * override it. motion_sens_q8 is 256 = 1.0. */
    uint8_t  motion_on;
    uint16_t motion_sens_q8;
} ms_device_t;

int  ms_device_parse(ms_device_t *d, const char *text, size_t bytes);

/* The device config's contribution to a player's settings (docs/46): a baseline
 * with the console's own sensitivity, and motion off if the machine says so. It
 * lives here rather than in ms_prefs.h because ms_prefs.h must stay free of
 * ms_link.h — both headers name an ms_frame_t, and a file that includes both
 * would collide. */
void ms_prefs_from_device(const ms_device_t *d, ms_prefs_t *p);
int  ms_device_add(ms_device_t *d, const char *name, int role, int cs);
int  ms_device_role_count(const ms_device_t *d, int role);
const char *ms_device_summary(const ms_device_t *d, char *buf, size_t cap);

#endif
