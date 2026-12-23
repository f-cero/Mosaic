/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_pal.h: palette cycling and per-plane palette swap (PLAT-036).
 *
 * Two features that look like one and are not:
 *
 *   a *shift* moves a whole background plane to a different 16-colour bank, so
 *   two planes can use the same tile indices and still be different colours.
 *   It is static data that a cart may change whenever it likes, and it costs the
 *   renderer one add per pixel.
 *
 *   a *cycle* rotates the colours inside a bank while the game runs: water
 *   flows, lava pulses, a lamp flickers. It is the one palette feature a cart
 *   should never implement itself, because doing it per-frame from bytecode
 *   costs instructions in every frame of the game's life to move eight numbers.
 *
 * Together they answer the question that makes cycling usable at all: how do I
 * animate the water without animating the walls? Give the water its own bank
 * with a shift, then cycle that bank. Cycling a bank two planes share animates
 * both of them, which is correct and worth knowing before it surprises you.
 *
 * Both are declared in the manifest (`cycle=`, `bg_pal=`) rather than driven by
 * opcodes: neither is a per-frame decision, and the ISA has enough in it.
 */
#ifndef MOSAIC_MS_PAL_H
#define MOSAIC_MS_PAL_H
#include "mosaic/ms_render.h"

#define MS_PAL_MAX_CYCLES 8

/* One bank rotating. `bank` 0 is the background palette, 1 the sprite palette:
 * the PPU has exactly two, and inventing a third here would be a lie about the
 * hardware. `acc` counts frames and is the only state; nothing is time-based,
 * so a replay of N frames rotates exactly as far as the original.
 */
typedef struct {
    uint8_t bank;      /* 0 background, 1 sprites                          */
    uint8_t first;     /* first entry to rotate, inclusive                 */
    uint8_t last;      /* last entry to rotate, inclusive                  */
    uint8_t period;    /* frames per one-entry step (1 = every frame)      */
    uint8_t acc;       /* frames accumulated toward the next step          */
    uint8_t on;        /* 1 when first < last                              */
} ms_pal_cycle_t;

/* Rotate entries [first..last] of `bank` one step forward: the colour at
 * `last` moves to `first`, everything else shifts up. Nothing outside the range
 * is touched, which is the whole point of a range. */
void ms_pal_rotate(ms_ppu_t *ppu, int bank, int first, int last);

/* Configure one cycle. Returns 0, or -1 when the range is empty or out of
 * bounds (first >= last, or last >= 256). An empty range is a cart that meant
 * to name one entry, which cannot cycle. */
int  ms_pal_cycle_init(ms_pal_cycle_t *c, int bank, int first, int last, int period);

/* Advance every cycle by one frame, rotating whichever are due. Called once per
 * frame from the game update, after anything that writes palette entries, so a
 * cart's own write on frame N is what gets rotated on frame N+1. Returns the
 * number of rotations performed, which is what a test counts. */
int  ms_pal_tick(ms_ppu_t *ppu, ms_pal_cycle_t *cyc, int n);

/* Parse `cycle=` and `bg_pal=` lines out of a cart manifest.
 *
 *   cycle=bank,first,last,period     ; repeatable, up to MS_PAL_MAX_CYCLES
 *   bg_pal=plane,shift               ; repeatable, one per background plane
 *
 * Returns the number of cycles configured (>= 0), or -1 if the manifest asked
 * for more cycles than fit. A malformed line is skipped rather than fatal: a
 * cart that mistypes a palette animation should still play. The plane shifts
 * are written into `shift[MS_MAX_BG]`, which the caller applies to its planes
 * once the PPU exists. */
int  ms_pal_declare(const char *manifest, ms_pal_cycle_t *cyc, int cap,
                    uint8_t *shift, int n_planes);

#endif
