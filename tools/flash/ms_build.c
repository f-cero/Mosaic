/* SPDX-License-Identifier: Apache-2.0 */
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE 1

#include "ms_build.h"

#include <stdio.h>
#include <string.h>

/* Composition id: pure hashing, platform-independent — both the POSIX build
 * path and the Windows stub/tests need it. */
uint32_t ms_build_rom_id(const char *chip, const char *modules)
{
    uint32_t h = 2166136261u;
    char sorted[256];
    int n = 0;
    const char *toks[32];
    const char *p = modules ? modules : "";
    snprintf(sorted, sizeof sorted, "%s", p);
    /* tokenise the copy so order does not change the id */
    {
        char *s = sorted;
        while (*s && n < 32) {
            while (*s == ',' || *s == ' ') s++;
            if (!*s) break;
            toks[n++] = s;
            while (*s && *s != ',' && *s != ' ') s++;
            if (*s) { *s = 0; s++; }
        }
    }
    for (int i = 0; i < n; i++) {
        for (int k = i + 1; k < n; k++) {
            if (strcmp(toks[i], toks[k]) > 0) {
                const char *tmp = toks[i];
                toks[i] = toks[k];
                toks[k] = tmp;
            }
        }
    }
    for (const char *c = chip; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; }
    h ^= '|'; h *= 16777619u;
    for (int i = 0; i < n; i++) {
        for (const char *c = toks[i]; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; }
        h ^= ','; h *= 16777619u;
    }
    return h;
}

#if defined(_WIN32)
#include <stdio.h>   /* snprintf */
#include <string.h>
#include <windows.h>

/* Walk up from `start` looking for a Mosaic tree (modules/ + ports/esp32). */
int ms_build_root(const char *start, char *out, size_t cap)
{
    char dir[MAX_PATH];
    const char *s = start ? start : ".";
    if (!GetFullPathNameA(s, sizeof dir, dir, NULL)) return -1;
    for (int up = 0; up < 8; up++) {
        char a[MAX_PATH], b[MAX_PATH];
        snprintf(a, sizeof a, "%s\\modules", dir);
        snprintf(b, sizeof b, "%s\\ports\\esp32", dir);
        if (GetFileAttributesA(a) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA(b) != INVALID_FILE_ATTRIBUTES) {
            snprintf(out, cap, "%s", dir);
            return 0;
        }
        char *slash = strrchr(dir, '\\');
        if (!slash || slash == dir) break;
        *slash = 0;
    }
    return -1;
}

int ms_build_run(const ms_build_req_t *rq, char *err, size_t errcap)
{
    (void)rq;
    snprintf(err, errcap, "build needs a POSIX shell; use the web/flash-ui or WSL for now");
    return -1;
}
#else

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "ms_mrom.h"

#define MAX_SEG 8

typedef struct {
    char name[24];
    char path[512];
    uint32_t offset;
} seg_t;

static int mkdirp(const char *p)
{
    char tmp[512];
    size_t n = strlen(p);
    if (n >= sizeof tmp) return -1;
    memcpy(tmp, p, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') { tmp[i] = 0; mkdir(tmp, 0755); tmp[i] = '/'; }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static void quote(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    if (o + 1 < cap) out[o++] = '\'';
    for (const char *p = in; *p && o + 5 < cap; p++) {
        if (*p == '\'') {
            memcpy(out + o, "'\\''", 4);
            o += 4;
        } else {
            out[o++] = *p;
        }
    }
    if (o + 1 < cap) out[o++] = '\'';
    out[o] = 0;
}

/* Runs through /bin/sh, captures merged output, returns the exit status. */
static int run(const char *cmd, char *cap, size_t capn)
{
    FILE *f = popen(cmd, "r");
    size_t used = 0;
    int rc;
    if (!f) return -1;
    if (cap && capn) cap[0] = 0;
    for (;;) {
        char buf[512];
        size_t got = fread(buf, 1, sizeof buf, f);
        if (got == 0) break;
        if (cap && used + got + 1 < capn) {
            memcpy(cap + used, buf, got);
            used += got;
            cap[used] = 0;
        }
    }
    rc = pclose(f);
    if (rc == -1) return -1;
    if (WIFEXITED(rc)) return WEXITSTATUS(rc);
    return -1;
}

int ms_build_root(const char *start, char *out, size_t cap)
{
    char dir[PATH_MAX];
    const char *s = start ? start : ".";
    if (!realpath(s, dir)) return -1;
    for (int up = 0; up < 8; up++) {
        char a[600], b[600];
        snprintf(a, sizeof a, "%s/modules", dir);
        snprintf(b, sizeof b, "%s/ports/esp32", dir);
        if (access(a, F_OK) == 0 && access(b, F_OK) == 0) {
            snprintf(out, cap, "%s", dir);
            return 0;
        }
        {
            char *slash = strrchr(dir, '/');
            if (!slash || slash == dir) break;
            *slash = 0;
        }
    }
    return -1;
}

static void chip_short(const char *t, char *out, size_t cap)
{
    const char *map[][2] = {{"esp32p4", "p4"}, {"esp32s3", "s3"}, {"esp32s2", "s2"},
                            {"esp32c6", "c6"}, {"esp32c3", "c3"}, {"esp32c2", "c2"},
                            {"esp32", "esp32"}, {"cyd", "cyd"}};
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++) {
        if (!strcmp(t, map[i][0])) { snprintf(out, cap, "%s", map[i][1]); return; }
    }
    snprintf(out, cap, "%s", t);
}

