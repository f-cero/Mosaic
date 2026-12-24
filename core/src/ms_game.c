/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_game.c: cart -> live game object. */
#include "mosaic/ms_game.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

enum { MS_GAME_OPENING = 1, MS_GAME_TITLE = 2, MS_GAME_ATTRACT = 3, MS_GAME_PLAY = 4 };

/* MVID uses the shared BG palette registers, so restore them when a clip stops. */
static void stop_video(ms_game_t *g)
{
    if (!g) return;
    ms_video_stop(&g->video);
    if (g->video_palette_saved && g->ppu) {
        memcpy(g->ppu->pal_bg, g->video_saved_palette, sizeof(g->video_saved_palette));
        g->ppu->fx.brightness = g->video_saved_brightness;
        g->video_palette_saved = 0;
    }
}

static int play_clip(ms_game_t *g, const char *asset_name, int stage)
{
    ms_asset_t a;
    if (!g || !g->cart || !g->ppu || ms_cart_find(g->cart, asset_name, &a) != 0 ||
        a.kind != MS_A_MVID) return 0;
    memcpy(g->video_saved_palette, g->ppu->pal_bg, sizeof(g->video_saved_palette));
    g->video_saved_brightness = g->ppu->fx.brightness;
    g->video_palette_saved = 1;
    if (ms_video_open(&g->video, a.data, a.size) != 0) {
        g->video_palette_saved = 0;
        return 0;
    }
    ms_video_bind(&g->video, g->ppu, 1);
    g->game_stage = (uint8_t)stage;
    return 1;
}

static void game_select_scene(ms_game_t *g, int flight)
{
    if (!g || !g->ppu) return;
    g->ppu->bg[0] = flight ? g->flight_bg : g->title_bg;
    /* PLAT-028: scroll rates, applied wherever a scene is picked (bg[0] is
     * recopied above, so the rates have to be set after the copy). */
    for (int i = 0; i < (int)g->man.n_par && i < (int)MS_MAX_BG; i++) {
        g->ppu->bg[i].par_x = g->man.par_x[i];
        g->ppu->bg[i].par_y = g->man.par_y[i];
        g->ppu->bg[i].par_on = 1;
    }
    memcpy(g->ppu->pal_bg, flight ? g->flight_palette : g->title_palette,
           sizeof(g->title_palette));
    g->ppu->fx.brightness = 16;
}

/* The fighter and target are OAM billboards: their vector-authored sprite
 * frames carry explicit foreshortening at three virtual depths. */
static void game_sprite(ms_game_t *g, unsigned frame, int x, int y, unsigned priority)
{
    if (!g || !g->ppu || !g->sheet_count || frame >= g->sheets[0].n_frames ||
        g->ppu->oam_count >= MS_MAX_SPRITES) return;
    ms_sheet_t *s = &g->sheets[0];
    ms_frame_t f;
    ms_sheet_frame(s, frame, &f);
    ms_oam_t *o = &g->ppu->oam[g->ppu->oam_count++];
    memset(o, 0, sizeof(*o));
    o->x = (int16_t)(x - f.px);
    o->y = (int16_t)(y - f.py);
    o->w = (uint8_t)(f.wt * 8); o->h = (uint8_t)(f.ht * 8);
    o->bpp = s->bpp; o->priority = (uint8_t)priority; o->affine = -1;
    o->tiles = s->tiles + (size_t)f.tile_base * (s->bpp == 8 ? 64u : 32u);
}

static void game_start_play(ms_game_t *g, int attract)
{
    g->game_stage = (uint8_t)(attract ? MS_GAME_ATTRACT : MS_GAME_PLAY);
    g->combat_frame = 0; g->score = 0; g->shots_fired = 0; g->hits = 0;
    g->player_x = 80; g->player_y = 96; g->roll_frames = 0; g->fire_cooldown = 0;
    g->voice_cursor = 0; g->voice_phase = 0; g->voice_playing = g->voice_samples != 0;
    memset(g->shots, 0, sizeof(g->shots));
    memset(g->enemies, 0, sizeof(g->enemies));
    game_select_scene(g, 1);
}

