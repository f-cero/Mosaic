/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_mat.h: palettes as data, not as a constant.
 *
 * A 320x240 RGB565 frame has 65 536 colours available and a texture has 256
 * indices. That ratio is the whole reason to use a palette: the same eight bits
 * of art can be stone, or rust, or a lit figure, depending on which 256 entries
 * they are looked up through. One palette for the world throws that away and
 * costs you the thing palettes are best at -- making an object *distinguishable*
 * from the surface behind it without drawing any more pixels.
 *
 * So a surface names a palette, and a scene is a small bank of them. Sixteen is
 * not arbitrary: it is what the strip pass needs once a road, its kerbs, its
 * roadside art, the karts and the sky each carry their own lit and shadowed
 * ramps (it was eight before that, which ran out). Sixteen 256-entry banks are
 * 8 KiB of RGB565 -- about one 64x64 texture.
 *
 * Index 0 is transparent, the PPU's existing convention. Nothing in this module
 * writes index 0 of a bank except the caller's own ramp start, and `ms_mat_hue`
 * refuses to touch it, because a tinted "transparent" is the classic way to get a
 * coloured square around every sprite.
 */
#ifndef MOSAIC_MS_MAT_H
#define MOSAIC_MS_MAT_H
#include "mosaic/ms_types.h"

#define MS_MAT_N    256
#define MS_MAT_MAX     16

/* A bank of palettes, laid out exactly as the renderer wants it: contiguous, so
 * `bank.rgb[p]` is a plain pointer offset and a texel is two loads. */
typedef struct {
    uint16_t rgb[MS_MAT_MAX][MS_MAT_N];
    uint8_t  n;
} ms_mat_bank_t;

/* Pack 5/6/5. Arguments are clamped, not masked: a caller passing 300 gets 31,
 * not 300 & 31 = 12, which would be a silent colour swap rather than a bug. */
uint16_t ms_mat_rgb(unsigned r, unsigned g, unsigned b);

/* Store an 8-bit RGB triple at `dst[i]`, converting to 5/6/5. */
void ms_mat_rgb8(uint16_t *dst, int i, unsigned r, unsigned g, unsigned b);

/* Fill `count` entries from `first` with a linear ramp between two colours,
 * inclusive of both ends. This is how every material in the engine is authored:
 * one line of intent, 24 usable shades, no hand-picked table to keep in sync. */
void ms_mat_ramp(uint16_t *dst, int first, int count, uint16_t a, uint16_t b);

/* Copy with an additive per-channel shift, clamping. Index 0 is skipped so
 * transparency survives a tint. Used for lighting variants of one material --
 * a wall lit and the same wall in shadow are one texture and two palettes. */
void ms_mat_hue(uint16_t *dst, const uint16_t *src, int r, int g, int b);

/* Saturation proxy in 5-bit units: max channel minus min channel, with green
 * scaled to 5 bits so the three are comparable. 0 is a grey, 31 is a pure hue.
 * This is the number that says "does this object blend into that wall". */
unsigned ms_mat_chroma(uint16_t c);

/* Channel distance, green weighted highest because the eye resolves it best.
 * Scaled to roughly 0..255 over the 5/6/5 range. */
unsigned ms_mat_dist(uint16_t a, uint16_t b);

/* Bank access. `ms_mat_bank_add` returns the new palette's index, or -1 when the
 * bank is full; `ms_mat_bank_at` returns NULL out of range, so a caller cannot
 * read past the bank with a bad texture id. */
int  ms_mat_bank_add(ms_mat_bank_t *b, const uint16_t *pal);
const uint16_t *ms_mat_bank_at(const ms_mat_bank_t *b, int i);

#endif