static char *read_file(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n < 0 || n > (1 << 20)) { fclose(f); return NULL; }
    rewind(f);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    buf[n] = 0;
    fclose(f);
    if (len) *len = n;
    return buf;
}

static int lists_chip(const char *json, const char *chip)
{
    char shortn[16];
    const char *c = strstr(json, "\"chips\"");
    const char *end;
    chip_short(chip, shortn, sizeof shortn);
    if (!c) return 0;
    end = strchr(c, ']');
    if (!end) return 0;
    for (const char *p = c; p < end; p++) {
        char want[32];
        size_t wl;
        snprintf(want, sizeof want, "\"%s\"", chip);
        wl = strlen(want);
        if ((size_t)(end - p) >= wl && !strncmp(p, want, wl)) return 1;
        if (strcmp(shortn, chip) != 0) {
            snprintf(want, sizeof want, "\"%s\"", shortn);
            wl = strlen(want);
            if ((size_t)(end - p) >= wl && !strncmp(p, want, wl)) return 1;
        }
    }
    return 0;
}

int ms_build_modules_ok(const char *root, const char *chip, const char *modules,
                        char *err, size_t errcap)
{
    char buf[512];
    int count = 0;
    const char *p = modules ? modules : "";
    while (*p) {
        char id[64];
        size_t n = 0;
        char path[600];
        char *json;
        while (*p == ',' || *p == ' ') p++;
        while (*p && *p != ',' && *p != ' ' && n + 1 < sizeof id) id[n++] = *p++;
        id[n] = 0;
        if (!n) continue;
        snprintf(path, sizeof path, "%s/modules/%s/module.json", root, id);
        json = read_file(path, NULL);
        if (!json) {
            snprintf(err, errcap, "E_UNKNOWN_MODULE: no modules/%s/module.json", id);
            return -1;
        }
        if (!lists_chip(json, chip)) {
            char shortn[16];
            chip_short(chip, shortn, sizeof shortn);
            snprintf(err, errcap, "E_CHIP_INELIGIBLE: %s does not list %s", id, chip);
            free(json);
            return -1;
        }
        free(json);
        count++;
    }
    (void)buf;
    return count;
}

static int idf_lookup(char *out, size_t cap)
{
    const char *envs[2] = {getenv("MOSAIC_IDF_PATH"), getenv("IDF_PATH")};
    char probe[600];
    for (int i = 0; i < 2; i++) {
        if (!envs[i] || !*envs[i]) continue;
        snprintf(probe, sizeof probe, "%s/tools/idf.py", envs[i]);
        if (access(probe, R_OK) == 0) { snprintf(out, cap, "%s", envs[i]); return 0; }
    }
    if (getenv("HOME")) {
        char home[600];
        snprintf(home, sizeof home, "%s/.mosaic/idf/current", getenv("HOME"));
        snprintf(probe, sizeof probe, "%s/tools/idf.py", home);
        if (access(probe, R_OK) == 0) { snprintf(out, cap, "%s", home); return 0; }
    }
    return -1;
}

