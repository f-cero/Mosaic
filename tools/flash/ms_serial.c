/* SPDX-License-Identifier: Apache-2.0 */
#define _DEFAULT_SOURCE 1
#include "ms_serial.h"

#include <string.h>

#if defined(_WIN32)

#include <stdio.h>

void ms_ser_sleep_ms(int ms) { Sleep((DWORD)ms); }

static int win_baud(int baud)
{
    switch (baud) {
    case 9600: return CBR_9600;
    case 19200: return CBR_19200;
    case 38400: return CBR_38400;
    case 57600: return CBR_57600;
    case 115200: return CBR_115200;
    case 230400: return 230400;
    case 460800: return 460800;
    case 921600: return 921600;
    default: return 0;
    }
}

int ms_ser_open(ms_serial_t *s, const char *path, int baud)
{
    char full[80];
    memset(s, 0, sizeof(*s));
    /* COM10 and above need the \\.\ prefix; harmless for COM1-9. */
    if (strncmp(path, "\\\\.\\", 4) == 0) snprintf(full, sizeof full, "%s", path);
    else snprintf(full, sizeof full, "\\\\.\\%s", path);

    s->h = CreateFileA(full, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (s->h == INVALID_HANDLE_VALUE) return -1;
    if (!SetupComm(s->h, 1 << 16, 1 << 16)) { CloseHandle(s->h); return -1; }
    snprintf(s->path, sizeof s->path, "%s", path);
    if (ms_ser_set_baud(s, baud) != 0) { ms_ser_close(s); return -1; }
    s->is_open = 1;
    return 0;
}

void ms_ser_close(ms_serial_t *s)
{
    if (s->is_open) CloseHandle(s->h);
    s->h = INVALID_HANDLE_VALUE;
    s->is_open = 0;
}

int ms_ser_set_baud(ms_serial_t *s, int baud)
{
    DCB dcb;
    int rate = win_baud(baud);
    if (!rate) return -1;
    memset(&dcb, 0, sizeof dcb);
    dcb.DCBlength = sizeof dcb;
    if (!GetCommState(s->h, &dcb)) return -1;
    dcb.BaudRate = (DWORD)rate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    if (!SetCommState(s->h, &dcb)) return -1;
    s->baud = baud;
    return 0;
}

int ms_ser_read(ms_serial_t *s, void *buf, int n, int timeout_ms)
{
    COMMTIMEOUTS to;
    DWORD got = 0;
    memset(&to, 0, sizeof to);
    to.ReadIntervalTimeout = 0;
    to.ReadTotalTimeoutMultiplier = 0;
    to.ReadTotalTimeoutConstant = (DWORD)(timeout_ms < 1 ? 1 : timeout_ms);
    if (!SetCommTimeouts(s->h, &to)) return -1;
    if (!ReadFile(s->h, buf, (DWORD)n, &got, NULL)) return -1;
    return (int)got;
}

int ms_ser_write(ms_serial_t *s, const void *buf, int n)
{
    const unsigned char *p = (const unsigned char *)buf;
    int done = 0;
    while (done < n) {
        DWORD put = 0;
        if (!WriteFile(s->h, p + done, (DWORD)(n - done), &put, NULL)) return -1;
        if (!put) return -1;
        done += (int)put;
    }
    return done;
}

int ms_ser_flush(ms_serial_t *s)
{
    PurgeComm(s->h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return 0;
}

int ms_ser_dtr_rts(ms_serial_t *s, int dtr, int rts)
{
    if (!EscapeCommFunction(s->h, dtr ? SETDTR : CLRDTR)) return -1;
    if (!EscapeCommFunction(s->h, rts ? SETRTS : CLRRTS)) return -1;
    return 0;
}

int ms_ser_wait(ms_serial_t *s, int timeout_ms)
{
    COMMTIMEOUTS to;
    DWORD errors = 0;
    COMSTAT st;
    (void)to;
    if (!ClearCommError(s->h, &errors, &st)) return -1;
    if (st.cbInQue > 0) return 1;
    Sleep((DWORD)(timeout_ms < 1 ? 1 : timeout_ms));
    if (!ClearCommError(s->h, &errors, &st)) return -1;
    return st.cbInQue > 0 ? 1 : 0;
}

#else /* POSIX */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

void ms_ser_sleep_ms(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static speed_t posix_baud(int baud)
{
    switch (baud) {
    case 9600: return B9600;
    case 19200: return B19200;
    case 38400: return B38400;
    case 57600: return B57600;
    case 115200: return B115200;
    case 230400: return B230400;
#ifdef B460800
    case 460800: return B460800;
#endif
#ifdef B921600
    case 921600: return B921600;
#endif
#ifdef B1000000
    case 1000000: return B1000000;
#endif
#ifdef B1500000
    case 1500000: return B1500000;
#endif
#ifdef B2000000
    case 2000000: return B2000000;
#endif
    default: return (speed_t)0;
    }
}

int ms_ser_open(ms_serial_t *s, const char *path, int baud)
{
    memset(s, 0, sizeof(*s));
    s->fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (s->fd < 0) return -1;
    snprintf(s->path, sizeof s->path, "%s", path);
    if (ms_ser_set_baud(s, baud) != 0) { close(s->fd); s->fd = -1; return -1; }
    s->is_open = 1;
    return 0;
}

void ms_ser_close(ms_serial_t *s)
{
    if (s->is_open) close(s->fd);
    s->fd = -1;
    s->is_open = 0;
}

int ms_ser_set_baud(ms_serial_t *s, int baud)
{
    struct termios tio;
    speed_t sp = posix_baud(baud);
    if (!sp) return -1;
    if (tcgetattr(s->fd, &tio) != 0) return -1;
    cfmakeraw(&tio);
    tio.c_cflag &= ~(tcflag_t)(PARENB | CSTOPB | CSIZE);
#ifdef CRTSCTS
    tio.c_cflag &= ~(tcflag_t)CRTSCTS;
#endif
    tio.c_cflag |= CS8 | CLOCAL | CREAD;
    tio.c_iflag &= ~(tcflag_t)(IXON | IXOFF | IXANY);
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    if (cfsetispeed(&tio, sp) != 0 || cfsetospeed(&tio, sp) != 0) return -1;
    if (tcsetattr(s->fd, TCSANOW, &tio) != 0) return -1;
    tcflush(s->fd, TCIOFLUSH);
    s->baud = baud;
    return 0;
}

int ms_ser_read(ms_serial_t *s, void *buf, int n, int timeout_ms)
{
    if (ms_ser_wait(s, timeout_ms) <= 0) return 0;
    ssize_t got = read(s->fd, buf, (size_t)n);
    if (got < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    return (int)got;
}

int ms_ser_write(ms_serial_t *s, const void *buf, int n)
{
    const unsigned char *p = (const unsigned char *)buf;
    int done = 0;
    while (done < n) {
        ssize_t put = write(s->fd, p + done, (size_t)(n - done));
        if (put < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                fd_set wf;
                struct timeval tv = {0, 100000};
                FD_ZERO(&wf);
                FD_SET(s->fd, &wf);
                select(s->fd + 1, NULL, &wf, NULL, &tv);
                continue;
            }
            return -1;
        }
        done += (int)put;
    }
    return done;
}

int ms_ser_flush(ms_serial_t *s)
{
    tcflush(s->fd, TCIOFLUSH);
    return 0;
}

int ms_ser_dtr_rts(ms_serial_t *s, int dtr, int rts)
{
    int bits = 0, clears = 0;
    if (dtr) bits |= TIOCM_DTR; else clears |= TIOCM_DTR;
    if (rts) bits |= TIOCM_RTS; else clears |= TIOCM_RTS;
    if (bits && ioctl(s->fd, TIOCMBIS, &bits) < 0) return -1;
    if (clears && ioctl(s->fd, TIOCMBIC, &clears) < 0) return -1;
    return 0;
}

int ms_ser_wait(ms_serial_t *s, int timeout_ms)
{
    fd_set rf;
    struct timeval tv;
    int rc;
    FD_ZERO(&rf);
    FD_SET(s->fd, &rf);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    rc = select(s->fd + 1, &rf, NULL, NULL, &tv);
    if (rc < 0) return (errno == EINTR) ? 0 : -1;
    return rc > 0 ? 1 : 0;
}

#endif
