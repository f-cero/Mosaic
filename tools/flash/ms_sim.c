/* SPDX-License-Identifier: Apache-2.0 */
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE 1

#include "ms_sim.h"

#if !defined(_WIN32)

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "ms_proto.h"

struct ms_sim {
    int master;
    char path[64];
    uint8_t *flash;
    uint32_t size;
    uint32_t cursor;
    int lie;
    volatile int stop;
    pthread_t thread;
};

static void reply(ms_sim_t *s, uint8_t op, const void *payload, size_t n)
{
    uint8_t frame[MS_FRAME_MAX];
    size_t len = ms_packet_build(frame, sizeof frame, op, payload, n, 0);
    if (len) {
        if (write(s->master, frame, len) < 0) { /* peer gone */ }
    }
}

static void handle(ms_sim_t *s, const uint8_t *body, size_t n)
{
    uint8_t dir = 0, op = 0;
    uint32_t value = 0;
    uint8_t payload[MS_PKT_MAX];
    int got = ms_packet_parse(body, n, &dir, &op, &value, payload, sizeof payload);
    if (got < 0) return;

    switch (op) {
    case MS_OP_SYNC: {
        static const uint8_t magic[4] = {0x07, 0x07, 0x12, 0x20};
        reply(s, MS_OP_SYNC, magic, sizeof magic);
        break;
    }
    case MS_OP_READ_REG: {
        uint32_t addr = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                        ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
        uint32_t v = (addr == 0x40001000u) ? 0x00f01d83u : 0;
        uint8_t out[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
        reply(s, MS_OP_READ_REG, out, 4);
        break;
    }
    case MS_OP_FLASH_BEGIN: {
        uint32_t offset = (uint32_t)payload[12] | ((uint32_t)payload[13] << 8) |
                          ((uint32_t)payload[14] << 16) | ((uint32_t)payload[15] << 24);
        s->cursor = offset;
        reply(s, MS_OP_FLASH_BEGIN, NULL, 0);
        break;
    }
    case MS_OP_FLASH_DATA: {
        uint32_t len = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8);
        uint32_t seq = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8);
        uint32_t at = s->cursor + seq * 0x1000u;
        uint32_t copy = len;
        if (at >= s->size) copy = 0;
        else if (at + copy > s->size) copy = s->size - at;
        if (copy) memcpy(s->flash + at, payload + 16, copy);
        reply(s, MS_OP_FLASH_DATA, NULL, 0);
        break;
    }
    case MS_OP_FLASH_END:
    case MS_OP_CHANGE_BAUD:
    case MS_OP_ERASE: {
        if (op == MS_OP_ERASE) {
            uint32_t size = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                            ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
            uint32_t off = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
                           ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);
            if (off < s->size) {
                uint32_t n2 = (off + size > s->size) ? s->size - off : size;
                memset(s->flash + off, 0xFF, n2);
            }
        }
        reply(s, op, NULL, 0);
        break;
    }
    case MS_OP_MD5: {
        uint32_t off = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                       ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
        uint32_t len = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
                       ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);
        uint8_t digest[16];
        char hex[33];
        if (s->lie) {
            memset(hex, '0', 32);
            hex[32] = 0;
        } else {
            if (off > s->size) { off = 0; len = 0; }
            if (off + len > s->size) len = s->size - off;
            ms_md5_buf(s->flash + off, len, digest);
            ms_md5_hex(digest, hex);
        }
        reply(s, MS_OP_MD5, hex, 32);
        break;
    }
    default:
        reply(s, op, NULL, 0); /* unknown ops are acknowledged, like a stub */
        break;
    }
    (void)got;
}

static void *sim_loop(void *arg)
{
    ms_sim_t *s = (ms_sim_t *)arg;
    uint8_t acc[MS_FRAME_MAX * 2];
    size_t used = 0;

    while (!s->stop) {
        struct pollfd pfd = {s->master, POLLIN, 0};
        int rc = poll(&pfd, 1, 20);
        if (rc <= 0) continue;
        {
            uint8_t tmp[1024];
            ssize_t got = read(s->master, tmp, sizeof tmp);
            if (got <= 0) continue;
            for (ssize_t i = 0; i < got; i++) {
                if (tmp[i] == MS_SLIP_END) {
                    uint8_t body[MS_PKT_MAX + 8];
                    long n;
                    if (!used) continue;
                    n = ms_slip_decode(acc, used, body, sizeof body);
                    used = 0;
                    if (n >= 8) handle(s, body, (size_t)n);
                } else if (used < sizeof acc) {
                    acc[used++] = tmp[i];
                }
            }
        }
    }
    return NULL;
}

ms_sim_t *ms_sim_new(uint32_t flash_size)
{
    ms_sim_t *s = (ms_sim_t *)calloc(1, sizeof *s);
    struct termios tio;
    char *name;
    if (!s) return NULL;
    s->size = flash_size;
    s->flash = (uint8_t *)malloc(flash_size);
    if (!s->flash) { free(s); return NULL; }
    memset(s->flash, 0xFF, flash_size);

    s->master = posix_openpt(O_RDWR | O_NOCTTY);
    if (s->master < 0 || grantpt(s->master) != 0 || unlockpt(s->master) != 0) {
        free(s->flash);
        free(s);
        return NULL;
    }
    name = ptsname(s->master);
    if (!name) { free(s->flash); free(s); return NULL; }
    snprintf(s->path, sizeof s->path, "%s", name);
    if (tcgetattr(s->master, &tio) == 0) {
        cfmakeraw(&tio);
        tcsetattr(s->master, TCSANOW, &tio);
    }
    if (pthread_create(&s->thread, NULL, sim_loop, s) != 0) {
        free(s->flash);
        free(s);
        return NULL;
    }
    return s;
}

const char *ms_sim_path(const ms_sim_t *s) { return s->path; }

uint8_t *ms_sim_flash(ms_sim_t *s, uint32_t *size)
{
    if (size) *size = s->size;
    return s->flash;
}

void ms_sim_lie_about_md5(ms_sim_t *s, int on) { s->lie = on; }

void ms_sim_stop(ms_sim_t *s)
{
    if (!s) return;
    s->stop = 1;
    pthread_join(s->thread, NULL);
    close(s->master);
    s->master = -1;
}

void ms_sim_free(ms_sim_t *s)
{
    if (!s) return;
    if (!s->stop) ms_sim_stop(s);
    free(s->flash);
    free(s);
}

#endif