static int idf_provision(const char *target, char *err, size_t errcap)
{
    const char *home = getenv("HOME");
    const char *branch = getenv("MOSAIC_IDF_BRANCH");
    char dir[512], dst[600], cmd[1200], cap[4096];
    char safe[32];
    size_t o = 0;
    if (!home) { snprintf(err, errcap, "HOME is not set"); return -1; }
    if (!branch || !*branch) branch = "v5.4.1";
    for (const char *c = branch; *c && o + 1 < sizeof safe; c++) safe[o++] = (*c == '.') ? '_' : *c;
    safe[o] = 0;
    snprintf(dir, sizeof dir, "%s/.mosaic/idf", home);
    snprintf(dst, sizeof dst, "%s/%s", dir, safe);
    if (mkdirp(dir) != 0) { snprintf(err, errcap, "cannot create %s", dir); return -1; }
    if (access(dst, F_OK) != 0) {
        char q[600];
        printf("mosaic-flash: provisioning ESP-IDF %s into %s (this takes a few minutes)\n", branch, dst);
        quote(dst, q, sizeof q);
        snprintf(cmd, sizeof cmd, "git clone --depth 1 --branch %s https://github.com/espressif/esp-idf.git %s", branch, q);
        if (run(cmd, cap, sizeof cap) != 0) {
            snprintf(err, errcap, "ESP-IDF download failed: %.200s", cap);
            return -1;
        }
    }
    {
        char t[700];
        snprintf(t, sizeof t, "%s/install.sh", dst);
        if (access(t, R_OK) == 0) {
        char q[600];
        quote(dst, q, sizeof q);
            snprintf(cmd, sizeof cmd, "cd %s && ./install.sh %s", q, target);
            printf("mosaic-flash: installing the %s toolchain\n", target);
            if (run(cmd, cap, sizeof cap) != 0) {
                snprintf(err, errcap, "toolchain install failed: %.200s", cap);
                return -1;
            }
        }
    }
    {
        char link[600];
        snprintf(link, sizeof link, "%s/current", dir);
        unlink(link);
        if (symlink(dst, link) != 0) { snprintf(err, errcap, "cannot link %s", link); return -1; }
    }
    return 0;
}

