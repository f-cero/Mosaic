/* SPDX-License-Identifier: Apache-2.0 */
/* avatar_test — paper-doll avatars under the OAM cap (PLAT-068 / OH-002).
 *
 *   1. ms_av_put writes tile-order cells (an 8bpp OAM sprite's layout) and
 *      clips at the cell edge; zero texels stay holes.
 *   2. ms_av_compose: layer order, transparency, the 4-layer LOD, and the four
 *      facings (right == left mirrored, so it shares the cell).
 *   3. ms_av_key: changes with view, lod, tag or image; equal for facing 1/3.
 *   4. ms_av_emit: eight avatars = eight OAM entries (not 64); fields right;
 *      cache hits and recomposites counted; outfit swap and facing change
 *      recomposite exactly one; hidden avatar costs nothing; the OAM cap stops
 *      the emit and counts what was dropped.
 *   5. ms_av_sort: y order, cells travel with the avatar, no recomposite.
 *   6. Rendering: the composite frame is byte-identical to drawing every layer
 *      as its own sprite entry; the composite makes the PPU test 8x fewer
 *      sprite pixels; sprite hits equal the opaque texel count; facing 3 is the
 *      pixel mirror of facing 1.
 */
#include <stdio.h>
#include <string.h>
#include "mosaic/ms_avatar.h"

#define CW MS_AV_CELL_W
#define CH MS_AV_CELL_H
#define CB MS_AV_CELL_BYTES
#define W  320
#define H  240

static int fails, passes;
static char buf[512];

static void check(const char *name, int ok, const char *detail)
{
    if (ok) { passes++; printf("  PASS %s  [%s]\n", name, detail); }
    else { fails++; printf("  FAIL %s  [%s]\n", name, detail); }
}

static uint16_t col(int r, int g, int b)
{
    return (uint16_t)(((r & 31) << 11) | ((g & 63) << 5) | (b & 31));
}

/* Independent restatement of the 8bpp tile layout: 8 tiles across, 64 B a tile. */
static size_t cidx(int x, int y)
{
    return (size_t)(((y >> 3) * (CW >> 3) + (x >> 3)) * 64 + ((y & 7) << 3) + (x & 7));
}

static int nz(const uint8_t *c)
{
    int n = 0;
    for (size_t i = 0; i < CB; i++) n += c[i] != 0;
    return n;
}

static void fill_pat(uint8_t *c, int seed)
{
    for (size_t i = 0; i < CB; i++)
        c[i] = ((i * 7 + (size_t)seed * 13) % 10 < 7) ? (uint8_t)(1 + ((i + (size_t)seed) % 9)) : 0;
}

static uint8_t lin[CW * CH];
static uint8_t cA[CB], cB[CB], cD[CB], cO[CB], cO2[CB], cAlt[CB];
static uint8_t lc[8][CB];
static ms_av_def_t def, d8, alt;
static ms_av_scene_t sc;
static ms_ppu_t ppu, ppun;
static uint16_t fb[W * H], fbn[W * H];

static void setup_ppu(ms_ppu_t *p)
{
    ms_ppu_reset(p, MS_MODE_TEXT, W, H);
    for (int i = 0; i < 256; i++) p->pal_spr[i] = col((i * 3) & 31, (i * 5) & 63, (i * 7) & 31);
    p->fx.backdrop = col(1, 2, 3);
}

/* Every layer as its own OAM entry: what a paper doll costs without the module. */
static int emit_naive(const ms_av_scene_t *s, ms_ppu_t *p)
{
    int n = 0;
    for (unsigned i = 0; i < s->n; i++) {
        const ms_av_t *a = &s->av[i];
        if (!a->visible || !a->def) continue;
        const unsigned view = a->facing == 3 ? 1u : (a->facing < MS_AV_VIEWS ? a->facing : 0u);
        unsigned nl = a->def->n;
        if (nl > MS_AV_LAYERS) nl = MS_AV_LAYERS;
        for (unsigned k = 0; k < nl; k++) {
            if (a->lod && a->def->layer[k].lod) continue;
            const uint8_t *px = a->def->layer[k].px[view];
            if (!px) continue;
            if (p->oam_count >= MS_MAX_SPRITES) break;
            ms_oam_t *o = &p->oam[p->oam_count++];
            memset(o, 0, sizeof *o);
            o->x = a->x; o->y = a->y;
            o->w = MS_AV_CELL_W; o->h = MS_AV_CELL_H;
            o->bpp = 8; o->priority = a->priority & 3u;
            o->flags = (a->facing == 3) ? MS_OAM_FLIP_H : 0;
            o->affine = -1;
            o->tiles = px;
            n++;
        }
    }
    return n;
}

