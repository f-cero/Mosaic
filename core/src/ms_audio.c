/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_audio.c: wavetable MIDI synth + SMF sequencer. No PCM. */
#include "mosaic/ms_audio.h"
#include <string.h>

#define VOICE_HOLD 0xFFFFFFFFu

static uint8_t s_wave[6][256];
static int s_wave_init;

static void build_waves(void)
{
    for (int i = 0; i < 256; i++) {
        int s = (int)(ms_sin((ms_fix)((int64_t)i * MS_FIX_ONE / 256))); /* Q15 */
        s_wave[0][i] = (uint8_t)(128 + (s >> 8));                 /* sine  */
        s_wave[1][i] = (uint8_t)(i < 128 ? 255 : 0);               /* square*/
        s_wave[2][i] = (uint8_t)i;                                 /* saw   */
        s_wave[3][i] = (uint8_t)(i < 128 ? i * 2 : 255 - (i - 128) * 2); /* tri */
        s_wave[4][i] = (uint8_t)(i < 51 ? 255 : 0);                /* pulse */
        int n = (int)((ms_hash32("noise") >> 7) ^ (uint32_t)i * 2654435761u);
        s_wave[5][i] = (uint8_t)((n >> 13) & 0xFF);                /* noise */
    }
    s_wave_init = 1;
}

static void gm_default(ms_instrument_t *inst, int i)
{
    memset(inst, 0, sizeof(*inst));
    uint8_t family = (uint8_t)(i / 8);            /* 16 GM families */
    inst->wave = (uint8_t)(family % 5);
    if (family == 15) inst->wave = 5;             /* SFX family: noise */
    inst->attack  = (uint8_t)(family == 0 ? 4 : family < 4 ? 1 : 3);
    inst->decay   = 6;
    inst->sustain = (uint8_t)(family == 0 ? 9 : 11);
    inst->release = (uint8_t)(family < 4 ? 8 : 5);
    inst->pulse   = 50;
    inst->vib_depth = (uint8_t)(family == 0 ? 6 : 2);
    inst->vib_rate  = 8;
    inst->vol = 100;
    inst->tune = 0;
}

int ms_synth_init(ms_synth_t *s, int rate, int voices, int music_voices, int sfx_voices)
{
    if (!s) return -1;
    if (rate < MS_AUDIO_HZ_MIN || rate > MS_AUDIO_HZ_MAX) return -2;
    if (voices < 1 || voices > MS_VOICES_MAX) return -2;
    if (!s_wave_init) build_waves();
    memset(s, 0, sizeof(*s));
    s->rate = rate;
    s->voices = (uint8_t)voices;
    s->music_voices = (uint8_t)(music_voices > 0 ? music_voices : voices);
    s->sfx_voices = (uint8_t)(sfx_voices > 0 ? sfx_voices : 0);
    if (s->music_voices + s->sfx_voices > voices) return -2;
    for (int i = 0; i < (int)MS_INST_COUNT; i++) gm_default(&s->gm[i], i);
    for (int i = 0; i < (int)MS_DRUM_COUNT; i++) {
        gm_default(&s->drums[i], 120 + (i % 8));
        s->drums[i].wave = 5;
        s->drums[i].decay = 9;
        s->drums[i].sustain = 0;
        s->drums[i].release = 5;
    }
    s->vol_master = 127;
    return 0;
}

void ms_synth_reset(ms_synth_t *s)
{
    if (!s) return;
    memset(s->v, 0, sizeof(s->v));
    memset(s->tr, 0, sizeof(s->tr));
    for (int i = 0; i < MS_TRACK_MAX; i++) s->tr[i].voice = -1;
    ms_player_stop(s);
}

