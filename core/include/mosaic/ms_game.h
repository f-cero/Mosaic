/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_game.h: load a cart, bind its assets to the PPU/synth and
 * run the frame contract. This is the object the editor exports. */
#ifndef MOSAIC_MS_GAME_H
#define MOSAIC_MS_GAME_H
#include "mosaic/ms_cart.h"
#include "mosaic/ms_render.h"
#include "mosaic/ms_pal.h"
#include "mosaic/ms_audio.h"
#include "mosaic/ms_vm.h"
#include "mosaic/ms_video.h"
#include "mosaic/ms_plat.h"
#include "mosaic/ms_save.h"
#include "mosaic/ms_aim.h"
#include "mosaic/ms_radial.h"
#include "mosaic/ms_text.h"

typedef struct {
    char title[33], author[33], boot_song[32], start_map[32];
    char palette_bg[32], palette_spr[32];
    char aim[128];                   /* PLAT-062: the `aim=` tuning record, raw */
    char radial[512];                /* PLAT-063: the `radial=` record, raw (incl. labels=) */
    char font[33];                   /* PLAT-086: the cart font's asset name     */
    uint16_t par_x[MS_MAX_BG], par_y[MS_MAX_BG];  /* PLAT-028: parallax= per layer, 8.8 */
    uint8_t  n_par;
    int  map_w, map_h;
    uint8_t mode, qfa, voices, music_voices, sfx_voices, brightness;
    uint16_t backdrop;
} ms_manifest_t;

/* PLAT-028: parse a `parallax=1.0,0.5` record into m->par_x/par_y (8.8 fixed,
 * one rate per BG layer, `fx` or `fx:fy`, 0..4.0, at most MS_MAX_BG items).
 * Returns 0 on success, -1 on anything else. */
int ms_parallax_parse(const char *s, ms_manifest_t *m);

/* ms_anim_t and ms_anim_frame moved to ms_types.h: the platformer runtime needs
 * them, and ms_plat.h cannot include this header (this one includes ms_plat.h). */

typedef struct {
    uint16_t tile_base; uint8_t wt, ht; int8_t px, py; uint8_t flags, res;
} ms_frame_t;

typedef struct {
    const uint8_t *tiles; uint16_t n_tiles, n_frames, n_pal;
    uint8_t bpp, spr1;                 /* spr1: deprecated 6-byte frames */
    const uint16_t *pal;
    const uint8_t  *frames_raw;        /* 8 B (SPR2) or 6 B (SPR1) each */
} ms_sheet_t;

/* Decode frame `idx` into the revision-independent form. */
void ms_sheet_frame(const ms_sheet_t *s, unsigned idx, ms_frame_t *out);

#define MS_GAME_MAX_SHOTS 6u
#define MS_GAME_MAX_ENEMIES 4u

typedef struct { int16_t x, y; uint8_t active, pad; } ms_game_shot_t;
typedef struct { int16_t x; uint16_t depth; uint8_t active, lane; } ms_game_enemy_t;

