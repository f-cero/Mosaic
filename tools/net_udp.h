/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/net_udp.h: UDP as a Topology A transport.
 *
 * docs/23 splits the two halves deliberately: the netcore knows WHAT a packet
 * means, and the transport knows WHO sent it. This file is the second half. A
 * slot is bound to an address when the host grants it, and a packet claiming a
 * slot it does not own is dropped here — before the netcore sees it — because
 * that is an addressing fact, not a protocol rule. */
#ifndef MOSAIC_TOOLS_NET_UDP_H
#define MOSAIC_TOOLS_NET_UDP_H
#include <stdint.h>
#include <stddef.h>
#include "mosaic/ms_net.h"

typedef struct { uint32_t addr; uint16_t port, fam; } ms_udp_addr_t;

typedef struct {
    int fd;
    uint16_t port;                          /* as bound, host order          */
    ms_udp_addr_t peer[MS_NET_MAX_CLIENTS];
    uint8_t used[MS_NET_MAX_CLIENTS];
    ms_udp_addr_t def;
    uint8_t have_def;
} ms_udp_t;

int  ms_udp_open(ms_udp_t *u, const char *bind_addr, int port);  /* 0 = any */
int  ms_udp_connect(ms_udp_t *u, const char *host, int port);
void ms_udp_close(ms_udp_t *u);

int  ms_udp_bind_slot(ms_udp_t *u, int slot, const ms_udp_addr_t *a);
int  ms_udp_slot_of(const ms_udp_t *u, const ms_udp_addr_t *a);
int  ms_udp_send_slot(ms_udp_t *u, int slot, const uint8_t *b, size_t n);
int  ms_udp_send(ms_udp_t *u, const uint8_t *b, size_t n);

/* 1 = a datagram, 0 = nothing waiting, -1 = socket error. `from` may be NULL. */
int  ms_udp_recv(ms_udp_t *u, uint8_t *b, size_t cap, ms_udp_addr_t *from);

uint64_t ms_udp_now_us(void);
void ms_udp_sleep_us(uint64_t us);

#endif