int ms_synth_set_bank(ms_synth_t *s, const void *blob, size_t bytes)
{
    const uint8_t *p = (const uint8_t *)blob;
    if (!s || !p || bytes < 16) return -1;
    if (ms_rd32(p) != MS_BANK_MAGIC) return -1;
    uint16_t count = ms_rd16(p + 8), drums = ms_rd16(p + 10);
    uint32_t rate = ms_rd32(p + 12);
    size_t need = 16u + (size_t)(count + drums) * 12u;
    if (count > MS_INST_COUNT || drums > MS_DRUM_COUNT || bytes != need) return -1;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *q = p + 16 + i * 12;
        ms_instrument_t *d = &s->gm[i];
        d->wave = q[0]; d->attack = q[1] & 15; d->decay = q[2] & 15;
        d->sustain = q[3] & 15; d->release = q[4] & 15; d->pulse = q[5];
        d->vib_depth = q[6]; d->vib_rate = q[7]; d->tune = (int8_t)q[8]; d->vol = q[9];
    }
    for (unsigned i = 0; i < drums; i++) {
        const uint8_t *q = p + 16 + (size_t)count * 12 + i * 12;
        ms_instrument_t *d = &s->drums[i];
        d->wave = q[0]; d->attack = q[1] & 15; d->decay = q[2] & 15;
        d->sustain = q[3] & 15; d->release = q[4] & 15; d->pulse = q[5];
        d->vib_depth = q[6]; d->vib_rate = q[7]; d->tune = (int8_t)q[8]; d->vol = q[9];
    }
    s->bank.magic = MS_BANK_MAGIC; s->bank.version = 1;
    s->bank.count = count; s->bank.drum_count = drums; s->bank.rate = rate;
    s->bank.inst = s->gm;
    return 0;
}

size_t ms_bank_write(const ms_instrument_t *inst, int count,
                     const ms_instrument_t *drums, int drum_count,
                     int rate, void *out, size_t cap)
{
    size_t need = 16u + (size_t)(count + drum_count) * 12u;
    if (!out || cap < need) return 0;
    uint8_t *p = (uint8_t *)out;
    memset(p, 0, need);
    ms_wr32(p, MS_BANK_MAGIC); ms_wr16(p + 4, 1); ms_wr16(p + 6, 0);
    ms_wr16(p + 8, (uint16_t)count); ms_wr16(p + 10, (uint16_t)drum_count);
    ms_wr32(p + 12, (uint32_t)rate);
    const ms_instrument_t *src[2] = { inst, drums };
    int cnt[2] = { count, drum_count };
    size_t o = 16;
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < cnt[b]; i++) {
            const ms_instrument_t *d = &src[b][i];
            p[o+0]=d->wave; p[o+1]=d->attack; p[o+2]=d->decay; p[o+3]=d->sustain;
            p[o+4]=d->release; p[o+5]=d->pulse; p[o+6]=d->vib_depth; p[o+7]=d->vib_rate;
            p[o+8]=(uint8_t)d->tune; p[o+9]=d->vol; p[o+10]=0; p[o+11]=0;
            o += 12;
        }
    return need;
}

/* note 69 = A4 = 440 Hz. `ratio` is relative to C in 16.16, so the reference is
 * C4 = 261.6256 Hz and the octave is n/12 (block 5 is the octave C4..B4).
 * Multiplying a C-relative ratio by 440 — which is A — put every note a major
 * sixth sharp; found while adding tracked voices, where it would have made the
 * engine in tune and the soundtrack not. */
uint32_t ms_note_mhz(int note)
{
    static const uint32_t ratio[12] = {
        65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193,
        104032, 110218, 116772, 123717
    };
    int n = note;
    while (n < 0) n += 12;
    while (n > 127) n -= 12;
    const int semi = n % 12, oct = n / 12 - 5;      /* block 5 = octave 4 */
    uint64_t f_q16 = (uint64_t)ratio[semi] * 17145896ull >> 16;  /* C4 in Q16 Hz */
    if (oct > 0) f_q16 <<= oct; else if (oct < 0) f_q16 >>= -oct;
    return (uint32_t)((f_q16 * 1000ull) >> 16);
}

static uint32_t note_inc(int note, int rate, int tune)
{
    uint64_t f_q16 = (uint64_t)ms_note_mhz(note + tune) << 16;
    f_q16 /= 1000ull;                                /* back to Q16 Hz */
    return (uint32_t)((f_q16 * 256ull + (uint64_t)rate / 2) / (uint64_t)rate);
}

/* A voice that belonged to a track is given up before anyone reuses it, so a
 * stolen tracked voice cannot leave a handle pointing at somebody else's sound. */
