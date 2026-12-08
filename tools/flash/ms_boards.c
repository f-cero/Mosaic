/* SPDX-License-Identifier: Apache-2.0 */
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE 1

#include "ms_boards.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>   /* _mkdir */
#define mkdir(p, m) _mkdir(p)
#endif

static void mkparents(const char *p)
{
    char tmp[512];
    size_t n = strlen(p);
    if (n >= sizeof tmp) return;
    memcpy(tmp, p, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') { tmp[i] = 0; mkdir(tmp, 0755); tmp[i] = '/'; }
    }
}

int ms_boards_path(char *out, size_t cap)
{
    const char *h = getenv("MOSAIC_HOME");
    if (h && *h) { snprintf(out, cap, "%s/boards", h); return 0; }
    h = getenv("HOME");
    if (!h || !*h) return -1;
    snprintf(out, cap, "%s/.mosaic/boards", h);
    return 0;
}

static int write_all(const char *path, const ms_board_t *list, int n, char *err, size_t errcap)
{
    FILE *f;
    mkparents(path);
    f = fopen(path, "w");
    if (!f) { snprintf(err, errcap, "cannot write %s", path); return -1; }
    fprintf(f, "# mosaic board registry v1\n");
    for (int i = 0; i < n; i++) {
        fprintf(f, "board %s\n  chip %s\n  node %d\n  modules %s\n  port %s\n  image %s\n",
                list[i].name, list[i].chip, list[i].node,
                list[i].modules, list[i].port, list[i].image);
    }
    if (fclose(f) != 0) { snprintf(err, errcap, "short write to %s", path); return -1; }
    return 0;
}

static int load(const char *path, ms_board_t *list, int max)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int n = 0;
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        char *s = line;
        char *nl;
        while (*s == ' ' || *s == '\t') s++;
        nl = strchr(s, '\n');
        if (nl) *nl = 0;
        if (!strncmp(s, "board ", 6) && n < max) {
            memset(&list[n], 0, sizeof list[n]);
            snprintf(list[n].name, sizeof list[n].name, "%s", s + 6);
            n++;
        } else if (n > 0 && !strncmp(s, "chip ", 5)) {
            snprintf(list[n - 1].chip, sizeof list[n - 1].chip, "%s", s + 5);
        } else if (n > 0 && !strncmp(s, "node ", 5)) {
            list[n - 1].node = atoi(s + 5);
        } else if (n > 0 && !strncmp(s, "modules ", 8)) {
            snprintf(list[n - 1].modules, sizeof list[n - 1].modules, "%s", s + 8);
        } else if (n > 0 && !strncmp(s, "port ", 5)) {
            snprintf(list[n - 1].port, sizeof list[n - 1].port, "%s", s + 5);
        } else if (n > 0 && !strncmp(s, "image ", 6)) {
            snprintf(list[n - 1].image, sizeof list[n - 1].image, "%s", s + 6);
        }
    }
    fclose(f);
    return n;
}

int ms_boards_each(void (*fn)(const ms_board_t *, void *), void *ctx)
{
    char path[512];
    ms_board_t list[64];
    int n;
    if (ms_boards_path(path, sizeof path) != 0) return 0;
    n = load(path, list, 64);
    if (fn) for (int i = 0; i < n; i++) fn(&list[i], ctx);
    return n;
}

int ms_boards_find(const char *name, ms_board_t *out)
{
    char path[512];
    ms_board_t list[64];
    int n;
    if (ms_boards_path(path, sizeof path) != 0) return -1;
    n = load(path, list, 64);
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].name, name)) { *out = list[i]; return 0; }
    }
    return -1;
}

int ms_boards_add(const ms_board_t *b, char *err, size_t errcap)
{
    char path[512];
    ms_board_t list[64];
    int n;
    if (!b->name[0] || !b->chip[0]) { snprintf(err, errcap, "a board needs a name and a chip"); return -1; }
    if (ms_boards_path(path, sizeof path) != 0) { snprintf(err, errcap, "no MOSAIC_HOME or HOME"); return -1; }
    n = load(path, list, 64);
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].name, b->name)) {
            list[i] = *b;                       /* edit in place */
            return write_all(path, list, n, err, errcap);
        }
    }
    if (n >= 64) { snprintf(err, errcap, "registry is full"); return -1; }
    list[n++] = *b;
    return write_all(path, list, n, err, errcap);
}

int ms_boards_remove(const char *name, char *err, size_t errcap)
{
    char path[512];
    ms_board_t list[64];
    int n, w = 0, found = 0;
    if (ms_boards_path(path, sizeof path) != 0) { snprintf(err, errcap, "no MOSAIC_HOME or HOME"); return -1; }
    n = load(path, list, 64);
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].name, name)) { found = 1; continue; }
        list[w++] = list[i];
    }
    if (!found) { snprintf(err, errcap, "no board named %s", name); return -1; }
    return write_all(path, list, w, err, errcap);
}

int ms_boards_set_image(const char *name, const char *image, const char *port)
{
    char path[512];
    ms_board_t list[64];
    int n;
    if (ms_boards_path(path, sizeof path) != 0) return -1;
    n = load(path, list, 64);
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].name, name)) {
            snprintf(list[i].image, sizeof list[i].image, "%s", image ? image : "");
            if (port && *port) snprintf(list[i].port, sizeof list[i].port, "%s", port);
            return write_all(path, list, n, NULL, 0);
        }
    }
    return -1;
}