static void game_combat(ms_game_t *g, const ms_input_t *in, int attract)
{
    const uint16_t held = in ? in->held : 0;
    const uint16_t pressed = in ? in->pressed : 0;
    const unsigned t = ++g->combat_frame;
    if (!attract) {
        if (held & MS_BTN_LEFT)  g->player_x -= 2;
        if (held & MS_BTN_RIGHT) g->player_x += 2;
        if (held & MS_BTN_UP)    g->player_y -= 2;
        if (held & MS_BTN_DOWN)  g->player_y += 2;
        if (pressed & MS_BTN_B) g->roll_frames = 18;
        if (pressed & MS_BTN_SELECT) { g->voice_playing = 0; g->game_stage = MS_GAME_TITLE; g->title_idle_frames = 0; game_select_scene(g, 0); return; }
    } else {
        /* Predictable attract loop: a slow banked weave and cadence fire. */
        const unsigned phase = t % 192u;
        g->player_x = (int16_t)(44 + (phase < 96 ? phase : 192 - phase));
        if ((t & 7u) == 0) { (void)pressed; }
    }
    if (g->player_x < 12) g->player_x = 12;
    if (g->player_x > 148) g->player_x = 148;
    if (g->player_y < 26) g->player_y = 26;
    if (g->player_y > 104) g->player_y = 104;
    if (g->roll_frames) g->roll_frames--;

    if (g->fire_cooldown) g->fire_cooldown--;
    if (((!attract && (pressed & MS_BTN_A)) || (attract && (t % 8u == 0))) && !g->fire_cooldown) {
        for (unsigned i = 0; i < MS_GAME_MAX_SHOTS; i++) if (!g->shots[i].active) {
            g->shots[i].x = g->player_x; g->shots[i].y = g->player_y - 11;
            g->shots[i].active = 1; g->shots_fired++; g->fire_cooldown = 8;
            ms_game_sfx(g, 81, 88);
            if ((t % 120u) == 0) ms_game_sfx(g, 54, 72); /* short radio-like synth chirp */
            break;
        }
    }
    for (unsigned i = 0; i < MS_GAME_MAX_SHOTS; i++) if (g->shots[i].active) {
        g->shots[i].y -= 4;
        if (g->shots[i].y < 12) g->shots[i].active = 0;
    }
    if (t % 48u == 1u) {
        for (unsigned i = 0; i < MS_GAME_MAX_ENEMIES; i++) if (!g->enemies[i].active) {
            g->enemies[i].x = (int16_t)(24 + ((t / 48u * 37u) % 112u));
            g->enemies[i].depth = 0; g->enemies[i].active = 1; break;
        }
    }
    for (unsigned i = 0; i < MS_GAME_MAX_ENEMIES; i++) if (g->enemies[i].active) {
        ms_game_enemy_t *e = &g->enemies[i];
        if (e->depth < 80) e->depth = (uint16_t)(e->depth + (attract ? 2 : 1));
        int ey = 24 + (int)e->depth;
        int hit = 0;
        for (unsigned j = 0; j < MS_GAME_MAX_SHOTS; j++) {
            ms_game_shot_t *s = &g->shots[j];
            if (s->active && abs((int)s->x - (int)e->x) < 12 && abs((int)s->y - ey) < 12) {
                s->active = 0; hit = 1; break;
            }
        }
        if (hit) { e->active = 0; g->hits++; g->score += 100; ms_game_sfx(g, 81, 96); }
        else if (ey > 116) e->active = 0;
    }
    if (attract && t >= 1800u) { g->game_stage = MS_GAME_TITLE; g->title_idle_frames = 0; game_select_scene(g, 0); return; }

    const unsigned player_frame = g->roll_frames ? 3u : (held & MS_BTN_LEFT) ? 1u :
                                  (held & MS_BTN_RIGHT) ? 2u : 0u;
    game_sprite(g, player_frame, g->player_x, g->player_y, 0);
    for (unsigned j = 0; j < MS_GAME_MAX_SHOTS; j++)
        if (g->shots[j].active) game_sprite(g, 7, g->shots[j].x, g->shots[j].y, 1);
    for (unsigned i = 0; i < MS_GAME_MAX_ENEMIES; i++) if (g->enemies[i].active) {
        const unsigned frame = g->enemies[i].depth < 25 ? 4u : g->enemies[i].depth < 55 ? 5u : 6u;
        game_sprite(g, frame, g->enemies[i].x, 24 + (int)g->enemies[i].depth, 1);
    }
}


const char *ms_game_error(const ms_game_t *g) { return g ? g->error : "no game"; }

int ms_sheet_parse(ms_sheet_t *s, const void *data, size_t bytes)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!s || !ms_check_sheet(p, bytes)) return -1;
    memset(s, 0, sizeof(*s));
    s->spr1 = (uint8_t)(ms_rd32(p) == MS_SPR1_MAGIC);
    s->bpp = p[5];
    s->n_pal = ms_rd16(p + 6);
    s->n_tiles = ms_rd16(p + 8);
    s->n_frames = ms_rd16(p + 10);
    s->pal = (const uint16_t *)(const void *)(p + 14);
    size_t off = 14u + (size_t)s->n_pal * 2u;
    s->tiles = p + off;
    off += (size_t)s->n_tiles * (s->bpp == 8 ? 64u : 32u);
    s->frames_raw = p + off;
    return 0;
}

void ms_sheet_frame(const ms_sheet_t *s, unsigned idx, ms_frame_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!s || idx >= s->n_frames) return;
    const uint8_t *f = s->frames_raw + (size_t)idx * (s->spr1 ? 6u : 8u);
    out->tile_base = ms_rd16(f);
    out->wt = f[2];
    out->ht = f[3];
    out->px = (int8_t)f[4];
    out->py = (int8_t)f[5];
    out->flags = s->spr1 ? 0 : f[6];
}

static int key_val(const char *text, const char *key, char *out, size_t cap)
{
    size_t klen = strlen(key);
    const char *p = text;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len > klen && p[klen] == '=' && strncmp(p, key, klen) == 0) {
            size_t n = len - klen - 1;
            if (n >= cap) n = cap - 1;
            memcpy(out, p + klen + 1, n);
            out[n] = 0;
            return 0;
        }
        p = e ? e + 1 : NULL;
    }
    return -1;
}