static void voice_unown(ms_synth_t *s, ms_voice_t *v)
{
    if (!v->track) return;
    ms_track_t *o = &s->tr[v->track - 1];
    memset(o, 0, sizeof(*o));
    o->voice = -1;
    v->track = 0;
}

static ms_voice_t *alloc_voice(ms_synth_t *s, int pool)
{
    int lo = pool == 1 ? s->music_voices : 0;
    int hi = pool == 1 ? s->voices : (s->music_voices < s->voices ? s->music_voices : s->voices);
    if (pool == 1 && s->sfx_voices == 0) { lo = 0; hi = s->voices; }
    for (int i = lo; i < hi; i++) if (!s->v[i].active) return &s->v[i];
    /* steal oldest, but never a tracked voice while an untracked one lives:
     * an engine that cuts out because a jump sound played is a bug the player
     * hears immediately. */
    ms_voice_t *best = NULL;
    for (int i = lo; i < hi; i++)
        if (!s->v[i].track && (!best || s->v[i].age < best->age)) best = &s->v[i];
    if (!best)
        for (int i = lo; i < hi; i++)
            if (!best || s->v[i].age < best->age) best = &s->v[i];
    return best ? best : &s->v[lo];
}

static const ms_instrument_t *voice_inst(ms_synth_t *s, const ms_voice_t *v)
{
    if (v->channel == 9) return &s->drums[v->note < MS_DRUM_COUNT ? v->note : 0];
    return &s->gm[v->program < MS_INST_COUNT ? v->program : 0];
}

void ms_synth_note_on(ms_synth_t *s, int ch, int note, int vel)
{
    if (!s || ch < 0 || ch >= MS_MIDI_CH || note < 0 || note > 127 || vel <= 0) return;
    ms_voice_t *v = alloc_voice(s, 0);
    if (!v) return;
    voice_unown(s, v);
    memset(v, 0, sizeof(*v));
    v->active = 1; v->channel = (uint8_t)ch; v->note = (uint8_t)note;
    v->velocity = (uint8_t)(vel > 127 ? 127 : vel);
    v->program = (uint8_t)(s->gm[0].vol ? 0 : 0);
    v->env = 1; v->level = 0;
    v->lfsr = 0xACE1u + (uint32_t)note * 7919u;
    v->age = ++s->age;
    v->ttl = VOICE_HOLD;
    /* The channel's program, not a copy from whatever note happens to be
     * sounding: a cart sends its program changes at tick 0, before the first
     * note, and the old scan lost every one of them. */
    v->program = (uint8_t)(ch == 9 ? 0 : s->prog[ch]);
    const ms_instrument_t *inst = voice_inst(s, v);
    v->inc = note_inc(note, s->rate, inst->tune);
}

void ms_synth_note_off(ms_synth_t *s, int ch, int note)
{
    if (!s) return;
    for (int i = 0; i < MS_VOICES_MAX; i++)
        if (s->v[i].active && s->v[i].channel == ch && s->v[i].note == note &&
            s->v[i].env != 4) { s->v[i].env = 4; s->v[i].env_pos = 0; }
}

void ms_synth_program(ms_synth_t *s, int ch, int program)
{
    if (!s || ch < 0 || ch >= MS_MIDI_CH) return;
    s->prog[ch] = (uint8_t)(program & 127);
    /* A program change applies to the channel, including notes already
     * sounding: a cart that switches a part's patch mid-phrase means it. */
    for (int i = 0; i < s->voices; i++) {
        ms_voice_t *v = &s->v[i];
        if (v->active && v->channel == ch && v->pool == 0) v->program = s->prog[ch];
    }
}
void ms_synth_cc(ms_synth_t *s, int ch, int cc, int value)
{
    if (!s) return;
    if (cc == 7) s->vol_master = (uint8_t)(value & 0x7F);
    if (cc == 123 || cc == 120) {
        for (int i = 0; i < MS_VOICES_MAX; i++)
            if (s->v[i].active && s->v[i].channel == ch) s->v[i].env = 4;
    }
}

void ms_synth_all_off(ms_synth_t *s)
{
    if (!s) return;
    for (int i = 0; i < MS_VOICES_MAX; i++) { s->v[i].env = 4; s->v[i].track = 0; }
    for (int i = 0; i < MS_TRACK_MAX; i++) { memset(&s->tr[i], 0, sizeof(s->tr[i])); s->tr[i].voice = -1; }
}

