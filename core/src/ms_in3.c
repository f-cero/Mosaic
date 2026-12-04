/* SPDX-License-Identifier: Apache-2.0 */
#include "mosaic/ms_in3.h"
#include <string.h>

void ms_in3_init(ms_in3_t *in) { memset(in, 0, sizeof *in); }

void ms_in3_wire(ms_in3_t *in, uint8_t control, uint8_t mask)
{
    if (control < MS_IN_CONTROLS) in->wire[control] = (uint8_t)(mask & MS_SIG_ALL);
}

int ms_in3_decode(ms_in3_t *in, uint16_t pad, uint32_t tick, ms_in_event_t *out, int cap)
{
    int n = 0;
    for (uint8_t c = 0; c < MS_IN_CONTROLS; c++) {
        uint8_t m = in->wire[c];
        if (!m) continue;
        int was = (in->prev >> c) & 1, is = (pad >> c) & 1;
        if ((m & MS_SIG_DOWN) && is && !was && n < cap) {
            out[n].signal = MS_SIG_DOWN; out[n].control = c; out[n].value = 1; out[n].tick = tick; n++;
        }
        if ((m & MS_SIG_LIFT) && !is && was && n < cap) {
            out[n].signal = MS_SIG_LIFT; out[n].control = c; out[n].value = 0; out[n].tick = tick; n++;
        }
        if ((m & MS_SIG_LEVEL) && n < cap) {
            out[n].signal = MS_SIG_LEVEL; out[n].control = c; out[n].value = (uint8_t)is; out[n].tick = tick; n++;
        }
    }
    in->prev = pad;
    return n;
}

int ms_in3_shipped(const ms_in3_t *in)
{
    int n = 0;
    for (uint8_t c = 0; c < MS_IN_CONTROLS; c++) {
        uint8_t m = in->wire[c];
        n += ((m & MS_SIG_DOWN) ? 1 : 0) + ((m & MS_SIG_LIFT) ? 1 : 0) + ((m & MS_SIG_LEVEL) ? 1 : 0);
    }
    return n;
}
