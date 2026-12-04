/* SPDX-License-Identifier: Apache-2.0 */
/* Flash job: write a .mrom to a chip and prove what landed. Split out from
 * main.c so the tests drive exactly the code the CLI runs. */
#ifndef MS_FLASHJOB_H
#define MS_FLASHJOB_H

#include <stddef.h>

#include "ms_esp.h"
#include "ms_mrom.h"

/* Returns 0, -1 on transport/protocol failure, -2 on a CRC-verified image
 * mismatch, -3 on a post-write MD5 mismatch. err[] is filled on failure. */
int ms_job_flash(ms_esp_t *t, const ms_mrom_t *m, ms_progress_fn cb, void *ctx,
                 char *err, size_t errcap);
int ms_job_verify(ms_esp_t *t, const ms_mrom_t *m, char *err, size_t errcap);

#endif