int ms_synth_sfx(ms_synth_t *s, int program, int note, int vel_ms)
{
    if (!s || s->sfx_voices == 0) return -1;
    ms_voice_t *v = alloc_voice(s, 1);
    if (!v) return -1;
    voice_unown(s, v);
    memset(v, 0, sizeof(*v));
    v->active = 1; v->pool = 1; v->channel = 0;
    v->program = (uint8_t)(program & 0x7F);
    v->note = (uint8_t)(note & 0x7F);
    v->velocity = 120; v->env = 1; v->age = ++s->age;
    v->ttl = (uint32_t)((int64_t)vel_ms * s->rate / 1000);
    v->inc = note_inc(note, s->rate, s->gm[program & 0x7F].tune);
    return 0;
}

/* ---------- Standard MIDI File ---------- */
static uint32_t vlq(const uint8_t **p, const uint8_t *end)
{
    uint32_t v = 0;
    for (int i = 0; i < 4 && *p < end; i++) {
        uint8_t b = *(*p)++;
        v = (v << 7) | (b & 0x7F);
        if (!(b & 0x80)) break;
    }
    return v;
}

int ms_song_load(ms_song_t *song, const void *data, size_t bytes)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!song || !p || bytes < 14) return -1;
    if (memcmp(p, "MThd", 4) != 0) return -1;
    uint32_t hlen = (uint32_t)((p[4]<<24)|(p[5]<<16)|(p[6]<<8)|p[7]);
    if (hlen < 6 || 8 + hlen > bytes) return -1;
    memset(song, 0, sizeof(*song));
    song->format = (uint16_t)((p[8] << 8) | p[9]);
    song->tracks = (uint16_t)((p[10] << 8) | p[11]);
    song->ticks_per_qn = (uint32_t)((p[12] << 8) | p[13]);
    song->tempo_us = 500000;
    if (song->tracks > 16 || song->ticks_per_qn == 0) return -1;
    size_t off = 8 + hlen;
    uint32_t found = 0;
    while (off + 8 <= bytes && found < song->tracks) {
        const uint8_t *tp = p + off;
        uint32_t len = (uint32_t)((tp[4]<<24)|(tp[5]<<16)|(tp[6]<<8)|tp[7]);
        if (memcmp(tp, "MTrk", 4) != 0 || off + 8 + len > bytes) return -1;
        song->track[found] = tp + 8;
        song->track_len[found] = len;
        found++;
        off += 8 + len;
    }
    if (found == 0) return -1;
    song->tracks = (uint16_t)found;
    song->data = p; song->size = bytes;
    return 0;
}


/* ---- the sequencer --------------------------------------------------------
 * A cart's song is in ROM, so the player is a set of cursors: one per track,
 * each holding the next event and the absolute tick it falls on. Position is
 * kept in frames with a Q16 accumulator, so a tempo change is integer
 * arithmetic and nothing rounds until the sample it renders on.
 *
 * The block is split at event boundaries instead of being ticked once per
 * block. A note notated for tick 480 lands on frame 16000 of a 32 kHz,
 * 480 ppqn, 120 bpm song -- not on the next 256-frame boundary. That is the
 * difference between a sequencer and a metronome, and it is also why the old
 * one lost its place: it compared a free-running microsecond counter against
 * a block-local frame index, so after two ticks the counter could never fall
 * below the index again and the song stopped dead.
 */

/* 0 = this track has no more events. A tempo meta comes back as type 0xFF so
 * its own tick is mapped with the tempo that was in force there, then applied
 * forward -- a tempo change must not retime the beat it sits on. */