/* PLAT-028: one rate: `1`, `0.5`, `0.25` (0..4.0) -> 8.8 fixed. */
static int par_rate(const char *s, const char **end, uint16_t *out)
{
    const char *p = s;
    if (*p < '0' || *p > '9') return -1;
    long ip = 0;
    while (*p >= '0' && *p <= '9') {
        ip = ip * 10 + (*p - '0');
        p++;
        if (ip > 4) return -1;
    }
    long fr = 0, scale = 1;
    if (*p == '.') {
        p++;
        int nd = 0;
        while (*p >= '0' && *p <= '9' && nd < 4) { fr = fr * 10 + (*p - '0'); scale *= 10; p++; nd++; }
        if (!nd || (*p >= '0' && *p <= '9')) return -1;
    }
    const long v = ip * 256 + (fr * 256 + scale / 2) / scale;
    if (v < 0 || v > 4 * 256) return -1;
    *out = (uint16_t)v;
    *end = p;
    return 0;
}

int ms_parallax_parse(const char *s, ms_manifest_t *m)
{
    if (!s || !m || !*s) return -1;
    int n = 0;
    const char *p = s;
    for (;;) {
        if (n >= (int)MS_MAX_BG) return -1;
        uint16_t fx = 0, fy = 0;
        const char *e = p;
        if (par_rate(p, &e, &fx) != 0) return -1;
        fy = fx;
        if (*e == ':') { if (par_rate(e + 1, &e, &fy) != 0) return -1; }
        m->par_x[n] = fx; m->par_y[n] = fy; n++;
        if (*e == ',') { p = e + 1; continue; }
        if (*e) return -1;
        break;
    }
    m->n_par = (uint8_t)n;
    return 0;
}

int ms_manifest_parse(ms_manifest_t *m, const char *text, size_t bytes)
{
    if (!m || !text) return -1;
    (void)bytes;
    memset(m, 0, sizeof(*m));
    m->mode = MS_MODE_RICH; m->voices = MS_VOICES; m->music_voices = 12;
    m->sfx_voices = 4; m->brightness = 16; m->backdrop = 0x0841;
    char tmp[640];
    if (key_val(text, "title", tmp, sizeof(tmp)) == 0) snprintf(m->title, sizeof(m->title), "%.32s", tmp);
    if (key_val(text, "author", tmp, sizeof(tmp)) == 0) snprintf(m->author, sizeof(m->author), "%.32s", tmp);
    if (key_val(text, "mode", tmp, sizeof(tmp)) == 0) {
        if (!strcmp(tmp, "text")) m->mode = MS_MODE_TEXT;
        else if (!strcmp(tmp, "rich")) m->mode = MS_MODE_RICH;
        else if (!strcmp(tmp, "affine")) m->mode = MS_MODE_AFFINE;
        else if (!strcmp(tmp, "affine2")) m->mode = MS_MODE_AFFINE2;
        else return -1;
    }
    if (key_val(text, "qfa", tmp, sizeof(tmp)) == 0) m->qfa = (uint8_t)atoi(tmp);
    if (key_val(text, "voices", tmp, sizeof(tmp)) == 0) m->voices = (uint8_t)atoi(tmp);
    if (key_val(text, "music_voices", tmp, sizeof(tmp)) == 0) m->music_voices = (uint8_t)atoi(tmp);
    if (key_val(text, "sfx_voices", tmp, sizeof(tmp)) == 0) m->sfx_voices = (uint8_t)atoi(tmp);
    if (key_val(text, "brightness", tmp, sizeof(tmp)) == 0) m->brightness = (uint8_t)atoi(tmp);
    if (key_val(text, "backdrop", tmp, sizeof(tmp)) == 0) m->backdrop = (uint16_t)strtoul(tmp, NULL, 0);
    if (key_val(text, "music", tmp, sizeof(tmp)) == 0) snprintf(m->boot_song, sizeof(m->boot_song), "%s", tmp);
    if (key_val(text, "aim", tmp, sizeof(tmp)) == 0) snprintf(m->aim, sizeof(m->aim), "%s", tmp);
    if (key_val(text, "radial", tmp, sizeof(tmp)) == 0) snprintf(m->radial, sizeof(m->radial), "%s", tmp);
    if (key_val(text, "font", tmp, sizeof(tmp)) == 0) snprintf(m->font, sizeof(m->font), "%s", tmp);
    if (key_val(text, "parallax", tmp, sizeof(tmp)) == 0 && ms_parallax_parse(tmp, m) != 0) return -1;
    if (key_val(text, "palette_bg", tmp, sizeof(tmp)) == 0) snprintf(m->palette_bg, sizeof(m->palette_bg), "%s", tmp);
    if (key_val(text, "palette_spr", tmp, sizeof(tmp)) == 0) snprintf(m->palette_spr, sizeof(m->palette_spr), "%s", tmp);
    if (key_val(text, "bg_map_w", tmp, sizeof(tmp)) == 0) m->map_w = atoi(tmp);
    if (key_val(text, "bg_map_h", tmp, sizeof(tmp)) == 0) m->map_h = atoi(tmp);
    if (!m->voices || m->voices > MS_VOICES_MAX) return -1;
    if ((unsigned)m->music_voices + m->sfx_voices > m->voices) return -1;
    return 0;
}

void ms_game_music(ms_game_t *g, int slot, int loop)
{
    if (!g || !g->synth) return;
    ms_asset_t a;
    if (slot < 0) { ms_player_stop(g->synth); return; }
    if (ms_cart_find_kind(g->cart, MS_A_MIDI, &a) != 0) return;
    static ms_song_t song;
    if (ms_song_load(&song, a.data, a.size) == 0) ms_player_start(g->synth, &song, loop);
}
void ms_game_sfx(ms_game_t *g, int program, int note)
{
    if (g && g->synth) ms_synth_sfx(g->synth, program, note, 220);
}

