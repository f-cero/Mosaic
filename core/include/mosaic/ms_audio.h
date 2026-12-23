/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_audio.h: pure-synthesis MIDI audio. SMF stays PCM-free; no floats.
 * 16 voices, GM-lite wavetable generated deterministically at init, plus
 * optional .sbn banks and Standard MIDI File sequencing. */
#ifndef MOSAIC_MS_AUDIO_H
#define MOSAIC_MS_AUDIO_H
#include "mosaic/ms_limits.h"
#include "mosaic/ms_types.h"

#define MS_INST_COUNT 128u
#define MS_DRUM_COUNT 48u
/* PLAT-037: tracked voices. A tracked voice is one the cart owns by handle and
 * retunes continuously; `ms_synth_sfx` is a one-shot, and retriggering it to
 * change pitch restarts the attack, which is exactly the click an engine must
 * not have. Four is enough for an engine (fundamental + harmonic + intake) plus
 * an ambience pad; more is a mix the cart should be making with a song. */
#define MS_TRACK_MAX 4
#define MS_TRACK_LVL_STEP 32   /* Q8 velocity per sample: 0..127 in ~85 ms */

typedef struct {
    uint8_t wave;       /* 0 sine 1 square 2 saw 3 tri 4 pulse 5 noise  */
    uint8_t attack;     /* 0..15  */
    uint8_t decay;      /* 0..15  */
    uint8_t sustain;    /* 0..15  */
    uint8_t release;    /* 0..15  */
    uint8_t pulse;      /* duty 1..15 for wave 4                        */
    uint8_t vib_depth;  /* 0..15  */
    uint8_t vib_rate;   /* 0..15  */
    int8_t  tune;       /* semitone offset                              */
    uint8_t vol;        /* 0..127 */
} ms_instrument_t;

typedef struct {
    uint32_t magic, version;
    uint16_t count, drum_count;
    uint32_t rate;
    const ms_instrument_t *inst;
} ms_bank_t;

typedef struct {
    const uint8_t *data; size_t size;
    uint32_t tempo_us; uint32_t ticks_per_qn; uint16_t format, tracks;
    const uint8_t *track[16]; uint32_t track_len[16];
} ms_song_t;

typedef struct {
    uint8_t  active;
    uint8_t  channel;
    uint8_t  note;
    uint8_t  program;
    uint8_t  velocity;
    uint8_t  pool;       /* 0 music, 1 sfx                          */
    uint8_t  env;        /* 0 off 1 attack 2 decay 3 sustain 4 rel   */
    uint8_t  level;      /* 0..127                                  */
    uint8_t  pan;
    uint8_t  noise;
    int16_t  env_pos;
    uint32_t phase;      /* 16.16 phase, 256-entry table            */
    uint32_t inc;
    uint32_t age;
    uint32_t ttl;        /* sfx: samples until release              */
    uint32_t lfsr;
    uint8_t  track;      /* PLAT-037: 0 = free voice, else handle+1 */
} ms_voice_t;

/* PLAT-037: one tracked voice's own state. `cur`/`target` are phase increments
 * in the same units as `ms_voice_t.inc`, so pitch is a number the oscillator
 * already understands; `slew` is how far it may move per sample, which is what
 * makes a change of pitch a glide instead of a jump. */
typedef struct {
    uint8_t  used;
    int8_t   voice;          /* index into ms_synth_t.v, -1 when unassigned   */
    uint8_t  program;
    uint8_t  reserved;
    int32_t  cur, target;    /* phase increment                              */
    int32_t  slew;           /* inc per sample; 0 = jump straight to target   */
    int32_t  lvl, lvl_target;/* Q8 velocity, so a level change can be ramped  */
    uint16_t glide_ms;       /* time to double the pitch, 0 = immediate       */
    uint16_t reserved2;
} ms_track_t;

/* Eight tracks, because a 15 KB cart can afford eight cursors (24 bytes each)
 * and a hand-written MIDI file routinely uses five: one tempo/marker track and
 * one per part. Four was a guess that a real theme broke. */
#define MS_SONG_TRACKS 8

/* One track's cursor: the next event, and the absolute tick it falls on. The
 * song stays in ROM; nothing is copied and nothing is allocated. */
typedef struct {
    const uint8_t *p, *end;
    uint32_t tick;       /* absolute tick of the pending event             */
    uint32_t usq;        /* tempo carried by a pending meta event, 0 = none */
    uint8_t  status;     /* running status, cleared by a meta or sysex     */
    uint8_t  done, valid, type, a, b;
} ms_trk_cur_t;