static int tr_step(ms_player_t *pl, int t)
{
    ms_trk_cur_t *T = &pl->tr[t];
    if (T->done || !T->p) return 0;
    while (T->p < T->end) {
        const uint32_t d = vlq(&T->p, T->end);
        if (T->p >= T->end) break;
        T->tick += d;
        const uint8_t c = *T->p;
        if (c & 0x80) { T->status = c; T->p++; }
        else if (!T->status) { T->p++; continue; }

        if (T->status == 0xFF) {
            if (T->p >= T->end) break;
            const uint8_t mt = *T->p++;
            const uint32_t ml = vlq(&T->p, T->end);
            if (T->p + ml > T->end) break;
            if (mt == 0x51 && ml >= 3) {
                T->usq = ((uint32_t)T->p[0] << 16) | ((uint32_t)T->p[1] << 8) | T->p[2];
                T->type = 0xFF; T->a = 0; T->b = 0; T->valid = 1;
                T->p += ml;
                return 1;
            }
            T->p += ml;
            T->status = 0;            /* meta cancels running status */
            continue;
        }
        if (T->status == 0xF0 || T->status == 0xF7) {
            const uint32_t ml = vlq(&T->p, T->end);
            if (T->p + ml > T->end) break;
            T->p += ml;
            T->status = 0;            /* so does sysex */
            continue;
        }
        const uint8_t hi = T->status & 0xF0;
        const int na = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
        if (T->p + na > T->end) break;
        T->type = T->status;
        T->a = T->p[0];
        T->b = (uint8_t)(na > 1 ? T->p[1] : 0);
        T->p += na;
        T->valid = 1;
        return 1;
    }
    T->done = 1; T->valid = 0;
    return 0;
}

static uint32_t tick_to_frame(ms_player_t *pl, uint32_t tick)
{
    if (tick > pl->last_tick) {
        const uint64_t fpt_q16 = ((uint64_t)pl->usq * (uint64_t)pl->rate << 16) /
                                 ((uint64_t)pl->ppqn * 1000000ull);
        pl->acc_q16 += (int64_t)(tick - pl->last_tick) * (int64_t)fpt_q16;
        pl->last_tick = tick;
    }
    return (uint32_t)(pl->acc_q16 >> 16);
}

static int player_next_event(ms_synth_t *s, uint32_t *frame, uint8_t *type,
                             uint8_t *a, uint8_t *b)
{
    ms_player_t *pl = &s->player;
    for (;;) {
        int best = -1;
        for (int t = 0; t < pl->ntracks; t++) {
            if (!pl->tr[t].valid) tr_step(pl, t);
            if (pl->tr[t].valid && (best < 0 || pl->tr[t].tick < pl->tr[best].tick)) best = t;
        }
        if (best < 0) return 0;
        ms_trk_cur_t *T = &pl->tr[best];
        const uint32_t f = tick_to_frame(pl, T->tick);
        if (T->type == 0xFF) {
            if (T->usq) pl->usq = T->usq;
            T->valid = 0;
            continue;
        }
        *frame = f; *type = T->type; *a = T->a; *b = T->b;
        T->valid = 0;
        return 1;
    }
}

static void player_apply(ms_synth_t *s, uint8_t st, uint8_t a, uint8_t b)
{
    const int ch = st & 0x0F;
    switch (st & 0xF0) {
    case 0x90: if (b) ms_synth_note_on(s, ch, a, b); else ms_synth_note_off(s, ch, a); break;
    case 0x80: ms_synth_note_off(s, ch, a); break;
    case 0xB0: ms_synth_cc(s, ch, a, b); break;
    case 0xC0: ms_synth_program(s, ch, a); break;
    default: break;                  /* pressure, bend, sysex: not rendered */
    }
}

static void player_rewind(ms_synth_t *s)
{
    ms_player_t *pl = &s->player;
    const ms_song_t *song = pl->song;
    pl->acc_q16 = 0; pl->last_tick = 0; pl->now = 0;
    pl->pend_valid = 0; pl->done = 0;
    pl->ntracks = (uint8_t)(song->tracks < MS_SONG_TRACKS ? song->tracks : MS_SONG_TRACKS);
    for (int t = 0; t < MS_SONG_TRACKS; t++) {
        memset(&pl->tr[t], 0, sizeof(pl->tr[t]));
        if (t < pl->ntracks) {
            pl->tr[t].p = song->track[t];
            pl->tr[t].end = song->track[t] + song->track_len[t];
        } else {
            pl->tr[t].done = 1;
        }
    }
}