/* Mix mono PCM16 narration at half gain onto the synth's stereo output. The
 * PCM asset remains in the read-only cart mapping; no sample-sized copy. */
void ms_game_pcm_mix(ms_game_t *g, int16_t *stereo, int frames)
{
    if (!g || !stereo || frames <= 0 || !g->voice_playing || !g->voice_data) return;
    const uint8_t *pcm = g->voice_data + 12;
    for (int i = 0; i < frames; i++) {
        uint32_t idx = g->voice_phase >> 16;
        if (idx >= g->voice_samples) { g->voice_playing = 0; break; }
        uint32_t next = idx + 1u < g->voice_samples ? idx + 1u : idx;
        int32_t s0 = (int16_t)ms_rd16(pcm + (size_t)idx * 2u);
        int32_t s1 = (int16_t)ms_rd16(pcm + (size_t)next * 2u);
        int32_t sample = s0 + (int32_t)(((int64_t)(s1 - s0) * (g->voice_phase & 0xFFFFu)) >> 16);
        int32_t add = sample / 2;
        for (int ch = 0; ch < 2; ch++) {
            int32_t mixed = (int32_t)stereo[i * 2 + ch] + add;
            if (mixed > 32767) mixed = 32767;
            if (mixed < -32768) mixed = -32768;
            stereo[i * 2 + ch] = (int16_t)mixed;
        }
        g->voice_phase += g->voice_step;
        g->voice_cursor = g->voice_phase >> 16;
    }
    if ((g->voice_phase >> 16) >= g->voice_samples) g->voice_playing = 0;
}

/* cart16 v2 palettes carry no bank field: the bank comes from the
 * manifest (palette_bg / palette_spr asset names) or, failing that, from
 * asset order (first -> background, second -> sprite). */
static void apply_palette(ms_ppu_t *ppu, const ms_asset_t *a, int bank)
{
    const uint8_t *p = (const uint8_t *)a->data;
    const unsigned n = ms_rd16(p);
    if (n > MS_PAL_ENTRIES) return;
    for (unsigned i = 0; i < n; i++) {
        const uint16_t c = ms_rd16(p + 2 + i * 2);
        if (bank) ppu->pal_spr[i] = c; else ppu->pal_bg[i] = c;
    }
}