typedef struct {
    const ms_song_t *song;
    uint8_t  playing, loop, done, ntracks;
    uint32_t rate, ppqn, usq;   /* usq = microseconds per quarter note      */
    int64_t  acc_q16;           /* song position in frames, Q16             */
    uint32_t last_tick;         /* tick acc_q16 has been advanced to        */
    uint32_t now;               /* frames rendered since the song started   */
    uint8_t  pend_valid, pend_type, pend_a, pend_b;
    uint32_t pend_frame;
    ms_trk_cur_t tr[MS_SONG_TRACKS];
} ms_player_t;

typedef struct {
    int      rate;
    uint8_t  voices;
    uint8_t  music_voices, sfx_voices;
    ms_bank_t bank;
    ms_instrument_t gm[MS_INST_COUNT];
    ms_instrument_t drums[MS_DRUM_COUNT];
    ms_voice_t v[MS_VOICES_MAX];
    uint32_t age;
    uint8_t  vol_master;   /* 0..127 */
    uint8_t  wave_phase[256][2]; /* not used; kept for ABI padding      */
    ms_player_t player;
    uint8_t  prog[MS_MIDI_CH];     /* the channel's current program, set by a
                                    * program change whether or not a voice is
                                    * sounding: a cart sends PC at tick 0 */
    /* Per-frame work counters (PLAT-004): voices that were live when the block
     * started, and sequencer ticks. Deterministic, like the PPU's. */
    uint32_t stat_voices, stat_voice_frames, stat_ticks;
    ms_track_t tr[MS_TRACK_MAX];   /* PLAT-037 */
} ms_synth_t;

int  ms_synth_init(ms_synth_t *s, int rate, int voices, int music_voices, int sfx_voices);
void ms_synth_reset(ms_synth_t *s);
int  ms_synth_set_bank(ms_synth_t *s, const void *blob, size_t bytes); /* .sbn  */
void ms_synth_note_on(ms_synth_t *s, int ch, int note, int vel);
void ms_synth_note_off(ms_synth_t *s, int ch, int note);
void ms_synth_program(ms_synth_t *s, int ch, int program);
void ms_synth_cc(ms_synth_t *s, int ch, int cc, int value);
void ms_synth_all_off(ms_synth_t *s);
int  ms_synth_sfx(ms_synth_t *s, int program, int note, int vel_ms);

/* PLAT-037 — tracked voices, for things that are *on* rather than *struck*:
 * an engine, a wind bed, a reactor hum. All frequencies are milli-Hz so a slow
 * idle can be a fraction of a hertz and nothing has to be a note number.
 *
 * open returns a handle 0..MS_TRACK_MAX-1, or -1 when all four are taken. The
 * voice is sustained (ttl = hold) and lives in the sfx pool, so it is stolen
 * only after every untracked voice has been. `mhz` of 0 is clamped, not fatal:
 * a cart computing an idle speed from a stopped engine still plays.
 *
 * set_pitch/set_level are the per-frame calls. Pitch moves along an exponential
 * glide, so an engine that doubles its speed takes `glide_ms` to sound an octave
 * up, which is what an engine does; level ramps at MS_TRACK_LVL_STEP per sample
 * so a load change is a swell and not a step. close releases the voice from
 * wherever it is — never a cut, because a cut is a click. */
int  ms_synth_track_open(ms_synth_t *s, int program, uint32_t mhz, int vel);
int  ms_synth_track_pitch(ms_synth_t *s, int h, uint32_t mhz);
int  ms_synth_track_level(ms_synth_t *s, int h, int vel);
int  ms_synth_track_glide(ms_synth_t *s, int h, int ms);
void ms_synth_track_close(ms_synth_t *s, int h);

/* Note number to milli-Hz, 69 = A4 = 440 000. Handed out so a cart can put a
 * pad on a chord without re-deriving equal temperament in bytecode. */
uint32_t ms_note_mhz(int note);

int  ms_song_load(ms_song_t *song, const void *data, size_t bytes);
void ms_player_start(ms_synth_t *s, const ms_song_t *song, int loop);
void ms_player_stop(ms_synth_t *s);
/* Render `frames` stereo sample pairs into `out` (interleaved L,R int16). */
void ms_synth_render(ms_synth_t *s, int16_t *out, int frames);

/* .sbn bank writer (host tool) */
size_t ms_bank_write(const ms_instrument_t *inst, int count, const ms_instrument_t *drums,
                     int drum_count, int rate, void *out, size_t cap);

#endif
