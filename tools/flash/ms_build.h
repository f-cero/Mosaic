/* SPDX-License-Identifier: Apache-2.0 */
/* Compile-to-order: turn a chip + module selection into a .mrom, without the
 * user installing ESP-IDF or driving idf.py. The IDF project is generated per
 * chip, the build is cached per composition, and the offsets are read from the
 * build's own flash_args rather than assumed. */
#ifndef MS_BUILD_H
#define MS_BUILD_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *root;      /* repo root; NULL = search upward from cwd */
    const char *chip;      /* IDF target: esp32, esp32s3, esp32p4 */
    const char *modules;   /* comma separated module ids, may be "" */
    const char *out;       /* .mrom path */
    int node;
    int provision;         /* allow a managed ESP-IDF download */
    int verbose;
} ms_build_req_t;

/* 0 ok; -1 usage/environment; -2 a module the chip cannot run; -3 build failed */
int ms_build_run(const ms_build_req_t *rq, char *err, size_t errcap);

/* Finds the tree holding modules/ and ports/esp32. 0 on success. */
int ms_build_root(const char *start, char *out, size_t cap);

/* Deterministic composition id: same chip + same module set = same id. */
uint32_t ms_build_rom_id(const char *chip, const char *modules);

/* Checks each id exists and lists this chip. Returns the count, or -1. */
int ms_build_modules_ok(const char *root, const char *chip, const char *modules,
                        char *err, size_t errcap);

#endif