int ms_game_load(ms_game_t *g, const ms_cart_t *cart, ms_ppu_t *ppu, ms_synth_t *synth)
{
    if (!g || !cart || !ppu || !synth) return -1;
    memset(g, 0, sizeof(*g));
    g->cart = cart; g->ppu = ppu; g->synth = synth;
    /* PLAT-062: the aim model starts at yaw 0 with the defaults; a cart tunes
     * it through the opcodes (or, later, an `aim=` record). */
    ms_aim_defaults(&g->aim_cfg);
    ms_aim_init(&g->aim, 0);
    g->aim_ready = 1;
    ms_asset_t a;
    /* The manifest is parsed ONCE, here. A previous version put the "no
     * manifest" fallback in the else of the palette-declare call, so every cart
     * that declared a palette had its real manifest replaced by a placeholder
     * that names no boot song -- which is why a cart with a 1321-byte theme
     * rendered silence: the music was never started. */
    if (ms_cart_find_kind(cart, MS_A_MANIFEST, &a) == 0) {
        ms_manifest_parse(&g->man, (const char *)a.data, a.size);
        /* PLAT-036: palette cycles and per-plane shifts are cart data, so they
         * are read once here, where the cart's bytes and the game are both in
         * scope. */
        g->n_cyc = (uint8_t)ms_pal_declare((const char *)a.data, g->cyc,
                                          MS_PAL_MAX_CYCLES, g->pal_shift, MS_MAX_BG);
        if (g->n_cyc == 0xFF) g->n_cyc = 0;
    } else {
        ms_manifest_parse(&g->man, "title=Untitled\nmode=rich\nvoices=16\n", 35);
        g->n_cyc = 0;
    }
    /* PLAT-062: the cart's `aim=` record tunes the stepped-encoder ramp. The
     * builder has already refused a bad record; a cart that skipped the builder
     * keeps the defaults rather than failing to load. */
    if (g->man.aim[0]) ms_aim_cfg_parse(&g->aim_cfg, g->man.aim);
    g->aim_base = g->aim_cfg;          /* what the cart asked for, before the player */
    /* PLAT-063: the cart's `radial=` record is the ring's entries. A cart with
     * no record (or, having skipped the builder, a bad one) has no radial. */
    ms_radial_init(&g->rad);
    if (g->man.radial[0] && ms_radial_cfg_parse(&g->rad_cfg, g->man.radial) != 0)
        g->rad_cfg.n = 0;

    ms_ppu_reset(ppu, (ms_mode_t)g->man.mode,
                 g->man.qfa ? MS_QFA_W : MS_SCREEN_W,
                 g->man.qfa ? MS_QFA_H : MS_SCREEN_H);
    ppu->fx.backdrop = g->man.backdrop;
    ppu->fx.brightness = g->man.brightness;
    /* PLAT-085: the text plane is always bound; the PPU skips it until the
     * cart writes its first glyph (ms_text_putc / TXTPUT). */
    ms_text_init(&g->text);
    /* PLAT-086: a cart-supplied font. `font=<asset>` in the manifest names an
     * FNT1 asset in the cart; without one the plane uses the engine font. */
    if (g->man.font[0]) {
        ms_asset_t fa;
        if (ms_cart_find(cart, g->man.font, &fa) == 0 && fa.kind == MS_A_FONT &&
            ms_font_load(&g->font, fa.data, fa.size) == 0) {
            ms_text_set_font(&g->text, &g->font);
            g->has_font = 1;
        }
    }
    ms_text_bind(ppu, &g->text);
    /* PLAT-063 labels: the ring's own text plane, same font, overlay slot. */
    ms_text_init(&g->rad_text);
    if (g->has_font) ms_text_set_font(&g->rad_text, &g->font);
    ms_text_bind_overlay(ppu, &g->rad_text);

    /* palettes: bank assignment by manifest name, else by asset order */
    int have_bg = 0, have_spr = 0;
    for (uint32_t i = 0; i < cart->count; i++) {
        const uint8_t *e = cart->blob + cart->toc_off + (size_t)i * MS_CART_TOC_ENTRY;
        if (ms_rd32(e + 32) != MS_A_PALETTE) continue;
        ms_asset_t pa = { (const char *)e, cart->blob + ms_rd32(e + 36), ms_rd32(e + 40), MS_A_PALETTE, 0 };
        if (g->man.palette_bg[0] && !strcmp(pa.name, g->man.palette_bg)) { apply_palette(ppu, &pa, 0); have_bg = 1; }
        else if (g->man.palette_spr[0] && !strcmp(pa.name, g->man.palette_spr)) { apply_palette(ppu, &pa, 1); have_spr = 1; }
        else if (!have_bg) { apply_palette(ppu, &pa, 0); have_bg = 1; }
        else if (!have_spr) { apply_palette(ppu, &pa, 1); have_spr = 1; }
    }
    /* sprite sheets */
    for (uint32_t i = 0; i < cart->count && g->sheet_count < MS_MAX_SHEETS; i++) {
        const uint8_t *e = cart->blob + cart->toc_off + (size_t)i * MS_CART_TOC_ENTRY;
        if (ms_rd32(e + 32) != MS_A_SPRITES) continue;
        ms_sheet_t sh;
        if (ms_sheet_parse(&sh, cart->blob + ms_rd32(e + 36), ms_rd32(e + 40)) == 0) {
            g->sheets[g->sheet_count] = sh;
            if (!g->sheet_count) {
                ppu->spr_tiles = sh.tiles;
                /* A dedicated palette_spr asset wins over the sheet palette. */
                if (!have_spr)
                    for (unsigned k = 0; k < sh.n_pal && k < MS_PAL_ENTRIES; k++) ppu->pal_spr[k] = sh.pal[k];
            }
            g->sheet_count++;
        }
    }
    /* background: first tiles + map */
    ms_asset_t tiles, map;
    if (ms_cart_find_kind(cart, MS_A_BG_TILES, &tiles) == 0) {
        const uint8_t *td = (const uint8_t *)tiles.data;
        ppu->bg[0].tiles = td + 3;
        ppu->bg[0].bpp = td[0];
        ppu->bg[0].enabled = 1;
        ppu->bg[0].priority = 2;
        if (ms_cart_find_kind(cart, MS_A_BG_MAP, &map) == 0) {
            const uint8_t *md = (const uint8_t *)map.data;
            const unsigned entries = ms_rd16(md);
            ppu->bg[0].map = (const uint16_t *)(const void *)(md + 2);
            int mw = 0, mh = 0;
            const int hint_w = g->man.map_w, hint_h = g->man.map_h;
            if (hint_w > 0 && hint_h > 0 && (unsigned)hint_w * (unsigned)hint_h == entries &&
                !(hint_w & (hint_w - 1)) && !(hint_h & (hint_h - 1))) {
                mw = hint_w; mh = hint_h;
            } else {
                ms_map_dims(entries, &mw, &mh);   /* no hint: landscape split */
            }
            ppu->bg[0].map_w = (uint8_t)mw;
            ppu->bg[0].map_h = (uint8_t)mh;
        }
    }
    /* PLAT-028: an optional far layer behind the playfield (`back=` in the
     * project): bg[1], drawn before bg[0] and scrolled by its own rate. */
    {
        ms_asset_t bt, bm;
        if (ms_cart_find(cart, "back_tiles", &bt) == 0 &&
            ms_cart_find(cart, "back_map", &bm) == 0) {
            const uint8_t *td = (const uint8_t *)bt.data;
            const uint8_t *md = (const uint8_t *)bm.data;
            ppu->bg[1].tiles = td + 3;
            ppu->bg[1].bpp = td[0];
            ppu->bg[1].map = (const uint16_t *)(const void *)(md + 2);
            int mw = 0, mh = 0;
            ms_map_dims(ms_rd16(md), &mw, &mh);
            ppu->bg[1].map_w = (uint8_t)mw;
            ppu->bg[1].map_h = (uint8_t)mh;
            ppu->bg[1].enabled = 1;
            ppu->bg[1].priority = 3;
        }
    }
    g->title_bg = ppu->bg[0];
    memcpy(g->title_palette, ppu->pal_bg, sizeof(g->title_palette));
    {
        ms_asset_t ft, fm, fp;
        if (ms_cart_find(cart, "level2_tiles", &ft) == 0 &&
            ms_cart_find(cart, "level2_map", &fm) == 0) {
            const uint8_t *td = (const uint8_t *)ft.data;
            const uint8_t *md = (const uint8_t *)fm.data;
            unsigned entries = ms_rd16(md); int mw = 0, mh = 0;
            ms_map_dims(entries, &mw, &mh);
            g->flight_bg.tiles = td + 3; g->flight_bg.bpp = td[0];
            g->flight_bg.map = (const uint16_t *)(const void *)(md + 2);
            g->flight_bg.map_w = (uint8_t)mw; g->flight_bg.map_h = (uint8_t)mh;
            g->flight_bg.enabled = 1; g->flight_bg.priority = 2;
            if (ms_cart_find(cart, "level2_pal", &fp) == 0) apply_palette(ppu, &fp, 0);
            memcpy(g->flight_palette, ppu->pal_bg, sizeof(g->flight_palette));
            game_select_scene(g, 0);
        } else {
            g->flight_bg = g->title_bg;
            memcpy(g->flight_palette, g->title_palette, sizeof(g->flight_palette));
        }
    }
    ms_asset_t anim;
    if (ms_cart_find_kind(cart, MS_A_ANIM, &anim) == 0) {
        g->anim_count = ms_rd16((const uint8_t *)anim.data);
        g->anims = (const ms_anim_t *)(const void *)((const uint8_t *)anim.data + 2);
    }
    {
        ms_asset_t ea;
        if (ms_cart_find_kind(cart, MS_A_EVENTS, &ea) == 0 && ms_check_events(ea.data, ea.size)) {
            g->ev_count = ((const uint8_t *)ea.data)[0];
            g->evs = (const ms_anim_event_t *)(const void *)((const uint8_t *)ea.data + 1);
        }
    }
    if (ms_cart_find_kind(cart, MS_A_BANK, &a) == 0) ms_synth_set_bank(synth, a.data, a.size);
    if (ms_cart_find_kind(cart, MS_A_PCM, &a) == 0 && ms_check_pcm(a.data, a.size)) {
        g->voice_data = (const uint8_t *)a.data;
        g->voice_samples = ms_rd32(g->voice_data + 8);
        const uint32_t rate = ms_rd32(g->voice_data + 4);
        g->voice_step = (uint32_t)(((uint64_t)rate << 16) / (uint32_t)synth->rate);
    }
    g->game_stage = MS_GAME_TITLE;
    /* A cart that carries a room is a platformer: presence of the asset is the
     * declaration, so there is no manifest flag to drift out of sync. */
    {
        ms_asset_t ra;
        if (ms_cart_find(cart, "room", &ra) == 0) {
            int sx = 0, sy = 0;
            if (ms_room_unpack(&g->plat.room, ra.data, ra.size, &sx, &sy) == 0) {
                ms_room_t rm = g->plat.room;
                ms_plat_spawn(&g->plat, &rm, sx, sy);
                ms_plat_set_tracks(&g->plat, g->anims, g->anim_count);
                ms_plat_set_events(&g->plat, g->evs, g->ev_count);
                g->has_plat = 1;
                g->game_stage = MS_GAME_PLAY;
            }
        }
    }
    if (ms_cart_find(cart, "opening", &a) == 0) {
        if (!play_clip(g, "opening", MS_GAME_OPENING)) {
            snprintf(g->error, sizeof(g->error), "invalid opening MVID");
            return -2;
        }
    }
    if (ms_cart_find_kind(cart, MS_A_PROGRAM, &a) == 0) {
        if (ms_program_parse(&g->prog, a.data, a.size) != 0) {
            snprintf(g->error, sizeof(g->error), "invalid program");
            return -2;
        }
        ms_vm_init(&g->vm, &g->prog, g);
    } else {
        snprintf(g->error, sizeof(g->error), "cart has no program asset");
        return -3;
    }
    if (g->man.boot_song[0]) ms_game_music(g, 0, 1);
    return 0;
}

