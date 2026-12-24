/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_font.c: FNT1 parsing and glyph lookup (PLAT-086). */
#include "mosaic/ms_font.h"

#define F_HDR   8u
#define F_FACE  8u

static unsigned font_nfaces(const uint8_t *b) { return b[1]; }
static unsigned font_glyphs(const uint8_t *b) { return (unsigned)(b[3] - b[2] + 1); }
static size_t font_woff(const uint8_t *b) { return (size_t)F_HDR + (size_t)font_nfaces(b) * F_FACE; }
static size_t font_toff(const uint8_t *b) { return font_woff(b) + (size_t)font_nfaces(b) * font_glyphs(b); }

int ms_check_font(const void *blob, size_t size)
{
    const uint8_t *b = (const uint8_t *)blob;
    if (!b || size < (size_t)F_HDR + F_FACE + 1u) return 0;
    if (b[0] != 1u) return 0;                       /* version                  */
    const unsigned nf = b[1];
    if (nf < 1u || nf > MS_FONT_MAX_FACES) return 0;
    if (b[2] < 32u || b[3] > 127u || b[3] < b[2]) return 0;
    if ((b[4] & ~1u) || b[5] || b[6] || b[7]) return 0;
    const unsigned G = (unsigned)(b[3] - b[2] + 1u);
    if (G < 1u || G > MS_FONT_MAX_GLYPHS) return 0;
    const size_t woff = font_woff(b), toff = font_toff(b);
    if (size < toff) return 0;
    unsigned tcount = 0;
    for (unsigned fi = 0; fi < nf; fi++) {
        const uint8_t *fr = b + F_HDR + fi * F_FACE;
        const unsigned ht = fr[0], mw = fr[1], vm = fr[2];
        if (ht < 1u || ht > MS_FONT_MAX_CELLS) return 0;
        if (mw < 1u || mw > MS_FONT_MAX_CELLS) return 0;
        if ((vm & 1u) == 0 || (vm & ~3u)) return 0;
        if (fr[6] || fr[7]) return 0;
        const unsigned base = (unsigned)fr[4] | ((unsigned)fr[5] << 8);
        if (base != tcount) return 0;                /* faces are contiguous     */
        const unsigned nvar = (vm & 1u) + ((vm >> 1) & 1u);
        unsigned sumw = 0;
        for (unsigned g = 0; g < G; g++) {
            const unsigned w = b[woff + fi * G + g];
            if (w < 1u || w > mw) return 0;
            sumw += w;
        }
        tcount += nvar * sumw * ht;
        if (tcount > MS_FONT_MAX_TILES) return 0;
    }
    if (size != toff + (size_t)tcount * 16u) return 0;
    return 1;
}

int ms_font_load(ms_font_t *f, const void *blob, size_t size)
{
    if (!f || !ms_check_font(blob, size)) return -1;
    f->blob = (const uint8_t *)blob;
    f->size = (uint32_t)size;
    return 0;
}

int ms_font_nfaces(const ms_font_t *f)   { return f && f->blob ? (int)font_nfaces(f->blob) : 0; }
int ms_font_first(const ms_font_t *f)    { return f && f->blob ? (int)f->blob[2] : 0; }
int ms_font_last(const ms_font_t *f)     { return f && f->blob ? (int)f->blob[3] : 0; }

static const uint8_t *face_rec(const ms_font_t *f, int face)
{
    return f->blob + F_HDR + (unsigned)face * F_FACE;
}

int ms_font_ht_cells(const ms_font_t *f, int face)
{
    if (!f || !f->blob || face < 0 || face >= (int)font_nfaces(f->blob)) return 0;
    return (int)face_rec(f, face)[0];
}

int ms_font_maxw_cells(const ms_font_t *f, int face)
{
    if (!f || !f->blob || face < 0 || face >= (int)font_nfaces(f->blob)) return 0;
    return (int)face_rec(f, face)[1];
}

int ms_font_px_height(const ms_font_t *f, int face)
{
    if (!f || !f->blob || face < 0 || face >= (int)font_nfaces(f->blob)) return 0;
    return (int)face_rec(f, face)[3];
}

int ms_font_has_shadow(const ms_font_t *f, int face)
{
    if (!f || !f->blob || face < 0 || face >= (int)font_nfaces(f->blob)) return 0;
    return (face_rec(f, face)[2] & 2u) ? 1 : 0;
}

int ms_font_face_for_px(const ms_font_t *f, int px)
{
    if (!f || !f->blob) return 0;
    int best = 0, bestd = 1 << 30;
    for (int i = 0; i < (int)font_nfaces(f->blob); i++) {
        int d = ms_font_px_height(f, i) - px;
        if (d < 0) d = -d;
        if (d < bestd) { bestd = d; best = i; }      /* ties keep the smaller   */
    }
    return best;
}

int ms_font_glyph(const ms_font_t *f, int face, int shadow, int ch, int *w_cells, int *tile)
{
    if (!f || !f->blob) return -1;
    const uint8_t *b = f->blob;
    if (face < 0 || face >= (int)font_nfaces(b)) return -1;
    const unsigned first = b[2], last = b[3];
    if (ch < (int)first || ch > (int)last) return -1;
    const unsigned G = font_glyphs(b);
    const uint8_t *fr = b + F_HDR + (unsigned)face * F_FACE;
    const unsigned ht = fr[0], vm = fr[2];
    const unsigned base = (unsigned)fr[4] | ((unsigned)fr[5] << 8);
    const uint8_t *wt = b + font_woff(b) + (unsigned)face * G;
    const unsigned g = (unsigned)(ch - (int)first);
    unsigned sumw = 0, prefix = 0;
    for (unsigned i = 0; i < G; i++) {
        if (i == g) prefix = sumw;
        sumw += wt[i];
    }
    const unsigned vi = (shadow && (vm & 2u)) ? 1u : 0u;
    const unsigned t = base + vi * sumw * ht + prefix * ht;
    if (t + (unsigned)wt[g] * ht > MS_FONT_MAX_TILES) return -1;
    if (w_cells) *w_cells = (int)wt[g];
    if (tile) *tile = (int)t;
    return 0;
}

const uint8_t *ms_font_tile_base(const ms_font_t *f)
{
    return f && f->blob ? f->blob + font_toff(f->blob) : NULL;
}

uint32_t ms_font_bytes(const ms_font_t *f)
{
    return f ? f->size : 0;
}
