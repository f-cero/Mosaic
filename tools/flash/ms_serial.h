/* SPDX-License-Identifier: Apache-2.0 */
/* Blocking-with-timeout serial I/O. termios on POSIX, Win32 comm on Windows. */
#ifndef MS_SERIAL_H
#define MS_SERIAL_H

#if defined(_WIN32)
#include <windows.h>
typedef struct {
    HANDLE h;
    char path[64];
    int baud;
    int is_open;
} ms_serial_t;
#else
typedef struct {
    int fd;
    char path[64];
    int baud;
    int is_open;
} ms_serial_t;
#endif

int ms_ser_open(ms_serial_t *s, const char *path, int baud);
void ms_ser_close(ms_serial_t *s);
int ms_ser_set_baud(ms_serial_t *s, int baud);
/* >0 bytes read, 0 on timeout, <0 on error. */
int ms_ser_read(ms_serial_t *s, void *buf, int n, int timeout_ms);
int ms_ser_write(ms_serial_t *s, const void *buf, int n);
int ms_ser_flush(ms_serial_t *s);
int ms_ser_dtr_rts(ms_serial_t *s, int dtr, int rts);
/* 1 readable, 0 timeout, -1 error. */
int ms_ser_wait(ms_serial_t *s, int timeout_ms);
void ms_ser_sleep_ms(int ms);

#endif