/* PLAT-031: hand the cart its save memory. The store belongs to the caller —
 * each device home is a different store — and the game only borrows it. */
void ms_game_bind_save(ms_game_t *g, ms_save_store_t *store)
{
    if (!g) return;
    g->save = store;
    g->save_dirty = 0;
}

void ms_game_free(ms_game_t *g)
{
    if (!g) return;
    ms_player_stop(g->synth);
    g->voice_playing = 0;
    stop_video(g);
}

/* One sprite out of a sheet: the actor layer only ever needs this. */
static void plat_sprite(ms_game_t *g, unsigned sheet, unsigned fi, int x, int y, int flip)
{
    ms_ppu_t *ppu = g->ppu;
    if (!g->sheet_count || ppu->oam_count >= MS_MAX_SPRITES) return;
    if (sheet >= g->sheet_count) sheet = 0;
    ms_sheet_t *sh = &g->sheets[sheet];
    if (fi >= sh->n_frames) fi = 0;
    ms_frame_t frs;
    ms_sheet_frame(sh, fi, &frs);
    ms_oam_t *o = &ppu->oam[ppu->oam_count++];
    memset(o, 0, sizeof(*o));
    o->x = (int16_t)x;
    o->y = (int16_t)y;
    o->w = (uint8_t)(frs.wt * 8);
    o->h = (uint8_t)(frs.ht * 8);
    o->bpp = sh->bpp;
    o->priority = 0;
    o->flags = (uint8_t)(frs.flags | (flip ? MS_OAM_FLIP_H : 0));
    o->affine = 0xFF;
    o->tiles = sh->tiles + (size_t)frs.tile_base * (sh->bpp == 8 ? 64u : 32u);
}