void ms_player_start(ms_synth_t *s, const ms_song_t *song, int loop)
{
    if (!s) return;
    memset(&s->player, 0, sizeof(s->player));
    if (!song || song->tracks == 0 || song->ticks_per_qn == 0) return;
    s->player.song = song;
    s->player.playing = 1;
    s->player.loop = (uint8_t)(loop != 0);
    s->player.rate = (uint32_t)s->rate;
    s->player.ppqn = song->ticks_per_qn;
    s->player.usq = song->tempo_us ? song->tempo_us : 500000u;
    player_rewind(s);
}

void ms_player_stop(ms_synth_t *s) { if (s) memset(&s->player, 0, sizeof(s->player)); }

int ms_player_position(const ms_synth_t *s) { return s ? (int)s->player.now : 0; }
int ms_player_playing(const ms_synth_t *s) { return s ? (int)s->player.playing : 0; }
/* ---- PLAT-037: tracked voices ------------------------------------------- */

/* milli-Hz to phase increment: inc = mhz * 256 * 65536 / (1000 * rate). Integer
 * end to end; the largest sane target (20 kHz at 22 050 Hz) still fits 32 bits. */
static int32_t mhz_inc(int rate, uint32_t mhz)
{
    if (mhz == 0) mhz = 1;
    int64_t inc = (int64_t)mhz * 16777216ll / ((int64_t)1000 * rate);
    if (inc < 1) inc = 1;
    if (inc > 0x7FFFFFFFll) inc = 0x7FFFFFFFll;
    return (int32_t)inc;
}

static void track_slew(ms_synth_t *s, ms_track_t *t)
{
    if (t->glide_ms == 0) { t->cur = t->target; t->slew = 0; return; }
    const int32_t samples = (int32_t)((uint32_t)t->glide_ms * (uint32_t)s->rate / 1000u);
    int32_t slew = (samples > 0 && t->cur > 0) ? t->cur / samples : 1;
    t->slew = slew < 1 ? 1 : slew;
}

/* Prefer a free voice in the sfx pool, then the oldest untracked one, then the
 * oldest tracked one. Same order as alloc_voice, but a tracked voice is the last
 * thing an engine's drone should lose to. */
static ms_voice_t *track_alloc(ms_synth_t *s)
{
    int lo = 0, hi = s->voices;
    if (s->sfx_voices > 0) { lo = s->music_voices; hi = s->voices; }
    if (hi <= lo) { lo = 0; hi = s->voices; }
    for (int i = lo; i < hi; i++) if (!s->v[i].active) return &s->v[i];
    ms_voice_t *best = NULL;
    for (int i = lo; i < hi; i++)
        if (!s->v[i].track && (!best || s->v[i].age < best->age)) best = &s->v[i];
    if (!best)
        for (int i = lo; i < hi; i++)
            if (!best || s->v[i].age < best->age) best = &s->v[i];
    return best ? best : &s->v[lo];
}

int ms_synth_track_open(ms_synth_t *s, int program, uint32_t mhz, int vel)
{
    if (!s) return -1;
    int h = -1;
    for (int i = 0; i < MS_TRACK_MAX; i++) if (!s->tr[i].used) { h = i; break; }
    if (h < 0) return -1;

    ms_voice_t *v = track_alloc(s);
    if (!v) return -1;
    voice_unown(s, v);
    memset(v, 0, sizeof(*v));

    ms_track_t *t = &s->tr[h];
    memset(t, 0, sizeof(*t));

    v->active = 1; v->pool = 1; v->channel = 0xFE;   /* no MIDI channel owns it */
    v->program = (uint8_t)(program & 0x7F);
    v->note = 60;
    v->velocity = (uint8_t)(vel < 0 ? 0 : vel > 127 ? 127 : vel);
    v->env = 1; v->env_pos = 0;
    v->age = ++s->age;
    v->ttl = VOICE_HOLD;                              /* sustained until closed */
    v->track = (uint8_t)(h + 1);
    v->lfsr = 0xACE1u + (uint32_t)h * 7919u;

    t->used = 1; t->voice = (int8_t)(v - s->v);
    t->program = v->program;
    t->cur = t->target = mhz_inc(s->rate, mhz);
    t->lvl = t->lvl_target = (int32_t)v->velocity << 8;
    v->inc = (uint32_t)t->cur;

    /* the voice's own program decides the envelope; a pad wants a long attack */
    const ms_instrument_t *inst = voice_inst(s, v);
    if (inst->attack == 0) v->env = 2;
    return h;
}

