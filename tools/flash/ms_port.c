/* SPDX-License-Identifier: Apache-2.0 */
#include "ms_port.h"

#include <stdio.h>
#include <string.h>

const char *ms_vid_name(uint16_t vid)
{
    switch (vid) {
    case 0x303A: return "Espressif";
    case 0x10C4: return "Silicon Labs CP210x";
    case 0x1A86: return "WCH CH34x";
    case 0x0403: return "FTDI";
    case 0x067B: return "Prolific PL2303";
    case 0x2341: return "Arduino";
    default: return "";
    }
}

int ms_port_confidence(const ms_port_t *p)
{
    if (p->vid == 0x303A) return MS_CONF_ESP_USB;
    if (ms_vid_name(p->vid)[0]) return MS_CONF_BRIDGE;
    return MS_CONF_UNKNOWN;
}

const char *ms_conf_name(int conf)
{
    switch (conf) {
    case MS_CONF_MOSAIC: return "mosaic";
    case MS_CONF_ESP_USB: return "esp-usb";
    case MS_CONF_BRIDGE: return "bridge";
    default: return "unknown";
    }
}

#if defined(_WIN32)

#include <windows.h>
#include <devguid.h>
#include <setupapi.h>

static void parse_hwid(const char *id, uint16_t *vid, uint16_t *pid)
{
    const char *v = strstr(id, "VID_");
    const char *p = strstr(id, "PID_");
    if (v && sscanf(v + 4, "%4hx", vid) == 1) { /* parsed */ }
    if (p && sscanf(p + 4, "%4hx", pid) == 1) { /* parsed */ }
}

static void parse_com(const char *text, char *out, size_t cap)
{
    const char *c = strstr(text, "(COM");
    if (!c) return;
    c++;
    size_t n = 0;
    while (c[n] && c[n] != ')' && n + 1 < cap) { out[n] = c[n]; n++; }
    out[n] = 0;
}

int ms_ports_list(ms_port_t *out, int cap)
{
    HDEVINFO set;
    SP_DEVINFO_DATA dd;
    int n = 0;
    DWORD i;

    set = SetupDiGetClassDevs(&GUID_DEVINTERFACE_COMPORT, NULL, NULL,
                              DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return -1;

    memset(&dd, 0, sizeof dd);
    dd.cbSize = sizeof dd;
    for (i = 0; n < cap && SetupDiEnumDeviceInfo(set, i, &dd); i++) {
        char friendly[160] = "";
        char hwid[256] = "";
        ms_port_t *p = &out[n];
        memset(p, 0, sizeof *p);
        SetupDiGetDeviceRegistryPropertyA(set, &dd, SPDRP_FRIENDLYNAME, NULL,
                                          (PBYTE)friendly, sizeof friendly, NULL);
        SetupDiGetDeviceRegistryPropertyA(set, &dd, SPDRP_HARDWAREID, NULL,
                                          (PBYTE)hwid, sizeof hwid, NULL);
        parse_com(friendly, p->path, sizeof p->path);
        if (!p->path[0]) continue;
        parse_hwid(hwid, &p->vid, &p->pid);
        snprintf(p->desc, sizeof p->desc, "%s", friendly);
        n++;
    }
    SetupDiDestroyDeviceInfoList(set);
    return n;
}

#else /* POSIX */

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

static int read_hex(const char *dir, const char *name, unsigned *out)
{
    char path[512];
    char buf[64];
    int fd;
    ssize_t n;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    *out = (unsigned)strtoul(buf, NULL, 16);
    return 0;
}

static void read_str(const char *dir, const char *name, char *out, size_t cap)
{
    char path[512];
    int fd;
    ssize_t n;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    fd = open(path, O_RDONLY);
    if (fd < 0) return;
    n = read(fd, out, cap - 1);
    close(fd);
    if (n <= 0) { out[0] = 0; return; }
    out[n] = 0;
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r')) out[--n] = 0;
}

int ms_ports_list(ms_port_t *out, int cap)
{
    DIR *d;
    struct dirent *e;
    int n = 0;

    d = opendir("/sys/class/tty");
    if (!d) return -1;
    while (n < cap && (e = readdir(d))) {
        char devdir[512];
        char link[512];
        char *slash;
        char sysdev[512];
        ms_port_t *p;
        unsigned vid = 0, pid = 0;
        ssize_t len;

        if (strncmp(e->d_name, "tty", 3) != 0) continue;
        snprintf(devdir, sizeof devdir, "/sys/class/tty/%.240s/device", e->d_name);
        len = readlink(devdir, link, sizeof link - 1);
        if (len <= 0) continue;
        link[len] = 0;
        /* Only USB-backed UARTs: their device dir has an idVendor. */
        snprintf(sysdev, sizeof sysdev, "/sys/class/tty/%.240s/device", e->d_name);
        if (read_hex(sysdev, "idVendor", &vid) != 0) {
            /* Interface dir: ../.. holds the USB device attributes. */
            snprintf(link, sizeof link, "/sys/class/tty/%.240s/device/..", e->d_name);
            if (read_hex(link, "idVendor", &vid) != 0) continue;
            snprintf(sysdev, sizeof sysdev, "/sys/class/tty/%.240s/device/..", e->d_name);
        }
        if (read_hex(sysdev, "idProduct", &pid) != 0) continue;
        slash = strrchr(devdir, '/');
        if (!slash) continue;
        p = &out[n];
        memset(p, 0, sizeof *p);
        snprintf(p->path, sizeof p->path, "/dev/%.56s", e->d_name);
        if (access(p->path, R_OK | W_OK) != 0) continue;
        p->vid = (uint16_t)vid;
        p->pid = (uint16_t)pid;
        read_str(sysdev, "serial", p->serial, sizeof p->serial);
        read_str(sysdev, "product", p->desc, sizeof p->desc);
        n++;
    }
    closedir(d);
    return n;
}

#endif