int main(void)
{
    /* ---- 1. ms_av_put: tile order and clipping --------------------------- */
    memset(cO, 0, CB);
    memset(lin, 0, sizeof lin);
    lin[0] = 9; lin[1] = 8; lin[2] = 7; lin[3] = 6;
    ms_av_put(cO, lin, 2, 2, 5, 3);
    snprintf(buf, sizeof buf, "nz %d idx(5,3) %zu tile0[29] %d", nz(cO), cidx(5, 3), cO[29]);
    check("put lands in tile order",
          nz(cO) == 4 && cO[cidx(5, 3)] == 9 && cO[cidx(6, 3)] == 8 &&
          cO[cidx(5, 4)] == 7 && cO[cidx(6, 4)] == 6 && cO[29] == 9, buf);
    memset(cO, 0, CB);
    memset(lin, 7, sizeof lin);
    ms_av_put(cO, lin, 4, 4, -2, -2);
    snprintf(buf, sizeof buf, "nz %d c(0,0)=%d", nz(cO), cO[cidx(0, 0)]);
    check("put clips at the cell edge",
          nz(cO) == 4 && cO[cidx(0, 0)] == 7 && cO[cidx(1, 1)] == 7 && cO[cidx(2, 2)] == 0, buf);
    memset(cO, 0, CB);
    memset(lin, 0, sizeof lin);
    lin[0] = 0; lin[1] = 5; lin[2] = 5; lin[3] = 5;
    ms_av_put(cO, lin, 2, 2, 10, 10);
    snprintf(buf, sizeof buf, "nz %d", nz(cO));
    check("put keeps zero texels as holes", nz(cO) == 3 && cO[cidx(10, 10)] == 0, buf);

    /* ---- 2. compose: single layer, order, transparency, LOD, views ------- */
    fill_pat(cA, 1);
    memset(&def, 0, sizeof def);
    def.n = 1;
    def.layer[0].px[0] = def.layer[0].px[1] = def.layer[0].px[2] = cA;
    int px = ms_av_compose(cO, &def, 0, 0);
    snprintf(buf, sizeof buf, "px %d nz %d", px, nz(cA));
    check("compose: one layer is its own cell", px == nz(cA) && memcmp(cO, cA, CB) == 0, buf);

    fill_pat(cB, 5);
    memset(cD, 2, CB);                       /* flat 2 = the under-layer */
    def.n = 2;
    def.layer[0].px[0] = def.layer[0].px[1] = def.layer[0].px[2] = cD;
    def.layer[1].px[0] = def.layer[1].px[1] = def.layer[1].px[2] = cB;
    px = ms_av_compose(cO, &def, 0, 0);
    int ok = 1;
    for (size_t k = 0; k < CB; k++) {
        const uint8_t want = cB[k] ? cB[k] : 2;
        if (cO[k] != want) { ok = 0; break; }
    }
    snprintf(buf, sizeof buf, "px %d", px);
    check("compose: later layer wins, its zeros show the layer below", ok && px == CB, buf);

    fill_pat(cA, 3);
    memset(&def, 0, sizeof def);
    def.n = 5;
    def.layer[0].px[0] = def.layer[0].px[1] = def.layer[0].px[2] = cD;
    def.layer[4].px[0] = def.layer[4].px[1] = def.layer[4].px[2] = cA;
    def.layer[4].lod = 1;
    px = ms_av_compose(cO, &def, 0, 1);
    int flat = 1;
    for (size_t k = 0; k < CB; k++) if (cO[k] != 2) { flat = 0; break; }
    const int px_core = px;
    px = ms_av_compose(cO, &def, 0, 0);
    int has_detail = 0;
    for (size_t k = 0; k < CB; k++) if (cA[k] && cO[k] == cA[k]) { has_detail = 1; break; }
    snprintf(buf, sizeof buf, "core px %d, full px %d, detail %d", px_core, px, has_detail);
    check("compose: LOD 1 = core layers only", flat && px_core == CB && has_detail && px == CB, buf);

    memset(&def, 0, sizeof def);
    def.n = 1;
    def.layer[0].px[0] = cA;
    def.layer[0].px[1] = cB;
    def.layer[0].px[2] = NULL;
    px = ms_av_compose(cO, &def, 0, 0);
    const int v0 = px == nz(cA) && memcmp(cO, cA, CB) == 0;
    px = ms_av_compose(cO, &def, 1, 0);
    const int v1 = px == nz(cB) && memcmp(cO, cB, CB) == 0;
    px = ms_av_compose(cO2, &def, 2, 0);
    const int v2 = px == 0 && nz(cO2) == 0;
    px = ms_av_compose(cO, &def, 3, 0);
    const int v3 = px == nz(cB) && memcmp(cO, cB, CB) == 0;
    snprintf(buf, sizeof buf, "down %d left %d up %d right %d", v0, v1, v2, v3);
    check("compose: facings map to views, right = side", v0 && v1 && v2 && v3, buf);

    /* ---- 3. key ---------------------------------------------------------- */
    const uint32_t k0 = ms_av_key(&def, 0, 0), k1 = ms_av_key(&def, 1, 0);
    const uint32_t k3 = ms_av_key(&def, 3, 0), kl = ms_av_key(&def, 0, 1);
    def.layer[0].tag = 7;
    const uint32_t kt = ms_av_key(&def, 0, 0);
    def.layer[0].tag = 0;
    def.layer[0].px[0] = cB;
    const uint32_t kp = ms_av_key(&def, 0, 0);
    snprintf(buf, sizeof buf, "k0 %08x k1 %08x k3 %08x", k0, k1, k3);
    check("key: view, lod, tag, image all change it; 1 == 3",
          k0 != k1 && k1 == k3 && kl != k0 && kt != k0 && kp != k0, buf);

    /* ---- 4. scene + emit -------------------------------------------------- */
    for (int k = 0; k < 8; k++) fill_pat(lc[k], k + 3);
    memset(&d8, 0, sizeof d8);
    d8.n = MS_AV_LAYERS;
    for (int k = 0; k < 8; k++) {
        d8.layer[k].px[0] = d8.layer[k].px[1] = d8.layer[k].px[2] = lc[k];
        d8.layer[k].lod = k >= 4 ? 1 : 0;
        d8.layer[k].tag = (uint16_t)(10 + k);
    }
    memset(cAlt, 4, CB);
    memset(&alt, 0, sizeof alt);
    alt.n = 1;
    alt.layer[0].px[0] = alt.layer[0].px[1] = alt.layer[0].px[2] = cAlt;

    ms_av_scene_reset(&sc);
    for (unsigned i = 0; i < MS_AV_OCCUPANTS; i++) {
        ms_av_t *a = ms_av_add(&sc, &d8, 10 + (int)i * 36, 20 + (int)(i % 3) * 40, (uint8_t)(i & 3));
        if (a) { a->visible = 1; a->id = (uint8_t)i; }
    }
    snprintf(buf, sizeof buf, "n %u", (unsigned)sc.n);
    check("scene: eight occupants, ninth refused",
          sc.n == MS_AV_OCCUPANTS && ms_av_add(&sc, &d8, 0, 0, 0) == NULL, buf);

    setup_ppu(&ppu);
    ppu.oam_count = 0;
    int w = ms_av_emit(&sc, &ppu);
    int fields_ok = (w == 8 && ppu.oam_count == 8 && sc.frame_oam == 8);
    for (int i = 0; i < 8 && fields_ok; i++) {
        const ms_oam_t *o = &ppu.oam[i];
        if (o->w != MS_AV_CELL_W || o->h != MS_AV_CELL_H || o->bpp != 8 ||
            o->tiles != sc.cell[i].cell || o->affine != -1 || o->x != sc.av[i].x ||
            o->y != sc.av[i].y || o->zoom != 0) fields_ok = 0;
        if ((sc.av[i].facing == 3) != ((o->flags & MS_OAM_FLIP_H) != 0)) fields_ok = 0;
    }
    snprintf(buf, sizeof buf, "written %d oam_count %u oam[0] %ux%u bpp %d",
             w, (unsigned)ppu.oam_count, ppu.oam[0].w, ppu.oam[0].h, ppu.oam[0].bpp);
    check("emit: one OAM entry per avatar, 64x64 8bpp, tiles = cell, flip on right",
          fields_ok, buf);

    ppu.oam_count = 0;
    w = ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "comps %u hits %u total %u", (unsigned)sc.frame_comps,
             (unsigned)sc.frame_hits, (unsigned)sc.composites);
    check("emit: unchanged frame = 0 composites, 8 cache hits",
          w == 8 && sc.frame_comps == 0 && sc.frame_hits == 8 && sc.composites == 8, buf);

    sc.av[2].facing = 1;
    ppu.oam_count = 0;
    ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "comps %u hits %u", (unsigned)sc.frame_comps, (unsigned)sc.frame_hits);
    check("emit: one avatar turns = exactly one composite", sc.frame_comps == 1 && sc.frame_hits == 7, buf);

    sc.av[4].def = &alt;                       /* outfit swap */
    ppu.oam_count = 0;
    ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "comps %u cell nz %d", (unsigned)sc.frame_comps, nz(sc.cell[4].cell));
    check("emit: outfit swap = one composite, new look in the cell",
          sc.frame_comps == 1 && nz(sc.cell[4].cell) == (int)CB && sc.cell[4].cell[0] == 4, buf);

    sc.av[0].visible = 0;
    ppu.oam_count = 0;
    w = ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "written %d comps %u hits %u", w, (unsigned)sc.frame_comps, (unsigned)sc.frame_hits);
    check("emit: hidden avatar costs no entry and no composite",
          w == 7 && sc.frame_comps == 0 && sc.frame_hits == 7, buf);

    ppu.oam_count = 124;                       /* 4 slots left, 7 avatars visible */
    w = ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "written %d dropped %u oam_count %u", w, (unsigned)sc.dropped, (unsigned)ppu.oam_count);
    check("emit: stops at the OAM cap, never writes past 128",
          w == 4 && sc.dropped == 3 && ppu.oam_count == MS_MAX_SPRITES, buf);
    sc.av[0].visible = 1;

    /* ---- 5. sort: y order, cells travel ----------------------------------- */
    for (unsigned i = 0; i < sc.n; i++) sc.av[i].y = (int16_t)(200 - (int)i * 20);
    ms_av_sort(&sc);
    int sorted = 1;
    for (unsigned i = 1; i < sc.n; i++) if (sc.av[i - 1].y > sc.av[i].y) sorted = 0;
    ppu.oam_count = 0;
    w = ms_av_emit(&sc, &ppu);
    snprintf(buf, sizeof buf, "top id %u y %d bottom id %u y %d comps %u",
             sc.av[0].id, sc.av[0].y, sc.av[sc.n - 1].id, sc.av[sc.n - 1].y, (unsigned)sc.frame_comps);
    check("sort: far first, cells travel with the avatar (0 composites)",
          sorted && sc.av[0].id == 7 && sc.av[7].id == 0 && sc.frame_comps == 0 && w == 8, buf);

    /* ---- 6. rendering ------------------------------------------------------ */
    ms_av_scene_reset(&sc);
    for (unsigned i = 0; i < 8; i++) {
        ms_av_t *a = ms_av_add(&sc, &d8, 16 + (int)(i % 4) * 76, 24 + (int)(i / 4) * 110, (uint8_t)(i & 3));
        if (a) { a->visible = 1; a->id = (uint8_t)i; a->lod = 0; }
    }
    setup_ppu(&ppu);
    ppu.oam_count = 0;
    ms_av_emit(&sc, &ppu);
    ms_ppu_render(&ppu, fb);
    setup_ppu(&ppun);
    ppun.oam_count = 0;
    const int nw = emit_naive(&sc, &ppun);
    ms_ppu_render(&ppun, fbn);
    int diff = 0;
    for (size_t i = 0; i < (size_t)W * H; i++) diff += fb[i] != fbn[i];
    snprintf(buf, sizeof buf, "entries %d, differing pixels %d", nw, diff);
    check("render: composite frame == naive one-entry-per-layer frame", nw == 64 && diff == 0, buf);

    long sum_px = 0;
    for (unsigned i = 0; i < 8; i++) sum_px += sc.cell[i].px;
    snprintf(buf, sizeof buf, "tests %u vs %u (x%.1f), hits %u = opaque texels %ld",
             (unsigned)ppu.stat_spr_tests, (unsigned)ppun.stat_spr_tests,
             (double)ppun.stat_spr_tests / (double)ppu.stat_spr_tests,
             (unsigned)ppu.stat_spr_hits, sum_px);
    check("render: 8x fewer sprite tests; hits = opaque texels",
          ppu.stat_spr_tests == 8u * 4096u && ppun.stat_spr_tests == 8u * ppu.stat_spr_tests &&
          ppu.stat_spr_hits == (uint32_t)sum_px && ppu.stat_spr_hits > 0, buf);

    /* mirror: facing 3 is facing 1 flipped inside the 64x64 box */
    ms_av_scene_reset(&sc);
    ms_av_t *m = ms_av_add(&sc, &d8, 100, 60, 1);
    m->visible = 1; m->lod = 0;
    setup_ppu(&ppu);
    ppu.oam_count = 0;
    ms_av_emit(&sc, &ppu);
    ms_ppu_render(&ppu, fb);
    sc.av[0].facing = 3;
    ppu.oam_count = 0;
    ms_av_emit(&sc, &ppu);
    ms_ppu_render(&ppu, fbn);
    int mir = 1;
    for (int y = 0; y < CH && mir; y++)
        for (int x = 0; x < CW; x++)
            if (fb[(60 + y) * W + 100 + x] != fbn[(60 + y) * W + 100 + (CW - 1 - x)]) { mir = 0; break; }
    snprintf(buf, sizeof buf, "facing 3 flags %d", (int)(ppu.oam[0].flags & MS_OAM_FLIP_H));
    check("render: right-facing sprite is the left-facing cell mirrored", mir && (ppu.oam[0].flags & MS_OAM_FLIP_H), buf);

    printf("%s (%d failures)\n", fails ? "FAILED" : "all checks passed", fails);
    printf("%d checks\n", passes + fails);
    return fails ? 1 : 0;
}