/* Frames in the Unbalanced sheet (art/make_sprites.py):
 *   0 idle  1 walk A  2 walk B  3 air
 *   4 husk  5 husk step  6 telegraph  7 strike  8 exposed  9 dead
 *
 * These indices are the fallback for a cart with no animation table. UB-002
 * puts the real answer in the cart (MS_A_ANIM), keyed by MS_ACT_* order.
 *
 * The husk's telegraph is a strobe between frame 6 and frame 4 - same
 * silhouette, palette flared to amber. Thirty frames of that is 5 flashes at
 * 320x240, which is the difference between "I saw it" and "that was unfair". */
/* UB-002 / FR-2: resolve a track. The record a state wants is `base + key`,
 * and the frame inside it comes from the runtime's own clock - so an artist adds
 * a walk cycle by adding a record, with no C change and no per-frame VM writes.
 * `fallback` is the frame index to use when a cart carries no table at all. */
static unsigned plat_track(const ms_game_t *g, uint8_t base, unsigned key,
                           uint8_t t, unsigned fallback)
{
    if (base == 0xFF) return fallback;
    const unsigned id = (unsigned)base + key;
    if (id >= g->anim_count) return fallback;
    const ms_anim_t *an = &g->anims[id];
    if (!an->count) return fallback;
    return ms_anim_frame(an, t);
}

static void plat_draw(ms_game_t *g)
{
    const ms_plat_player_t *pp = &g->plat.p;
    unsigned fi = 0;
    if (!pp->on_ground) fi = 3;
    else if (pp->vx) fi = 1u + (unsigned)((g->frame / 6) & 1);
    fi = plat_track(g, g->plat.player_anim, pp->anim_key, pp->anim_t, fi);
    /* Three frames on, three off while invulnerable: the standard way to say
     * "that one landed" without a HUD. */
    if (!pp->invuln || ((g->frame / 3) & 1))
        plat_sprite(g, g->plat.player_sheet, fi,
                    (int)(pp->x >> 16) - 8, (int)(pp->y >> 16) - 16, !pp->face);

    for (uint8_t i = 0; i < g->plat.n_act; i++) {
        const ms_actor_t *a = &g->plat.act[i];
        if (!a->alive) continue;
        unsigned af = 4;
        switch (a->state) {
        case MS_ACT_WALK:    af = 4u + (unsigned)((g->frame / 10) & 1); break;
        case MS_ACT_WINDUP:  af = ((a->t / 3) & 1) ? 6u : 4u;           break;
        case MS_ACT_STRIKE:  af = 7;                                    break;
        case MS_ACT_RECOVER: af = 8;                                    break;
        case MS_ACT_DEAD:    af = 9;                                    break;
        default: break;
        }
        af = plat_track(g, a->anim_base, a->state, a->anim_t, af);
        plat_sprite(g, a->sheet, af, (int)(a->x >> 16) - 8, (int)(a->y >> 16) - 16, !a->face);
    }
}

