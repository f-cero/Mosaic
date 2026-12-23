/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/net_udp.c: see net_udp.h. Non-blocking on purpose: a host that
 * blocks on one client's socket stops simulating for everyone, which is the
 * classic way an authoritative server acquires 200 ms of unexplained lag. */
#include "net_udp.h"
#include <string.h>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  define MS_CLOSE(fd) closesocket(fd)
#  define MS_WOULDBLOCK(e) ((e) == WSAEWOULDBLOCK)
#else
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <time.h>
#  include <unistd.h>
#  define MS_CLOSE(fd) close(fd)
#  define MS_WOULDBLOCK(e) ((e) == EAGAIN || (e) == EWOULDBLOCK)
#endif

static int set_nonblock(int fd)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(fd, FIONBIO, &on) == 0 ? 0 : -1;
#else
    const int fl = fcntl(fd, F_GETFL, 0);
    return fl < 0 ? -1 : fcntl(fd, F_SETFL, fl | O_NONBLOCK);
#endif
}

static void to_sin(const ms_udp_addr_t *a, struct sockaddr_in *s)
{
    memset(s, 0, sizeof(*s));
    s->sin_family = AF_INET;
    s->sin_addr.s_addr = a->addr;
    s->sin_port = htons(a->port);
}

int ms_udp_open(ms_udp_t *u, const char *bind_addr, int port)
{
    if (!u) return -1;
    memset(u, 0, sizeof(*u));
    u->fd = -1;
#ifdef _WIN32
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return -1;
#endif
    const int fd = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof(on));
    /* One second of state packets is a few KiB; ask for room so a slow reader
     * drops a packet rather than the whole backlog. */
    int rcv = 1 << 20;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, (const char *)&rcv, sizeof(rcv));

    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = (bind_addr && *bind_addr) ? inet_addr(bind_addr) : htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0) { MS_CLOSE(fd); return -1; }

    socklen_t al = sizeof(a);
    if (getsockname(fd, (struct sockaddr *)&a, &al) != 0) { MS_CLOSE(fd); return -1; }
    u->port = ntohs(a.sin_port);
    if (set_nonblock(fd) != 0) { MS_CLOSE(fd); return -1; }
    u->fd = fd;
    return 0;
}

int ms_udp_connect(ms_udp_t *u, const char *host, int port)
{
    if (!u || u->fd < 0 || !host) return -1;
    ms_udp_addr_t a;
    memset(&a, 0, sizeof(a));
    a.addr = inet_addr(host);
    a.port = (uint16_t)port;
    a.fam = AF_INET;
    if (a.addr == 0xFFFFFFFFu) return -1;    /* INADDR_NONE */
    u->def = a;
    u->have_def = 1;
    return 0;
}

void ms_udp_close(ms_udp_t *u)
{
    if (!u) return;
    if (u->fd >= 0) MS_CLOSE(u->fd);
    u->fd = -1;
}

int ms_udp_bind_slot(ms_udp_t *u, int slot, const ms_udp_addr_t *a)
{
    if (!u || !a || slot < 0 || slot >= MS_NET_MAX_CLIENTS) return -1;
    u->peer[slot] = *a;
    u->used[slot] = 1;
    return 0;
}

int ms_udp_slot_of(const ms_udp_t *u, const ms_udp_addr_t *a)
{
    if (!u || !a) return -1;
    for (int i = 0; i < MS_NET_MAX_CLIENTS; i++)
        if (u->used[i] && u->peer[i].addr == a->addr && u->peer[i].port == a->port)
            return i;
    return -1;
}

int ms_udp_send_slot(ms_udp_t *u, int slot, const uint8_t *b, size_t n)
{
    if (!u || u->fd < 0 || slot < 0 || slot >= MS_NET_MAX_CLIENTS || !u->used[slot]) return -1;
    struct sockaddr_in s;
    to_sin(&u->peer[slot], &s);
    const int r = (int)sendto(u->fd, (const char *)b, n, 0, (struct sockaddr *)&s, sizeof(s));
    return r == (int)n ? 0 : -1;
}

int ms_udp_send(ms_udp_t *u, const uint8_t *b, size_t n)
{
    if (!u || u->fd < 0 || !u->have_def) return -1;
    struct sockaddr_in s;
    to_sin(&u->def, &s);
    const int r = (int)sendto(u->fd, (const char *)b, n, 0, (struct sockaddr *)&s, sizeof(s));
    return r == (int)n ? 0 : -1;
}

int ms_udp_recv(ms_udp_t *u, uint8_t *b, size_t cap, ms_udp_addr_t *from)
{
    if (!u || u->fd < 0) return -1;
    struct sockaddr_in s;
    socklen_t sl = sizeof(s);
    const int r = (int)recvfrom(u->fd, (char *)b, cap, 0, (struct sockaddr *)&s, &sl);
    if (r < 0) {
#ifdef _WIN32
        const int e = WSAGetLastError();
#else
        const int e = errno;
#endif
        return MS_WOULDBLOCK(e) ? 0 : -1;
    }
    if (from) {
        from->addr = s.sin_addr.s_addr;
        from->port = ntohs(s.sin_port);
        from->fam = AF_INET;
    }
    return r;
}

uint64_t ms_udp_now_us(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64() * 1000u;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)(ts.tv_nsec / 1000);
#endif
}

void ms_udp_sleep_us(uint64_t us)
{
#ifdef _WIN32
    Sleep((DWORD)(us / 1000u));
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(us / 1000000u);
    ts.tv_nsec = (long)((us % 1000000u) * 1000u);
    nanosleep(&ts, NULL);
#endif
}
