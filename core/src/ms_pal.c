/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_pal.c: PLAT-036. See ms_pal.h for why there are two features. */
#include "mosaic/ms_pal.h"
#include <stdlib.h>
#include <string.h>

static uint16_t *bank_of(ms_ppu_t *ppu, int bank)
{
    if (!ppu) return NULL;
    return bank ? ppu->pal_spr : ppu->pal_bg;
}

void ms_pal_rotate(ms_ppu_t *ppu, int bank, int first, int last)
{
    uint16_t *p = bank_of(ppu, bank);
    if (!p || first < 0 || last < first || last >= MS_PAL_ENTRIES) return;
    if (first == last) return;                  /* one entry has nowhere to go */

    const uint16_t head = p[last];
    for (int i = last; i > first; i--) p[i] = p[i - 1];
    p[first] = head;
}

int ms_pal_cycle_init(ms_pal_cycle_t *c, int bank, int first, int last, int period)
{
    if (!c) return -1;
    memset(c, 0, sizeof *c);
    if (bank < 0 || bank > 1) return -1;
    if (first < 0 || last < 0 || last >= MS_PAL_ENTRIES) return -1;
    if (first >= last) return -1;
    c->bank = (uint8_t)bank;
    c->first = (uint8_t)first;
    c->last = (uint8_t)last;
    c->period = (uint8_t)(period < 1 ? 1 : period > 255 ? 255 : period);
    c->on = 1;
    return 0;
}

int ms_pal_tick(ms_ppu_t *ppu, ms_pal_cycle_t *cyc, int n)
{
    int done = 0;
    if (!ppu || !cyc) return 0;
    for (int i = 0; i < n; i++) {
        ms_pal_cycle_t *c = &cyc[i];
        if (!c->on) continue;
        if (++c->acc < c->period) continue;
        c->acc = 0;
        ms_pal_rotate(ppu, c->bank, c->first, c->last);
        done++;
    }
    return done;
}

/* ---- manifest ------------------------------------------------------------ */

/* Is this line the key we want? `key=` at the start of a line, ignoring leading
 * spaces and comment lines, because a manifest is read by humans first. */
static int line_is(const char *s, const char *key, const char **rest, size_t restlen)
{
    size_t k = strlen(key);
    if (strncmp(s, key, k) != 0 || s[k] != '=') return 0;
    const char *p = s + k + 1;
    while (*p == ' ' || *p == '\t') p++;
    size_t n = 0;
    while (p[n] && p[n] != '\n' && p[n] != '\r' && n + 1 < restlen) n++;
    *rest = p;
    return (int)(n ? n : 1);
}

/* Comma-separated integers, up to `max`. Returns how many were read, or -1 if a
 * field was present but not a number. A short line is short, not an error: the
 * caller decides the default. */
static int csv_ints(const char *s, size_t len, int *out, int max)
{
    int n = 0;
    size_t i = 0;
    while (i < len && n < max) {
        while (i < len && (s[i] == ',' || s[i] == ' ' || s[i] == '\t')) i++;
        if (i >= len) break;
        int sign = 1;
        if (s[i] == '-') { sign = -1; i++; }
        if (i >= len || s[i] < '0' || s[i] > '9') return -1;
        long v = 0;
        while (i < len && s[i] >= '0' && s[i] <= '9') { v = v * 10 + (s[i] - '0'); i++; }
        if (v > 0x7FFF) v = 0x7FFF;
        out[n++] = (int)(sign * v);
    }
    return n;
}

int ms_pal_declare(const char *manifest, ms_pal_cycle_t *cyc, int cap,
                   uint8_t *shift, int n_planes)
{
    if (shift && n_planes > 0) memset(shift, 0, (size_t)n_planes);
    if (!manifest || !cyc || cap <= 0) return 0;

    int n = 0;
    const char *s = manifest;
    while (*s) {
        const char *e = s;
        while (*e && *e != '\n') e++;

        const char *rest = NULL;
        int len = line_is(s, "cycle", &rest, (size_t)(e - s) + 1);
        if (len > 0) {
            int v[4];
            const int got = csv_ints(rest, (size_t)len, v, 4);
            if (got == 4) {
                if (n >= cap) return -1;        /* asked for more than fits  */
                if (ms_pal_cycle_init(&cyc[n], v[0], v[1], v[2], v[3]) == 0) n++;
            }
        }

        len = line_is(s, "bg_pal", &rest, (size_t)(e - s) + 1);
        if (len > 0 && shift) {
            int v[2];
            if (csv_ints(rest, (size_t)len, v, 2) == 2) {
                if (v[0] >= 0 && v[0] < n_planes && v[1] >= 0 && v[1] < 16)
                    shift[v[0]] = (uint8_t)v[1];
            }
        }

        s = *e ? e + 1 : e;
    }
    return n;
}