int ms_synth_track_pitch(ms_synth_t *s, int h, uint32_t mhz)
{
    if (!s || h < 0 || h >= MS_TRACK_MAX || !s->tr[h].used) return -1;
    ms_track_t *t = &s->tr[h];
    t->target = mhz_inc(s->rate, mhz);
    track_slew(s, t);
    if (t->voice >= 0) s->v[t->voice].inc = (uint32_t)t->cur;
    return 0;
}

int ms_synth_track_level(ms_synth_t *s, int h, int vel)
{
    if (!s || h < 0 || h >= MS_TRACK_MAX || !s->tr[h].used) return -1;
    s->tr[h].lvl_target = (int32_t)(vel < 0 ? 0 : vel > 127 ? 127 : vel) << 8;
    return 0;
}

int ms_synth_track_glide(ms_synth_t *s, int h, int ms)
{
    if (!s || h < 0 || h >= MS_TRACK_MAX || !s->tr[h].used) return -1;
    ms_track_t *t = &s->tr[h];
    t->glide_ms = (uint16_t)(ms <= 0 ? 0 : ms > 65535 ? 65535 : ms);
    track_slew(s, t);
    return 0;
}

void ms_synth_track_close(ms_synth_t *s, int h)
{
    if (!s || h < 0 || h >= MS_TRACK_MAX || !s->tr[h].used) return;
    ms_track_t *t = &s->tr[h];
    if (t->voice >= 0) {
        ms_voice_t *v = &s->v[t->voice];
        if (v->active && v->track == (uint8_t)(h + 1)) {
            int32_t lv = t->lvl >> 8;
            v->velocity = (uint8_t)(lv < 0 ? 0 : lv > 127 ? 127 : lv);
            v->track = 0;
            v->ttl = 0;
            v->env = 4;        /* release from where it is; a cut is a click */
        }
    }
    memset(t, 0, sizeof(*t));
    t->voice = -1;
}

