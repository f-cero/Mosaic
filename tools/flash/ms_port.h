/* SPDX-License-Identifier: Apache-2.0 */
/* Port enumeration with a confidence level that is reported, never guessed. */
#ifndef MS_PORT_H
#define MS_PORT_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char path[64];     /* /dev/ttyACM0 or COM5 */
    uint16_t vid;
    uint16_t pid;
    char serial[40];   /* USB iSerial, empty when unknown */
    char desc[80];     /* driver/interface description when known */
} ms_port_t;

#define MS_PORT_MAX 32

/* Fills out[] and returns the count, or a negative value on failure. */
int ms_ports_list(ms_port_t *out, int cap);

const char *ms_vid_name(uint16_t vid);

/* 0 unknown / 1 bridge / 2 Espressif native USB. A handshake probe can
 * raise any of these to MS_CONF_MOSAIC once the device answers. */
enum { MS_CONF_UNKNOWN = 0, MS_CONF_BRIDGE = 1, MS_CONF_ESP_USB = 2, MS_CONF_MOSAIC = 3 };

int ms_port_confidence(const ms_port_t *p);
const char *ms_conf_name(int conf);

#endif
