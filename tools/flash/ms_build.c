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
#include <direct.h>
#include <errno.h>
#include <stdlib.h>
#include "ms_mrom.h"

#define WIN_MAX_SEG 8

typedef struct { char name[24]; char path[600]; uint32_t offset; } win_seg_t;

static int win_attr(const char *path, DWORD flags)
{
    DWORD a = GetFileAttributesA(path);
    if (a == INVALID_FILE_ATTRIBUTES) return 0;
    /* FILE_ATTRIBUTE_NORMAL is a sentinel, not a bit carried alongside
     * FILE_ATTRIBUTE_ARCHIVE on ordinary downloaded files. */
    if (flags == FILE_ATTRIBUTE_NORMAL) return (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
    return (a & flags) == flags;
}

static void win_slash(char *path)
{
    for (; *path; path++) if (*path == '/') *path = '\\';
}

static void win_forward(char *path)
{
    for (; *path; path++) if (*path == '\\') *path = '/';
}

static int win_mkdirp(const char *path)
{
    char tmp[1024]; size_t n = strlen(path);
    if (!n || n >= sizeof tmp) return -1;
    memcpy(tmp, path, n + 1); win_slash(tmp);
    size_t begin = (n >= 3 && tmp[1] == ':') ? 3u : 1u;
    for (size_t i = begin; i < n; i++) if (tmp[i] == '\\') {
        tmp[i] = 0;
        if (!CreateDirectoryA(tmp, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) { tmp[i] = '\\'; return -1; }
        tmp[i] = '\\';
    }
    if (!CreateDirectoryA(tmp, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return -1;
    return 0;
}

static int win_write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    size_t n = strlen(text);
    if (!f) return -1;
    int ok = fwrite(text, 1, n, f) == n;
    if (fclose(f) != 0) ok = 0;
    return ok ? 0 : -1;
}

static uint8_t *win_read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (_fseeki64(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    __int64 len = _ftelli64(f);
    if (len <= 0 || len > 64 * 1024 * 1024 || _fseeki64(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint8_t *b = (uint8_t *)malloc((size_t)len + 1u);
    if (!b) { fclose(f); return NULL; }
    if (fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); fclose(f); return NULL; }
    fclose(f); b[len] = 0; if (n) *n = (size_t)len; return b;
}

static int win_run_batch(const char *batch, char *capture, size_t cap)
{
    SECURITY_ATTRIBUTES sa; HANDLE rd = NULL, wr = NULL;
    STARTUPINFOA si; PROCESS_INFORMATION pi; char cmd[1800], comspec[MAX_PATH];
    DWORD n, exit_code = 1; size_t used = 0;
    memset(&sa, 0, sizeof sa); sa.nLength = sizeof sa; sa.bInheritHandle = TRUE;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    if (!GetEnvironmentVariableA("COMSPEC", comspec, sizeof comspec)) strcpy(comspec, "cmd.exe");
    /* This is cmd.exe, not a POSIX shell. The doubled quotes are required for
     * cmd /S /C when the batch path itself may contain spaces. */
    if (snprintf(cmd, sizeof cmd, "\"%s\" /D /S /C \"\"%s\"\"", comspec, batch) >= (int)sizeof cmd) { CloseHandle(rd); CloseHandle(wr); return -1; }
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE); si.hStdOutput = wr; si.hStdError = wr;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(rd); CloseHandle(wr); return -1;
    }
    CloseHandle(wr);
    if (capture && cap) capture[0] = 0;
    for (;;) {
        char buf[512];
        if (!ReadFile(rd, buf, sizeof buf, &n, NULL) || !n) break;
        if (capture && cap && used + n + 1 < cap) { memcpy(capture + used, buf, n); used += n; capture[used] = 0; }
    }
    CloseHandle(rd); WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &exit_code); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return (int)exit_code;
}

static int win_root_file(const char *root, const char *tail, char *out, size_t cap)
{
    int n = snprintf(out, cap, "%s\\%s", root, tail); return n > 0 && (size_t)n < cap ? 0 : -1;
}

static int win_chip_short(const char *chip, char *out, size_t cap)
{
    const char *v = chip;
    if (!strcmp(chip, "esp32s3")) v = "s3";
    else if (!strcmp(chip, "esp32p4")) v = "p4";
    else if (!strcmp(chip, "esp32c6")) v = "c6";
    else if (!strcmp(chip, "esp32c3")) v = "c3";
    else if (!strcmp(chip, "esp32s2")) v = "s2";
    else if (!strcmp(chip, "esp32c2")) v = "c2";
    return snprintf(out, cap, "%s", v) < (int)cap ? 0 : -1;
}

static int win_chip_allowed(const char *json, const char *chip)
{
    char shortn[16], a[32], b[32];
    const char *p = strstr(json, "\"chips\""); if (!p) return 0;
    const char *end = strchr(p, ']'); if (!end) return 0;
    win_chip_short(chip, shortn, sizeof shortn);
    snprintf(a, sizeof a, "\"%s\"", chip); snprintf(b, sizeof b, "\"%s\"", shortn);
    return (strstr(p, a) && strstr(p, a) < end) || (strstr(p, b) && strstr(p, b) < end);
}

int ms_build_modules_ok(const char *root, const char *chip, const char *modules,
                        char *err, size_t errcap)
{
    char copy[256]; int count = 0;
    snprintf(copy, sizeof copy, "%s", modules ? modules : "");
    char *p = copy;
    while (*p) {
        char id[64], path[700]; size_t n = 0;
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        while (*p && *p != ',' && *p != ' ' && *p != '\t' && n + 1 < sizeof id) id[n++] = *p++;
        id[n] = 0; if (!n) continue;
        if (snprintf(path, sizeof path, "%s\\modules\\%s\\module.json", root, id) >= (int)sizeof path) return -1;
        size_t bytes = 0; uint8_t *json = win_read_file(path, &bytes);
        if (!json) { snprintf(err, errcap, "E_UNKNOWN_MODULE: no modules/%s/module.json", id); return -1; }
        if (!win_chip_allowed((const char *)json, chip)) {
            snprintf(err, errcap, "E_CHIP_INELIGIBLE: %s does not list %s", id, chip); free(json); return -1;
        }
        free(json); count++;
    }
    return count;
}

static int win_idf_lookup(char *out, size_t cap)
{
    const char *envs[2] = {getenv("MOSAIC_IDF_PATH"), getenv("IDF_PATH")};
    char p[MAX_PATH];
    for (int i = 0; i < 2; i++) if (envs[i] && *envs[i]) {
        if (snprintf(p, sizeof p, "%s\\tools\\idf.py", envs[i]) < (int)sizeof p && win_attr(p, FILE_ATTRIBUTE_NORMAL)) {
            snprintf(out, cap, "%s", envs[i]); return 0;
        }
    }
    char home[MAX_PATH], current_txt[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("USERPROFILE", home, sizeof home);
    if (n && n < sizeof home) {
        snprintf(p, sizeof p, "%s\\.mosaic\\idf\\current\\tools\\idf.py", home);
        if (win_attr(p, FILE_ATTRIBUTE_NORMAL)) { snprintf(out, cap, "%s\\.mosaic\\idf\\current", home); return 0; }
        snprintf(current_txt, sizeof current_txt, "%s\\.mosaic\\idf\\current.txt", home);
        size_t bytes = 0; uint8_t *cur = win_read_file(current_txt, &bytes);
        if (cur) {
            char resolved[MAX_PATH];
            char *e = strpbrk((char *)cur, "\r\n"); if (e) *e = 0;
            win_slash((char *)cur);
            snprintf(resolved, sizeof resolved, "%s\\tools\\idf.py", cur);
            if (win_attr(resolved, FILE_ATTRIBUTE_NORMAL)) { snprintf(out, cap, "%s", cur); free(cur); return 0; }
            free(cur);
        }
    }
    return -1;
}

static int win_batch_path_ok(const char *path)
{
    return path && !strchr(path, '%') && !strchr(path, '"');
}

static int win_temp_batch(char *path, size_t cap, const char *body)
{
    char tmp[MAX_PATH], raw[MAX_PATH], bat[MAX_PATH];
    DWORD n = GetTempPathA(sizeof tmp, tmp);
    if (!n || n >= sizeof tmp || !GetTempFileNameA(tmp, "msb", 0, raw)) return -1;
    snprintf(bat, sizeof bat, "%s", raw);
    char *dot = strrchr(bat, '.');
    if (!dot) { DeleteFileA(raw); return -1; }
    strcpy(dot, ".bat");
    if (!MoveFileA(raw, bat)) { DeleteFileA(raw); return -1; }
    if (strlen(bat) >= cap) { DeleteFileA(bat); return -1; }
    snprintf(path, cap, "%s", bat);
    FILE *f = fopen(path, "wb");
    if (!f) { DeleteFileA(path); return -1; }
    size_t len = strlen(body);
    int ok = fwrite(body, 1, len, f) == len;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { DeleteFileA(path); return -1; }
    return 0;
}

static int win_find_git(char *out, size_t cap)
{
    DWORD n = SearchPathA(NULL, "git.exe", NULL, (DWORD)cap, out, NULL);
    if (n && n < cap) return 0;
    const char *roots[3] = { getenv("ProgramFiles"), getenv("ProgramFiles(x86)"), getenv("LOCALAPPDATA") };
    for (int i = 0; i < 3; i++) if (roots[i] && *roots[i]) {
        char path[MAX_PATH];
        const char *tail = i == 2 ? "Programs\\Git\\cmd\\git.exe" : "Git\\cmd\\git.exe";
        if (snprintf(path, sizeof path, "%s\\%s", roots[i], tail) < (int)sizeof path &&
            win_attr(path, FILE_ATTRIBUTE_NORMAL) && snprintf(out, cap, "%s", path) < (int)cap) return 0;
    }
    return -1;
}

static int win_idf_provision(const char *target, char *out, size_t outcap,
                             char *err, size_t errcap)
{
    char profile[MAX_PATH], base[MAX_PATH], dst[MAX_PATH], current[MAX_PATH], batch[MAX_PATH], git_exe[MAX_PATH];
    char folder[64]; size_t folder_len = 0;
    const char *branch = getenv("MOSAIC_IDF_BRANCH");
    DWORD n = GetEnvironmentVariableA("USERPROFILE", profile, sizeof profile);
    if (!n || n >= sizeof profile) { snprintf(err, errcap, "USERPROFILE is not set"); return -1; }
    if (!branch || !*branch) branch = "v5.4.1";
    for (const char *p = branch; *p; p++) {
        if (!( (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' || *p == '-')) {
            snprintf(err, errcap, "MOSAIC_IDF_BRANCH contains an unsupported character"); return -1;
        }
        if (folder_len + 1 >= sizeof folder) { snprintf(err, errcap, "MOSAIC_IDF_BRANCH is too long"); return -1; }
        folder[folder_len++] = (*p == '.') ? '_' : *p;
    }
    folder[folder_len] = 0;
    if (snprintf(base, sizeof base, "%s\\.mosaic\\idf", profile) >= (int)sizeof base ||
        snprintf(dst, sizeof dst, "%s\\%s", base, folder) >= (int)sizeof dst ||
        !win_batch_path_ok(base) || !win_batch_path_ok(dst)) {
        snprintf(err, errcap, "ESP-IDF path is too long or contains unsupported batch metacharacters"); return -1;
    }
    if (win_mkdirp(base) != 0) { snprintf(err, errcap, "cannot create %s", base); return -1; }
    if (!win_attr(dst, FILE_ATTRIBUTE_DIRECTORY)) {
        char script[1800];
        if (win_find_git(git_exe, sizeof git_exe) != 0 || !win_batch_path_ok(git_exe)) {
            snprintf(err, errcap, "Git for Windows is required to provision ESP-IDF; install it or set PATH"); return -1;
        }
        snprintf(script, sizeof script,
                 "@echo off\r\n\"%s\" clone --depth 1 --branch \"%s\" https://github.com/espressif/esp-idf.git \"%s\"\r\n"
                 "if errorlevel 1 exit /b 1\r\n", git_exe, branch, dst);
        if (win_temp_batch(batch, sizeof batch, script) != 0) { snprintf(err, errcap, "cannot create IDF provision script"); return -1; }
        printf("mosaic-flash: downloading ESP-IDF %s into %s\n", branch, dst);
        int rc = win_run_batch(batch, NULL, 0); DeleteFileA(batch);
        if (rc != 0) { snprintf(err, errcap, "ESP-IDF download failed (git clone exit %d)", rc); return -1; }
    }
    char install[MAX_PATH];
    snprintf(install, sizeof install, "%s\\install.bat", dst);
    if (!win_attr(install, FILE_ATTRIBUTE_NORMAL)) { snprintf(err, errcap, "ESP-IDF install.bat is missing in %s", dst); return -1; }
    {
        char script[1200];
        snprintf(script, sizeof script,
                 "@echo off\r\ncall \"%s\" %s\r\nif errorlevel 1 exit /b 1\r\n", install, target);
        if (win_temp_batch(batch, sizeof batch, script) != 0) { snprintf(err, errcap, "cannot create toolchain install script"); return -1; }
        printf("mosaic-flash: installing the %s ESP-IDF toolchain\n", target);
        int rc = win_run_batch(batch, NULL, 0); DeleteFileA(batch);
        if (rc != 0) { snprintf(err, errcap, "ESP-IDF toolchain install failed (install.bat exit %d)", rc); return -1; }
    }
    if (snprintf(current, sizeof current, "%s\\current.txt", base) >= (int)sizeof current ||
        win_write_text(current, dst) != 0) { snprintf(err, errcap, "cannot record provisioned ESP-IDF path"); return -1; }
    snprintf(out, outcap, "%s", dst);
    return 0;
}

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

static int win_add_quoted(char *dst, size_t cap, size_t *used, const char *value)
{
    size_t n = strlen(value);
    if (*used + n + 4 >= cap) return -1;
    dst[(*used)++] = '"'; memcpy(dst + *used, value, n); *used += n;
    dst[(*used)++] = '"'; dst[(*used)++] = ' '; dst[*used] = 0; return 0;
}

static const char *win_basename(const char *p)
{
    const char *a = strrchr(p, '\\'), *b = strrchr(p, '/');
    const char *s = a > b ? a : b;
    return s ? s + 1 : p;
}

static int win_write_sidecar(const char *path, const char *chip, int node,
                             uint32_t rom_id, const char *modules,
                             const char *idf_version, const win_seg_t *segs, int nseg)
{
    char json[4096]; size_t n = 0;
    FILE *f;
    n += (size_t)snprintf(json + n, sizeof json - n,
        "{\r\n  \"chip\": \"%s\",\r\n  \"node\": %d,\r\n  \"rom_id\": \"0x%08x\",\r\n  \"modules\": \"%s\",\r\n  \"esp_idf\": \"%s\",\r\n  \"segments\": [\r\n",
        chip, node, rom_id, modules ? modules : "", idf_version);
    for (int i = 0; i < nseg; i++) {
        n += (size_t)snprintf(json + n, sizeof json - n,
            "    {\"name\": \"%s\", \"offset\": \"0x%05x\"}%s\r\n",
            segs[i].name, segs[i].offset, i + 1 < nseg ? "," : "");
        if (n >= sizeof json) return -1;
    }
    snprintf(json + n, sizeof json - n, "  ]\r\n}\r\n");
    f = fopen(path, "wb"); if (!f) return -1;
    int ok = fwrite(json, 1, strlen(json), f) == strlen(json);
    if (fclose(f) != 0) ok = 0;
    return ok ? 0 : -1;
}

int ms_build_run(const ms_build_req_t *rq, char *err, size_t errcap)
{
    char root[MAX_PATH], idf[MAX_PATH], proj[MAX_PATH], build[MAX_PATH];
    char root_fwd[MAX_PATH];
    char cmake[MAX_PATH], flash_args[MAX_PATH], outjson[MAX_PATH];
    char batch[MAX_PATH], script[6000], capture[8192];
    char chipq[96], modq[512], rootq[MAX_PATH];
    win_seg_t segs[WIN_MAX_SEG]; int nseg = 0; uint32_t rom_id;
    uint8_t *parts = NULL; size_t part_len = 0;
    if (!rq || !rq->chip || !*rq->chip || !rq->out || !*rq->out) {
        snprintf(err, errcap, "build needs --chip and -o"); return -1;
    }
    if (ms_build_root(rq->root, root, sizeof root) != 0) {
        snprintf(err, errcap, "not inside a Mosaic tree (no modules/ and ports/esp32)"); return -1;
    }
    if (ms_build_modules_ok(root, rq->chip, rq->modules, err, errcap) < 0) return -2;
    if (win_idf_lookup(idf, sizeof idf) != 0) {
        if (!rq->provision) {
            snprintf(err, errcap, "no ESP-IDF found (set IDF_PATH or pass --provision to install one)"); return -1;
        }
        if (win_idf_provision(rq->chip, idf, sizeof idf, err, errcap) != 0) return -1;
    }
    rom_id = ms_build_rom_id(rq->chip, rq->modules);
    if (snprintf(proj, sizeof proj, "%s\\build\\fw\\proj-%s", root, rq->chip) >= (int)sizeof proj ||
        snprintf(build, sizeof build, "%s\\build\\fw\\%s-%08x", root, rq->chip, rom_id) >= (int)sizeof build ||
        !win_batch_path_ok(root) || !win_batch_path_ok(idf) || !win_batch_path_ok(proj) ||
        !win_batch_path_ok(build) || !win_batch_path_ok(rq->out)) {
        snprintf(err, errcap, "build path too long or contains unsupported batch metacharacters"); return -1;
    }
    if (win_mkdirp(proj) != 0 || win_mkdirp(build) != 0) {
        snprintf(err, errcap, "cannot create %s or %s", proj, build); return -1;
    }
    snprintf(root_fwd, sizeof root_fwd, "%s", root); win_forward(root_fwd);
    if (win_root_file(proj, "CMakeLists.txt", cmake, sizeof cmake) != 0) {
        snprintf(err, errcap, "project path too long"); return -1;
    }
    {
        char cml[2400];
        int n = snprintf(cml, sizeof cml,
            "cmake_minimum_required(VERSION 3.16)\n"
            "set(EXTRA_COMPONENT_DIRS \"%s/ports\")\n"
            "set(MS_MODULES \"\" CACHE STRING \"\")\n"
            "set(MS_ROOT \"%s\" CACHE STRING \"\")\n"
            "include($ENV{IDF_PATH}/tools/cmake/project.cmake)\n"
            "project(mosaic_%s)\n", root_fwd, root_fwd, rq->chip);
        if (n < 0 || n >= (int)sizeof cml || win_write_text(cmake, cml) != 0) {
            snprintf(err, errcap, "cannot write generated project %s", cmake); return -1;
        }
    }
    /* The IDF CMake project is driven by its Windows export.bat. No sh/bash
     * executable is required; idf.py receives the same target/module/cache args. */
    {
        char export_bat[MAX_PATH], idf_py[MAX_PATH];
        snprintf(export_bat, sizeof export_bat, "%s\\export.bat", idf);
        snprintf(idf_py, sizeof idf_py, "%s\\tools\\idf.py", idf);
        if (!win_attr(export_bat, FILE_ATTRIBUTE_NORMAL) || !win_attr(idf_py, FILE_ATTRIBUTE_NORMAL)) {
            snprintf(err, errcap, "ESP-IDF export.bat or tools\\idf.py is missing in %s", idf); return -1;
        }
        size_t used = 0;
        snprintf(script, sizeof script, "@echo off\r\ncall "); used = strlen(script);
        if (win_add_quoted(script, sizeof script, &used, export_bat) != 0) { snprintf(err, errcap, "export command too long"); return -1; }
        snprintf(script + used, sizeof script - used, " >nul\r\nif errorlevel 1 exit /b 1\r\ncd /d "); used = strlen(script);
        if (win_add_quoted(script, sizeof script, &used, proj) != 0) { snprintf(err, errcap, "project command too long"); return -1; }
        used += strlen(script + used);
        snprintf(script + used, sizeof script - used, "\r\npython "); used = strlen(script);
        if (win_add_quoted(script, sizeof script, &used, idf_py) != 0) { snprintf(err, errcap, "idf.py path too long"); return -1; }
        used += strlen(script + used);
        snprintf(script + used, sizeof script - used, " -B "); used = strlen(script);
        if (win_add_quoted(script, sizeof script, &used, build) != 0) { snprintf(err, errcap, "build path too long"); return -1; }
        used += strlen(script + used);
        snprintf(chipq, sizeof chipq, "-DIDF_TARGET=%s", rq->chip);
        snprintf(modq, sizeof modq, "-DMS_MODULES=%s", rq->modules ? rq->modules : "");
        snprintf(rootq, sizeof rootq, "-DMS_ROOT=%s", root_fwd);
        if (snprintf(script + used, sizeof script - used, " ") < 0) return -1;
        used = strlen(script);
        if (win_add_quoted(script, sizeof script, &used, chipq) != 0 ||
            win_add_quoted(script, sizeof script, &used, modq) != 0 ||
            win_add_quoted(script, sizeof script, &used, rootq) != 0) { snprintf(err, errcap, "build args too long"); return -1; }
        used += strlen(script + used);
        snprintf(script + used, sizeof script - used, " build\r\nexit /b %%ERRORLEVEL%%\r\n");
    }
    if (win_temp_batch(batch, sizeof batch, script) != 0) { snprintf(err, errcap, "cannot create temporary IDF build script"); return -1; }
    printf("mosaic-flash: building %s [%s] rom %08x\n", rq->chip,
           (rq->modules && *rq->modules) ? rq->modules : "kernel only", rom_id);
    if (rq->verbose) printf("mosaic-flash: running native Windows ESP-IDF batch build in %s\n", proj);
    int build_rc = win_run_batch(batch, capture, sizeof capture); DeleteFileA(batch);
    if (build_rc != 0) {
        snprintf(err, errcap, "idf.py build failed (exit %d): %.300s", build_rc, capture);
        return -3;
    }
    if (win_root_file(build, "flash_args", flash_args, sizeof flash_args) != 0) {
        snprintf(err, errcap, "flash_args path too long"); return -3;
    }
    parts = win_read_file(flash_args, &part_len);
    if (!parts) { snprintf(err, errcap, "build produced no flash_args at %s", flash_args); return -3; }
    {
        char *line = (char *)parts;
        while (*line && nseg < WIN_MAX_SEG) {
            char *nl = strchr(line, '\n'); char off[32], rel[512]; int oi = 0, ri = 0;
            if (nl) *nl = 0;
            while (*line == ' ' || *line == '\t') line++;
            while (*line && *line != ' ' && *line != '\t' && oi + 1 < (int)sizeof off) off[oi++] = *line++;
            off[oi] = 0; while (*line == ' ' || *line == '\t') line++;
            while (*line && *line != '\r' && ri + 1 < (int)sizeof rel) rel[ri++] = *line++;
            rel[ri] = 0;
            if (oi && ri) {
                const char *bn = win_basename(rel);
                segs[nseg].offset = (uint32_t)strtoul(off, NULL, 0);
                if (snprintf(segs[nseg].path, sizeof segs[nseg].path, "%s\\%s", build, rel) >= (int)sizeof segs[nseg].path) {
                    free(parts); snprintf(err, errcap, "segment path too long"); return -3;
                }
                win_slash(segs[nseg].path);
                if (!strcmp(bn, "bootloader.bin")) snprintf(segs[nseg].name, sizeof segs[nseg].name, "bootloader");
                else if (!strcmp(bn, "partition-table.bin")) snprintf(segs[nseg].name, sizeof segs[nseg].name, "partition-table");
                else snprintf(segs[nseg].name, sizeof segs[nseg].name, "app");
                if (!win_attr(segs[nseg].path, FILE_ATTRIBUTE_NORMAL)) { free(parts); snprintf(err, errcap, "flash_args names missing file %s", segs[nseg].path); return -3; }
                nseg++;
            }
            if (!nl) break;
            line = nl + 1;
        }
    }
    free(parts);
    if (!nseg) { snprintf(err, errcap, "flash_args was empty"); return -3; }
    {
        unsigned char *blob[WIN_MAX_SEG] = {0}; ms_mrom_in_t in[WIN_MAX_SEG];
        for (int i = 0; i < nseg; i++) {
            size_t len = 0; blob[i] = win_read_file(segs[i].path, &len);
            if (!blob[i] || len > UINT32_MAX) {
                for (int k = 0; k <= i; k++) free(blob[k]);
                snprintf(err, errcap, "cannot read %s", segs[i].path); return -3;
            }
            in[i].offset = segs[i].offset; in[i].data = blob[i]; in[i].size = (uint32_t)len; in[i].name = segs[i].name;
        }
        int rc = ms_mrom_write(rq->out, rq->chip, (uint8_t)rq->node, rom_id, in, (uint16_t)nseg, err, errcap);
        for (int i = 0; i < nseg; i++) free(blob[i]);
        if (rc != 0) return -3;
    }
    {
        ms_mrom_t m; size_t len = 0; uint8_t *blob = win_read_file(rq->out, &len);
        if (!blob || ms_mrom_parse(blob, len, &m) != 0) { free(blob); snprintf(err, errcap, "built .mrom failed local validation"); return -3; }
        free(blob);
    }
    if (snprintf(outjson, sizeof outjson, "%s.build.json", rq->out) < (int)sizeof outjson) {
        char version_file[MAX_PATH], version[256] = "unknown";
        snprintf(version_file, sizeof version_file, "%s\\version.txt", idf);
        uint8_t *v = win_read_file(version_file, NULL);
        if (v) {
            char *nl = strpbrk((char *)v, "\r\n"); if (nl) *nl = 0;
            snprintf(version, sizeof version, "%.120s", (char *)v); free(v);
        }
        if (win_write_sidecar(outjson, rq->chip, rq->node, rom_id, rq->modules, version, segs, nseg) != 0)
            fprintf(stderr, "mosaic-flash: warning: could not write metadata sidecar %s\n", outjson);
    }
    printf("mosaic-flash: wrote %s (%d segments, rom %08x)\n", rq->out, nseg, rom_id);
    return 0;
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
