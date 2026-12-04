/* SPDX-License-Identifier: Apache-2.0 */
/* A chip in a file: a pty that answers the ROM loader protocol, so the
 * flasher can be tested end to end without hardware. POSIX only; it is a
 * test fixture, never part of the shipped CLI. */
#ifndef MS_SIM_H
#define MS_SIM_H

#include <stdint.h>

#if !defined(_WIN32)

typedef struct ms_sim ms_sim_t;

ms_sim_t *ms_sim_new(uint32_t flash_size);
const char *ms_sim_path(const ms_sim_t *s);
uint8_t *ms_sim_flash(ms_sim_t *s, uint32_t *size);
/* Makes MD5 replies wrong, so verification failure can be exercised. */
void ms_sim_lie_about_md5(ms_sim_t *s, int on);
void ms_sim_stop(ms_sim_t *s);
void ms_sim_free(ms_sim_t *s);

#endif

#endif