typedef struct ms_game {
    const ms_cart_t *cart;
    ms_ppu_t *ppu;
    ms_synth_t *synth;
    ms_manifest_t man;
    ms_program_t prog;
    ms_vm_t vm;
    /* PCM1 narration is flash-resident; mixing reads directly from cart bytes. */
    const uint8_t *voice_data;
    uint32_t voice_samples, voice_cursor, voice_phase, voice_step;
    uint8_t voice_playing;
    /* One MVID decoder is reused for boot and attract-mode clips, keeping the
     * CYD RAM cost bounded regardless of how many clips a cart contains. */
    ms_video_t video;
    uint16_t video_saved_palette[MS_PAL_ENTRIES];
    uint16_t title_palette[MS_PAL_ENTRIES], flight_palette[MS_PAL_ENTRIES];
    ms_bg_t title_bg, flight_bg;
    uint8_t video_saved_brightness;
    uint8_t video_palette_saved, video_stage;
    uint16_t title_idle_frames;
    uint32_t combat_frame;
    int16_t player_x, player_y;
    uint8_t gameplay_mode, game_stage, roll_frames, fire_cooldown;
    ms_game_shot_t shots[MS_GAME_MAX_SHOTS];
    ms_game_enemy_t enemies[MS_GAME_MAX_ENEMIES];
    uint16_t score, shots_fired, hits;
    ms_sheet_t sheets[MS_MAX_SHEETS];
    uint8_t sheet_count;
    const ms_anim_t *anims; uint16_t anim_count;
    const ms_anim_event_t *evs; uint8_t ev_count;
    const uint8_t *anim_blob;
    ms_plat_t plat;          /* platformer runtimes live here (UB-001)   */
    uint8_t has_plat;
    /* PLAT-036: declared by the cart, applied once the PPU exists. */
    ms_pal_cycle_t cyc[MS_PAL_MAX_CYCLES];
    uint8_t  n_cyc;
    uint8_t  pal_shift[MS_MAX_BG];
    uint8_t  pal_ready;       /* shifts applied; cycles ticking               */
    int song_slot;
    uint32_t frame;
    char error[96];
    /* PLAT-031: the save store the host handed in (ms_game_bind_save). It is
     * borrowed, never owned: the host opens the image and decides when it is
     * persisted; the VM's SAVEWR/SAVELD opcodes only read and write records in
     * it. NULL is "this console has no save memory", which a cart sees as
     * MS_SAVE_E_NOSTORE — a fact about the device, not an error. */
    ms_save_store_t *save;
    uint8_t  save_dirty;      /* a VM write landed; the host must persist it */
    /* PLAT-062: the shooter's aim model (ms_aim). Always live; a cart that
     * never issues AIMSTP pays nothing. aim.ads is the cart's ADS switch. */
    ms_aim_t aim;
    ms_aim_cfg_t aim_cfg;
    ms_aim_cfg_t aim_base;   /* PLAT-024: the cart's own tuning, before the player's prefs */
    uint8_t aim_ready;
    /* PLAT-063: the encoder radial (ms_radial). The cart declares its entries
     * in the manifest's `radial=` record; the engine draws the ring. */
    ms_radial_t rad;
    ms_radial_cfg_t rad_cfg;
    /* PLAT-085: the bitmap text plane (ms_text). Bound to the PPU at load; the
     * TXT* opcodes write it and ms_game_update syncs it to the PPU. */
    ms_text_t text;
    ms_font_t font;                 /* PLAT-086: the cart's FNT1 font, if any */
    uint8_t   has_font;
    /* PLAT-063 labels: the ring's own text plane (ppu->text_top), same font.
     * Rebuilt from the record each frame the ring is up; the cart's plane is
     * never touched. */
    ms_text_t rad_text;
} ms_game_t;

int  ms_manifest_parse(ms_manifest_t *m, const char *text, size_t bytes);
int  ms_game_load(ms_game_t *g, const ms_cart_t *cart, ms_ppu_t *ppu, ms_synth_t *synth);
void ms_game_update(ms_game_t *g, const ms_input_t *in);
void ms_game_render(ms_game_t *g);
void ms_game_free(ms_game_t *g);
/* PLAT-031: attach the cart's save memory. Call after ms_game_load (which
 * clears the struct). NULL detaches. */
void ms_game_bind_save(ms_game_t *g, ms_save_store_t *store);
/* PLAT-024/062: fold the player's feel settings into the aim model. Call after
 * ms_game_load; NULL returns the cart's own tuning. Binding twice does not
 * compound — the cart's tuning is kept in aim_base. */
void ms_game_bind_prefs(ms_game_t *g, const ms_prefs_t *prefs);
/* PLAT-063: draw the open radial's ring into the PPU's OAM (the reserved top
 * band). ms_game_update calls this; tools/radial_demo.c calls it directly. */
void ms_radial_draw(ms_ppu_t *ppu, const ms_radial_t *r, const ms_radial_cfg_t *c, const ms_sheet_t *sh);
/* PLAT-063 labels: write the open ring's labels into a text plane (cleared
 * first): one per entry that has one, 8 px in the plane's font, centred under
 * the entry's icon, clamped to the screen so it never wraps; normal labels in
 * slot lslot, the lit entry's in slot lslot+1 (drawn last, on top). `sh` may
 * be NULL (icon taken as 16 px). Returns the number of labels written. */
int  ms_radial_labels(ms_text_t *t, const ms_radial_t *r, const ms_radial_cfg_t *c,
                      const ms_sheet_t *sh, int sw, int sh_h);
void ms_game_sfx(ms_game_t *g, int program, int note);
/* PLAT-037: tracked voices (engine, ambience). milli-Hz in, handle out. */
int  ms_game_track_open(ms_game_t *g, int program, uint32_t mhz, int vel);
void ms_game_track_set(ms_game_t *g, int h, uint32_t mhz, int vel);
void ms_game_track_glide(ms_game_t *g, int h, int ms);
void ms_game_track_close(ms_game_t *g, int h);
void ms_game_pcm_mix(ms_game_t *g, int16_t *stereo, int frames);
void ms_game_music(ms_game_t *g, int slot, int loop);
const char *ms_game_error(const ms_game_t *g);

/* Sprite sheet decode, shared with tools. */
int ms_sheet_parse(ms_sheet_t *s, const void *data, size_t bytes);

#endif