static const char *base(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

int ms_build_run(const ms_build_req_t *rq, char *err, size_t errcap)
{
    char root[512], idf[512], proj[600], build[700], cmd[3000], cap[8192];
    char chipq[64], modq[512], rootq[600], projq[700], buildq[800], idfq[600];
    char args[800];
    char *parts = NULL;
    long plen = 0;
    seg_t seg[MAX_SEG];
    int nseg = 0;
    uint32_t rom_id;
    char outjson[700];
    FILE *f;

    if (!rq->chip || !rq->out) { snprintf(err, errcap, "build needs --chip and -o"); return -1; }
    if (ms_build_root(rq->root, root, sizeof root) != 0) {
        snprintf(err, errcap, "not inside a Mosaic tree (no modules/ and ports/esp32)");
        return -1;
    }
    if (ms_build_modules_ok(root, rq->chip, rq->modules, err, errcap) < 0) return -2;

    if (idf_lookup(idf, sizeof idf) != 0) {
        if (!rq->provision) {
            snprintf(err, errcap,
                     "no ESP-IDF found (set IDF_PATH or pass --provision to install one)");
            return -1;
        }
        if (idf_provision(rq->chip, err, errcap) != 0) return -1;
        if (idf_lookup(idf, sizeof idf) != 0) {
            snprintf(err, errcap, "ESP-IDF installed but not resolvable");
            return -1;
        }
    }

    rom_id = ms_build_rom_id(rq->chip, rq->modules);
    snprintf(proj, sizeof proj, "%s/build/fw/proj-%s", root, rq->chip);
    snprintf(build, sizeof build, "%s/build/fw/%s-%08x", root, rq->chip, rom_id);
    if (mkdirp(proj) != 0 || mkdirp(build) != 0) {
        snprintf(err, errcap, "cannot create %s or %s", proj, build);
        return -1;
    }

    {
        char cml[700];
        snprintf(cml, sizeof cml, "%s/CMakeLists.txt", proj);
        f = fopen(cml, "w");
        if (!f) { snprintf(err, errcap, "cannot write %s", cml); return -1; }
        fprintf(f,
                "cmake_minimum_required(VERSION 3.16)\n"
                "set(EXTRA_COMPONENT_DIRS \"%s/ports\")\n"
                "set(MS_MODULES \"\" CACHE STRING \"\")\n"
                "set(MS_ROOT \"%s\" CACHE STRING \"\")\n"
                "include($ENV{IDF_PATH}/tools/cmake/project.cmake)\n"
                "project(mosaic_%s)\n",
                root, root, rq->chip);
        fclose(f);
    }

    quote(rq->chip, chipq, sizeof chipq);
    quote(rq->modules ? rq->modules : "", modq, sizeof modq);
    quote(root, rootq, sizeof rootq);
    quote(proj, projq, sizeof projq);
    quote(build, buildq, sizeof buildq);
    quote(idf, idfq, sizeof idfq);
    snprintf(args, sizeof args,
             "-B %s -DIDF_TARGET=%s -DMS_MODULES=%s -DMS_ROOT=%s build",
             buildq, chipq, modq, rootq);

    {
        char exportsh[700];
        snprintf(exportsh, sizeof exportsh, "%s/export.sh", idf);
        if (access(exportsh, R_OK) == 0) {
            snprintf(cmd, sizeof cmd,
                     "cd %s && . %s/export.sh >/dev/null 2>&1 && idf.py %s",
                     projq, idfq, args);
        } else {
            /* An IDF-shaped tree without export.sh: run idf.py with python3. */
            snprintf(cmd, sizeof cmd, "cd %s && python3 %s/tools/idf.py %s",
                     projq, idfq, args);
        }
    }
    if (rq->verbose) printf("mosaic-flash: %s\n", cmd);
    printf("mosaic-flash: building %s [%s] rom %08x\n", rq->chip,
           (rq->modules && *rq->modules) ? rq->modules : "kernel only", rom_id);
    if (run(cmd, cap, sizeof cap) != 0) {
        snprintf(err, errcap, "idf.py build failed: %.300s", cap + (strlen(cap) > 300 ? strlen(cap) - 300 : 0));
        return -3;
    }

    {
        char fa[800];
        snprintf(fa, sizeof fa, "%s/flash_args", build);
        parts = read_file(fa, &plen);
        if (!parts) {
            snprintf(err, errcap, "build produced no flash_args at %s", fa);
            return -3;
        }
    }

    {
        char *line = parts;
        while (*line && nseg < MAX_SEG) {
            char *nl = strchr(line, '\n');
            char off[32], rel[512];
            int i = 0, k = 0;
            if (nl) *nl = 0;
            while (*line == ' ' || *line == '\t') line++;
            while (*line && *line != ' ' && *line != '\t' && i < (int)sizeof off - 1) off[i++] = *line++;
            off[i] = 0;
            while (*line == ' ' || *line == '\t') line++;
            while (*line && *line != '\r' && k < (int)sizeof rel - 1) rel[k++] = *line++;
            rel[k] = 0;
            if (i && k) {
                const char *bn = base(rel);
                seg[nseg].offset = (uint32_t)strtoul(off, NULL, 0);
                snprintf(seg[nseg].path, sizeof seg[nseg].path, "%s/%s", build, rel);
                if (!strcmp(bn, "bootloader.bin")) snprintf(seg[nseg].name, sizeof seg[nseg].name, "bootloader");
                else if (!strcmp(bn, "partition-table.bin")) snprintf(seg[nseg].name, sizeof seg[nseg].name, "partition-table");
                else snprintf(seg[nseg].name, sizeof seg[nseg].name, "app");
                if (access(seg[nseg].path, R_OK) != 0) {
                    snprintf(err, errcap, "flash_args names %s, which is not there", seg[nseg].path);
                    free(parts);
                    return -3;
                }
                nseg++;
            }
            if (!nl) break;
            line = nl + 1;
        }
    }
    free(parts);
    if (nseg == 0) { snprintf(err, errcap, "flash_args was empty"); return -3; }

    {
        unsigned char *blob[MAX_SEG];
        ms_mrom_in_t in[MAX_SEG];
        long len[MAX_SEG];
        int rc;
        for (int i = 0; i < nseg; i++) {
            blob[i] = (unsigned char *)read_file(seg[i].path, &len[i]);
            if (!blob[i]) { snprintf(err, errcap, "cannot read %s", seg[i].path); return -3; }
            in[i].offset = seg[i].offset;
            in[i].data = blob[i];
            in[i].size = (uint32_t)len[i];
            in[i].name = seg[i].name;
        }
        rc = ms_mrom_write(rq->out, rq->chip, (uint8_t)rq->node, rom_id, in, (uint16_t)nseg,
                           err, errcap);
        for (int i = 0; i < nseg; i++) free(blob[i]);
        if (rc != 0) return -3;
    }

    snprintf(outjson, sizeof outjson, "%s.build.json", rq->out);
    f = fopen(outjson, "w");
    if (f) {
        char ver[256] = "unknown";
        char vcmd[900], vcap[600];
        char idfq2[600];
        quote(idf, idfq2, sizeof idfq2);
        snprintf(vcmd, sizeof vcmd, "git -C %s describe --tags --always 2>/dev/null", idfq2);
        if (run(vcmd, vcap, sizeof vcap) == 0) {
            char *nl = strchr(vcap, '\n');
            if (nl) *nl = 0;
            snprintf(ver, sizeof ver, "%.120s", vcap[0] ? vcap : "unknown");
        }
        fprintf(f,
                "{\n  \"chip\": \"%s\",\n  \"node\": %d,\n  \"rom_id\": \"0x%08x\",\n"
                "  \"modules\": \"%s\",\n  \"esp_idf\": \"%s\",\n  \"segments\": [\n",
                rq->chip, rq->node, rom_id, rq->modules ? rq->modules : "", ver);
        for (int i = 0; i < nseg; i++) {
            fprintf(f, "    {\"name\": \"%s\", \"offset\": \"0x%05x\"}%s\n",
                    seg[i].name, seg[i].offset, i + 1 < nseg ? "," : "");
        }
        fprintf(f, "  ]\n}\n");
        fclose(f);
    }

    printf("mosaic-flash: wrote %s (%d segments, rom %08x)\n", rq->out, nseg, rom_id);
    return 0;
}
#endif
