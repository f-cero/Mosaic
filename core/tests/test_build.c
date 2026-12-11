/* SPDX-License-Identifier: Apache-2.0 */
/* Compile-to-order tests. No ESP-IDF here: a fake tree shaped like one runs
 * the same code path, so the contract that matters — module eligibility, the
 * build's own flash_args, and the .mrom it produces — is exercised directly. */
#define _XOPEN_SOURCE 700

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef _WIN32
#include <direct.h>   /* _mkdir */
#include <windows.h>  /* GetFullPathNameA */
#define mkdir(p, m) _mkdir(p)
static int setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name)) return 0;
    return _putenv_s(name, value);
}
static int unsetenv(const char *name) { return _putenv_s(name, ""); }
#endif

#include "ms_boards.h"
#include "ms_build.h"
#include "ms_mrom.h"

static int g_fail, g_pass;

#define CHECK(c, w)                                                              \
    do {                                                                         \
        if (c) g_pass++;                                                          \
        else { g_fail++; printf("  FAIL %s (line %d)\n", w, __LINE__); }          \
    } while (0)

static void mkdirs(const char *p)
{
    char t[512];
    size_t n = strlen(p);
    memcpy(t, p, n + 1);
    for (size_t i = 1; i < n; i++) if (t[i] == '/') { t[i] = 0; mkdir(t, 0755); t[i] = '/'; }
    mkdir(t, 0755);
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

#ifdef _WIN32
static int ensure_python_path(void)
{
    char exe[MAX_PATH], dir[MAX_PATH], path[32768];
    const char *configured = getenv("MOSAIC_TEST_PYTHON");
    DWORD n = 0;
    if (configured && *configured && GetFileAttributesA(configured) != INVALID_FILE_ATTRIBUTES) {
        snprintf(exe, sizeof exe, "%s", configured);
    } else {
        n = SearchPathA(NULL, "python.exe", NULL, sizeof exe, exe, NULL);
        if (!n || n >= sizeof exe) {
            const char *fallback = "C:\\Python313\\python.exe";
            if (GetFileAttributesA(fallback) == INVALID_FILE_ATTRIBUTES) return -1;
            snprintf(exe, sizeof exe, "%s", fallback);
        }
    }
    snprintf(dir, sizeof dir, "%s", exe);
    for (char *p = dir; *p; p++) if (*p == '/') *p = '\\';
    char *slash = strrchr(dir, '\\');
    if (!slash) return -1;
    *slash = 0;
    const char *old = getenv("PATH");
    snprintf(path, sizeof path, "%s;%s", dir, old ? old : "");
    if (setenv("MOSAIC_TEST_PYTHON", exe, 1) != 0) return -1;
    return setenv("PATH", path, 1);
}
#endif

static const char *FAKE_IDF =
    "import sys, os\n"
    "a = sys.argv[1:]\n"
    "B = None; target = 'esp32'; mods = ''\n"
    "for i, x in enumerate(a):\n"
    "    if x == '-B': B = a[i + 1]\n"
    "    elif x.startswith('-DIDF_TARGET='): target = x.split('=', 1)[1]\n"
    "    elif x.startswith('-DMS_MODULES='): mods = x.split('=', 1)[1]\n"
    "if not B: sys.exit(2)\n"
    "print('FAKE_IDF', repr(a), repr(B), repr(target), repr(mods))\n"
    "os.makedirs(os.path.join(B, 'bootloader'), exist_ok=True)\n"
    "os.makedirs(os.path.join(B, 'partition_table'), exist_ok=True)\n"
    "open(os.path.join(B, 'bootloader', 'bootloader.bin'), 'wb').write(b'\\xe9' * 64)\n"
    "open(os.path.join(B, 'partition_table', 'partition-table.bin'), 'wb').write(b'\\xaa' * 48)\n"
    "body = ('app:%s:%s\\n' % (target, mods)).encode()\n"
    "open(os.path.join(B, 'mosaic_%s.bin' % target), 'wb').write(body)\n"
    "open(os.path.join(B, 'flash_args'), 'w').write(\n"
    "    '0x0 bootloader/bootloader.bin\\n'\n"
    "    '0x8000 partition_table/partition-table.bin\\n'\n"
    "    '0x10000 mosaic_%s.bin\\n' % target)\n";

static int read_all(const char *path, unsigned char *buf, size_t cap, size_t *n)
{
    FILE *f = fopen(path, "rb");
    size_t got;
    if (!f) return -1;
    got = fread(buf, 1, cap, f);
    fclose(f);
    *n = got;
    return 0;
}

static int make_temp_dir(char *out, size_t cap)
{
#ifdef _WIN32
    char temp[MAX_PATH]; (void)cap;
    if (!GetTempPathA(sizeof temp, temp) || !GetTempFileNameA(temp, "msb", 0, out)) return -1;
    DeleteFileA(out);
    if (!CreateDirectoryA(out, NULL)) return -1;
    return 0;
#else
    if (cap < sizeof "/tmp/msbuild-XXXXXX") return -1;
    snprintf(out, cap, "/tmp/msbuild-XXXXXX");
    return mkdtemp(out) ? 0 : -1;
#endif
}

int main(void)
{
    char base[512];
    char root[512], idf[512], mrom[600], sidecar[640];
    ms_build_req_t rq;
    char err[512];
    size_t n = 0;
    unsigned char buf[4096];
    ms_mrom_t m;

    if (make_temp_dir(base, sizeof base) != 0) { printf("  FAIL temp directory\n"); return 1; }
    printf("mosaic build tests in %s\n", base);
#ifdef _WIN32
    CHECK(ensure_python_path() == 0, "python on PATH for fake IDF");
#endif

    snprintf(root, sizeof root, "%s/root", base);
    mkdirs(root);
    mkdirs(root); /* parents */
    {
        char p[600];
        snprintf(p, sizeof p, "%s/modules/core.vm", root); mkdirs(p);
        snprintf(p, sizeof p, "%s/modules/core.vm/module.json", root);
        put(p, "{\n  \"id\": \"core.vm\", \"chips\": [\"esp32\", \"s3\", \"p4\", \"cyd\"],\n"
               "  \"flash\": 41, \"ram\": 11\n}\n");
        snprintf(p, sizeof p, "%s/modules/display.ppu16", root); mkdirs(p);
        snprintf(p, sizeof p, "%s/modules/display.ppu16/module.json", root);
        put(p, "{\n  \"id\": \"display.ppu16\", \"chips\": [\"p4\", \"cyd\"],\n"
               "  \"flash\": 88, \"ram\": 24\n}\n");
        snprintf(p, sizeof p, "%s/modules/net.lora", root); mkdirs(p);
        snprintf(p, sizeof p, "%s/modules/net.lora/module.json", root);
        put(p, "{\n  \"id\": \"net.lora\", \"chips\": [\"p4\"], \"flash\": 30, \"ram\": 8\n}\n");
        snprintf(p, sizeof p, "%s/ports/esp32", root); mkdirs(p);
    }
    snprintf(idf, sizeof idf, "%s/idf", base);
    mkdirs(idf);
    {
        char p[600];
        snprintf(p, sizeof p, "%s/tools", idf); mkdirs(p);
        snprintf(p, sizeof p, "%s/tools/idf.py", idf); put(p, FAKE_IDF);
        snprintf(p, sizeof p, "%s/version.txt", idf); put(p, "fake-idf\n");
#ifdef _WIN32
        {
            char fakebin[600], export_bat[600], python_bat[600], pycmd[1200];
            const char *python = getenv("MOSAIC_TEST_PYTHON");
            if (!python || !*python) {
                snprintf(err, sizeof err, "CMake must set MOSAIC_TEST_PYTHON for the Windows fake-IDF test");
                CHECK(0, "python configured for fake IDF");
            } else {
                snprintf(fakebin, sizeof fakebin, "%s/fakebin", idf); mkdirs(fakebin);
                snprintf(export_bat, sizeof export_bat, "%s/export.bat", idf);
                put(export_bat, "@echo off\r\nset \"IDF_PATH=%~dp0\"\r\nset \"PATH=%~dp0fakebin;%PATH%\"\r\nexit /b 0\r\n");
                snprintf(python_bat, sizeof python_bat, "%s/python.bat", fakebin);
                snprintf(pycmd, sizeof pycmd, "@echo off\r\n\"%s\" \"%%IDF_PATH%%tools\\idf.py\" %%*\r\nexit /b %%ERRORLEVEL%%\r\n", python);
                put(python_bat, pycmd);
            }
        }
#endif
    }
    setenv("MOSAIC_IDF_PATH", idf, 1);

    /* 1. a build with two modules produces a parseable .mrom at real offsets;
     *    the fake IDF runs the same pipeline on both POSIX and Windows. */
    snprintf(mrom, sizeof mrom, "%s/a.mrom", base);
    memset(&rq, 0, sizeof rq);
    rq.root = root; rq.chip = "esp32p4"; rq.modules = "core.vm,display.ppu16";
    rq.out = mrom; rq.node = 2;
    err[0] = 0;
    CHECK(ms_build_run(&rq, err, sizeof err) == 0, "build p4 succeeds");
    if (err[0]) printf("  note: %s\n", err);
    CHECK(read_all(mrom, buf, sizeof buf, &n) == 0 && n > 0, "the .mrom exists");
    CHECK(ms_mrom_parse(buf, n, &m) == 0, "the .mrom parses");
    CHECK(m.count == 3, "three segments: bootloader, table, app");
    CHECK(!strcmp(m.chip, "esp32p4"), "chip recorded");
    CHECK(m.node == 2, "node recorded");
    CHECK(m.seg[0].offset == 0x0 && m.seg[1].offset == 0x8000 && m.seg[2].offset == 0x10000,
          "offsets come from flash_args, not from a guess");
    CHECK(!strcmp(m.seg[2].name, "app") && m.seg[2].size == strlen("app:esp32p4:core.vm,display.ppu16\n"),
          "app payload is the one the build produced");
    CHECK(m.rom_id == ms_build_rom_id("esp32p4", "core.vm,display.ppu16"), "rom id matches the composition");
    snprintf(sidecar, sizeof sidecar, "%s.build.json", mrom);
    {
        unsigned char jsonbuf[1024]; size_t json_n = 0;
        CHECK(read_all(sidecar, jsonbuf, sizeof jsonbuf - 1, &json_n) == 0, "build metadata sidecar exists");
        if (json_n < sizeof jsonbuf) jsonbuf[json_n] = 0;
        CHECK(strstr((char *)jsonbuf, "\"chip\": \"esp32p4\"") != NULL, "sidecar records target chip");
#ifdef _WIN32
        CHECK(strstr((char *)jsonbuf, "\"esp_idf\": \"fake-idf\"") != NULL, "sidecar records IDF version");
#else
        CHECK(strstr((char *)jsonbuf, "\"esp_idf\": \"unknown\"") != NULL, "sidecar records fallback IDF version");
#endif
    }

    /* 2. order does not change the id; content does */
    CHECK(ms_build_rom_id("esp32p4", "display.ppu16,core.vm") ==
          ms_build_rom_id("esp32p4", "core.vm,display.ppu16"), "module order does not change the id");
    CHECK(ms_build_rom_id("esp32p4", "core.vm") != ms_build_rom_id("esp32p4", "core.vm,display.ppu16"),
          "a different module set is a different id");
    CHECK(ms_build_rom_id("esp32s3", "core.vm") != ms_build_rom_id("esp32p4", "core.vm"),
          "the same modules on another chip is a different id");

    /* 3. a chip that cannot run a module is refused before anything is built */
    memset(&rq, 0, sizeof rq);
    rq.root = root; rq.chip = "esp32s3"; rq.modules = "core.vm,net.lora";
    rq.out = mrom; rq.node = 1;
    err[0] = 0;
    CHECK(ms_build_run(&rq, err, sizeof err) == -2, "ineligible module is refused");
    CHECK(strstr(err, "E_CHIP_INELIGIBLE") != NULL, "and says why");
    CHECK(strstr(err, "net.lora") != NULL, "and names the module");

    /* 4. an unknown module is not silently dropped */
    rq.modules = "core.vm,sensor.bme280";
    err[0] = 0;
    CHECK(ms_build_run(&rq, err, sizeof err) == -2, "unknown module is refused");
    CHECK(strstr(err, "E_UNKNOWN_MODULE") != NULL, "with the registry code");

    /* 5. the same selection builds again and lands on the same bytes */
    {
        char again[600];
        size_t n2 = 0;
        unsigned char b2[4096];
        ms_mrom_t m2;
        snprintf(again, sizeof again, "%s/b.mrom", base);
        memset(&rq, 0, sizeof rq);
        rq.root = root; rq.chip = "esp32p4"; rq.modules = "core.vm,display.ppu16";
        rq.out = again; rq.node = 2;
        err[0] = 0;
        CHECK(ms_build_run(&rq, err, sizeof err) == 0, "rebuild succeeds");
        CHECK(read_all(again, b2, sizeof b2, &n2) == 0 && n2 == n, "same size");
        CHECK(n2 == n && !memcmp(buf, b2, n), "same bytes: the cache does not drift");
        CHECK(ms_mrom_parse(b2, n2, &m2) == 0 && m2.rom_id == m.rom_id, "same rom id");
    }

#ifdef _WIN32
    /* 5b. Without an IDF install, the Windows path reports the missing
     * toolchain; it must never regress to the old POSIX-shell refusal. */
    setenv("MOSAIC_IDF_PATH", "C:\\mosaic-test-no-idf", 1);
    setenv("IDF_PATH", "C:\\mosaic-test-no-idf", 1);
    memset(&rq, 0, sizeof rq);
    rq.root = root; rq.chip = "esp32p4"; rq.modules = "core.vm";
    rq.out = mrom; rq.node = 0;
    err[0] = 0;
    CHECK(ms_build_run(&rq, err, sizeof err) == -1, "missing Windows IDF is refused cleanly");
    CHECK(strstr(err, "no ESP-IDF found") != NULL, "Windows reports the missing toolchain");
    CHECK(strstr(err, "POSIX shell") == NULL, "Windows no longer requires a POSIX shell");
#endif

    /* 6. root discovery works from a subdirectory */
    {
        char sub[600], found[600];
        snprintf(sub, sizeof sub, "%s/modules/core.vm", root);
        CHECK(ms_build_root(sub, found, sizeof found) == 0,
              "the tree is found from a subdirectory");
#ifdef _WIN32
        /* mkdtemp hands back "/tmp/..." but discovery returns the full
         * drive-letter form; compare resolved paths, not spellings. */
        char fa[600], fb2[600];
        CHECK(GetFullPathNameA(found, sizeof fa, fa, NULL) != 0, "resolve found");
        CHECK(GetFullPathNameA(root, sizeof fb2, fb2, NULL) != 0, "resolve root");
        for (char *p = fa; *p; p++) if (*p == '/') *p = '\\';
        for (char *p = fb2; *p; p++) if (*p == '/') *p = '\\';
        CHECK(_stricmp(fa, fb2) == 0, "and it is the same tree");
#else
        CHECK(!strcmp(found, root), "and it is the same tree");
#endif
    }

    /* 7. the registry persists, edits in place and forgets */
    {
        char home[512], path[600];
        ms_board_t b, got;
        snprintf(home, sizeof home, "%s/home", base);
        mkdirs(home);
        setenv("MOSAIC_HOME", home, 1);
        memset(&b, 0, sizeof b);
        snprintf(b.name, sizeof b.name, "kitchen");
        snprintf(b.chip, sizeof b.chip, "esp32s3");
        snprintf(b.modules, sizeof b.modules, "core.vm");
        snprintf(b.port, sizeof b.port, "/dev/ttyACM0");
        b.node = 3;
        CHECK(ms_boards_add(&b, err, sizeof err) == 0, "board added");
        CHECK(ms_boards_find("kitchen", &got) == 0, "board found after a restart");
        CHECK(got.node == 3 && !strcmp(got.port, "/dev/ttyACM0"), "fields survive the file");
        snprintf(b.port, sizeof b.port, "/dev/ttyUSB7");
        CHECK(ms_boards_add(&b, err, sizeof err) == 0, "board re-added");
        CHECK(ms_boards_find("kitchen", &got) == 0 && !strcmp(got.port, "/dev/ttyUSB7"),
              "the port followed the replug, not a second record");
        CHECK(ms_boards_set_image("kitchen", "deadbeef", NULL) == 0, "image recorded");
        CHECK(ms_boards_find("kitchen", &got) == 0 && !strcmp(got.image, "deadbeef"), "image read back");
        CHECK(ms_boards_each(NULL, NULL) == 1, "one record, not two");
        CHECK(ms_boards_remove("kitchen", err, sizeof err) == 0, "board removed");
        CHECK(ms_boards_find("kitchen", &got) != 0, "and is gone");
        CHECK(ms_boards_path(path, sizeof path) == 0 && strstr(path, "home"), "registry lives under MOSAIC_HOME");
        unsetenv("MOSAIC_HOME");
    }

    printf("  %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