static void mix_block(ms_synth_t *s, int16_t *out, int frames)
{
    memset(out, 0, (size_t)frames * 2 * sizeof(int16_t));
    for (int vi = 0; vi < s->voices; vi++) {
        ms_voice_t *v = &s->v[vi];
        if (!v->active) continue;
        const ms_instrument_t *inst = voice_inst(s, v);
        v->inc = v->inc ? v->inc : note_inc(v->note, s->rate, inst->tune);
        int32_t lvl = v->velocity ? (v->velocity * 2) : 0;
        const uint8_t th = v->track;
        ms_track_t *tr = (th >= 1 && th <= MS_TRACK_MAX) ? &s->tr[th - 1] : NULL;
        for (int f = 0; f < frames; f++) {
            if (v->env == 0) { v->active = 0; break; }
            switch (v->env) {
            case 1: { int a = inst->attack ? inst->attack : 1; int rate = (s->rate / 800) * 127 / a;
                      v->env_pos += rate; if (v->env_pos > 127) { v->env_pos = 127; v->env = 2; } break; }
            case 2: { int d = inst->decay ? inst->decay : 15; int rate = (s->rate / 1200) * 127 / d;
                      v->env_pos -= rate; if (v->env_pos <= inst->sustain * 8) { v->env_pos = inst->sustain * 8; v->env = 3; } break; }
            case 3: v->env_pos = inst->sustain * 8; if (v->ttl != VOICE_HOLD && v->ttl == 0) { v->env = 4; v->env_pos = 0; } break;
            case 4: { int r = inst->release ? inst->release : 8; int rate = (s->rate / 900) * 127 / r;
                      v->env_pos -= rate; if (v->env_pos <= 0) { v->env_pos = 0; v->active = 0; } break; }
            default: v->active = 0; break;
            }
            if (!v->active) break;
            if (v->ttl != VOICE_HOLD && v->ttl) v->ttl--;
            /* PLAT-037: pitch glides and level ramps one sample at a time, so a
             * change of state is a sweep and not a step - and so the sound does
             * not depend on how large a block the caller happened to render. */
            if (tr) {
                if (tr->cur != tr->target) {
                    const int32_t d = tr->target - tr->cur;
                    if (tr->slew <= 0) tr->cur = tr->target;
                    else if (d > 0) tr->cur += (d > tr->slew ? tr->slew : d);
                    else { const int32_t m = -d; tr->cur -= (m > tr->slew ? tr->slew : m); }
                    v->inc = (uint32_t)(tr->cur > 0 ? tr->cur : 1);
                }
                if (tr->lvl != tr->lvl_target) {
                    const int32_t d = tr->lvl_target - tr->lvl;
                    if (d > 0) tr->lvl += (d > MS_TRACK_LVL_STEP ? MS_TRACK_LVL_STEP : d);
                    else { const int32_t m = -d; tr->lvl -= (m > MS_TRACK_LVL_STEP ? MS_TRACK_LVL_STEP : m); }
                }
                lvl = (tr->lvl >> 8) * 2;
            }
            v->phase += v->inc;
            uint8_t idx = (uint8_t)(v->phase >> 16);
            int32_t sample;
            if (inst->wave == 5) {
                v->lfsr = (v->lfsr >> 1) ^ (-(v->lfsr & 1u) & 0xB400u);
                sample = (int32_t)((v->lfsr & 0xFF) - 128);
            } else {
                sample = (int32_t)s_wave[inst->wave % 6][idx] - 128;
            }
            /* Level in one place: envelope, velocity, the patch's own volume
             * and the master, each in its own scale, then a fixed per-voice
             * headroom of a quarter of full scale. The old expression divided
             * by 128*127 twice and left one voice at about -40 dBFS, which is
             * why a cart's theme measured as "silent" while technically
             * playing: 261 of 32767 is a whisper under a sound effect. */
            int32_t a = sample;                                  /* -128..127 */
            a = a * (v->env_pos > 0 ? v->env_pos : 0) / 127;
            a = a * lvl / 254;
            a = a * (inst->vol ? inst->vol : 64) / 127;
            a = a * (s->vol_master + 1) / 128;
            a *= 64;                                             /* 4 voices = full scale */
            const int32_t acc = a;
            int32_t pan = (v->pan == 0 ? 64 : v->pan);
            out[f * 2]     = (int16_t)(out[f * 2]     + (acc * (128 - pan)) / 128);
            out[f * 2 + 1] = (int16_t)(out[f * 2 + 1] + (acc * pan) / 128);
        }
    }
}

void ms_synth_render(ms_synth_t *s, int16_t *out, int frames)
{
    if (!s || !out || frames <= 0) return;

    {
        uint32_t live = 0;
        for (int vi = 0; vi < s->voices; vi++) if (s->v[vi].active) live++;
        s->stat_voices = live;
        s->stat_voice_frames += live * (uint32_t)frames;
    }

    if (!s->player.playing) { mix_block(s, out, frames); return; }

    int done = 0;
    while (done < frames) {
        int n = frames - done;
        if (!s->player.pend_valid) {
            uint32_t f = 0; uint8_t ty = 0, a = 0, b = 0;
            if (!player_next_event(s, &f, &ty, &a, &b)) {
                /* The song ran out. Looping rewinds and silences what is left
                 * sounding, so a loop never stacks a held note on its repeat;
                 * not looping lets the tail ring and stops the player. */
                mix_block(s, out + done * 2, n);
                if (s->player.loop) { ms_synth_all_off(s); player_rewind(s); continue; }
                s->player.playing = 0;
                s->player.done = 1;
                return;
            }
            s->player.pend_frame = f; s->player.pend_type = ty;
            s->player.pend_a = a; s->player.pend_b = b;
            s->player.pend_valid = 1;
        }
        const int64_t ahead = (int64_t)s->player.pend_frame - (int64_t)s->player.now;
        if (ahead <= 0) {
            player_apply(s, s->player.pend_type, s->player.pend_a, s->player.pend_b);
            s->player.pend_valid = 0;
            s->stat_ticks++;
            continue;
        }
        if (ahead < n) n = (int)ahead;
        mix_block(s, out + done * 2, n);
        done += n;
        s->player.now += (uint32_t)n;
    }
}