void ms_game_update(ms_game_t *g, const ms_input_t *in)
{
    if (!g) return;
    g->frame++;
    ms_vm_update(&g->vm, in);
    int just_ended_video = 0;
    if (ms_video_playing(&g->video)) {
        const uint16_t skip = MS_BTN_A | MS_BTN_START;
        if (in && (in->pressed & skip)) { stop_video(g); just_ended_video = 1; }
        else if (!ms_video_advance(&g->video)) { stop_video(g); just_ended_video = 1; }
        if (!ms_video_playing(&g->video)) {
            g->game_stage = MS_GAME_TITLE;
            g->title_idle_frames = 0;
            game_select_scene(g, 0);
        }
    }
    if (g->game_stage == MS_GAME_TITLE && !just_ended_video) {
        if (in && (in->pressed & (MS_BTN_START | MS_BTN_A))) {
            game_start_play(g, 0);
        } else if (in && (in->held || in->pressed)) {
            g->title_idle_frames = 0;
        } else if (g->title_idle_frames < 600) {
            g->title_idle_frames++;
            if (g->title_idle_frames >= 600) game_start_play(g, 1);
        }
    }
    /* PLAT-036, once: a plane's palette shift is static data the cart declared,
     * and the PPU only exists after init, so it is applied on the first frame. */
    if (!g->pal_ready && g->ppu) {
        for (int i = 0; i < MS_MAX_BG; i++) g->ppu->bg[i].pal_slot = g->pal_shift[i];
        g->pal_ready = 1;
    }

    const int run_combat = g->game_stage == MS_GAME_ATTRACT || g->game_stage == MS_GAME_PLAY;
    ms_ppu_t *ppu = g->ppu;
    ppu->oam_count = 0;
    /* PLAT-063: while the ring is up its entries own the top of the OAM table:
     * the cart's own sprites are capped below them so the widget is never clipped. */
    const uint16_t oam_cap = (g->rad.open && g->rad_cfg.n && g->rad_cfg.n <= MS_RADIAL_MAX)
                           ? (uint16_t)(MS_MAX_SPRITES - g->rad_cfg.n) : (uint16_t)MS_MAX_SPRITES;
    for (int i = 0; i < (int)g->vm.count && !g->has_plat && ppu->oam_count < oam_cap; i++) {
        ms_vm_entity_t *en = &g->vm.ents[i];
        if (!en->alive) continue;
        ms_entity_t *e = &en->e;
        if (e->sheet >= g->sheet_count) continue;
        ms_sheet_t *sh = &g->sheets[e->sheet];
        uint16_t frame = 0;
        if (e->anim < g->anim_count && g->anims[e->anim].count) {
            const ms_anim_t *an = &g->anims[e->anim];
            frame = (uint16_t)ms_anim_frame(an, g->frame - e->spawn_frame);
        } else {
            frame = e->frame;
        }
        if (frame >= sh->n_frames) frame = 0;
        ms_frame_t frstore;
        ms_sheet_frame(sh, frame, &frstore);
        const ms_frame_t *fr = &frstore;
        ms_oam_t *o = &ppu->oam[ppu->oam_count++];
        memset(o, 0, sizeof(*o));
        o->x = (int16_t)((e->x >> 16) - fr->px);
        o->y = (int16_t)((e->y >> 16) - fr->py);
        o->w = (uint8_t)(fr->wt * 8);
        o->h = (uint8_t)(fr->ht * 8);
        o->bpp = sh->bpp;
        o->pal_slot = 0;
        o->priority = e->priority;
        o->flags = (uint8_t)(e->flags | fr->flags);
        o->affine = 0xFF;
        o->tiles = sh->tiles + (size_t)fr->tile_base * (sh->bpp == 8 ? 64u : 32u);
    }
    if (g->has_plat) {
        ms_plat_update(&g->plat, in);
        const uint16_t ev = g->plat.events;
        if (ev & MS_PEV_JUMP)     ms_game_sfx(g, 81, 67);
        if (ev & MS_PEV_DJUMP)    ms_game_sfx(g, 81, 74);
        if (ev & MS_PEV_WALLJUMP) ms_game_sfx(g, 81, 70);
        if (ev & MS_PEV_DASH)     ms_game_sfx(g, 81, 60);
        if (ev & MS_PEV_LAND)     ms_game_sfx(g, 81, 48);
        if (ev & MS_PEV_SHOOT)    ms_game_sfx(g, 81, 79);
        if (ev & MS_PEV_SPIN)     ms_game_sfx(g, 81, 84);
        if (ev & MS_PEV_HURT)     ms_game_sfx(g, 81, 36);
        plat_draw(g);
        ppu->bg[0].scroll_x = g->plat.cam_x;
        ppu->bg[0].scroll_y = g->plat.cam_y;
    }
    if (run_combat && !g->has_plat) game_combat(g, in, g->game_stage == MS_GAME_ATTRACT);
    /* PLAT-063: the radial ring goes in last, above the cart's own sprites. */
    if (g->rad.open && g->rad_cfg.n && g->rad_cfg.sheet < g->sheet_count)
        ms_radial_draw(ppu, &g->rad, &g->rad_cfg, &g->sheets[g->rad_cfg.sheet]);
    /* PLAT-063 labels: the ring's own text plane is rebuilt while the ring is
     * up (ms_radial_labels clears it first) and cleared the frame it closes;
     * the cart's plane is never touched. */
    if (g->rad.open && g->rad_cfg.n && g->rad_cfg.n_labels)
        ms_radial_labels(&g->rad_text, &g->rad, &g->rad_cfg,
                         g->rad_cfg.sheet < g->sheet_count ? &g->sheets[g->rad_cfg.sheet] : NULL,
                         (int)ppu->width, (int)ppu->height);
    else if (g->rad_text.enabled)
        ms_text_clear(&g->rad_text);
    ms_text_sync_overlay(ppu, &g->rad_text);
    /* Last, so a cart's own palette write this frame is what rotates next frame. */
    ms_text_tick(&g->text);                 /* PLAT-086: the wave phase advances once a frame */
    ms_text_sync(ppu, &g->text);            /* PLAT-085: plane state to the PPU */
    if (g->n_cyc && g->ppu) ms_pal_tick(g->ppu, g->cyc, g->n_cyc);
    ms_player_t *pl = &g->synth->player;
    (void)pl;
}

void ms_game_render(ms_game_t *g) { (void)g; }


/* PLAT-037: tracked voices are cart state, not engine state, so they are reached
 * the same way an sfx is — through the game's synth. Nothing here holds a rule. */
int ms_game_track_open(ms_game_t *g, int program, uint32_t mhz, int vel)
{
    if (!g) return -1;
    return ms_synth_track_open(g->synth, program, mhz, vel);
}

void ms_game_track_set(ms_game_t *g, int h, uint32_t mhz, int vel)
{
    if (!g) return;
    ms_synth_track_pitch(g->synth, h, mhz);
    ms_synth_track_level(g->synth, h, vel);
}

void ms_game_track_glide(ms_game_t *g, int h, int ms)
{
    if (!g) return;
    ms_synth_track_glide(g->synth, h, ms);
}

void ms_game_track_close(ms_game_t *g, int h)
{
    if (!g) return;
    ms_synth_track_close(g->synth, h);
}

void ms_game_bind_prefs(ms_game_t *g, const ms_prefs_t *prefs)
{
    if (!g) return;
    g->aim_cfg = g->aim_base;            /* always start from the cart's own tuning */
    if (prefs) ms_aim_apply_prefs(&g->aim_cfg, prefs);
}
