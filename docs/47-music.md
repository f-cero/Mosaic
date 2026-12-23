# 47 — Music that plays

*2026-12-22. PLAT-053. Two bugs, a rewrite of the sequencer, and the level
problem that made a working engine measure as silence.*

## The symptom, measured

`mosaic budget star-bunny-32 --frames 300` reported **voice-frames 0**: not one
sample was produced by a voice the music had started. The theme was a valid
1321-byte SMF, `ms_song_load` accepted it, and `mosaic inspect` listed it as
`music kind=7`. Everything looked right and nothing was heard.

Two independent defects were hiding behind that zero.

## Bug 1 — the manifest was thrown away

`ms_game_load` parsed the cart's manifest, then read the palette declarations,
and the *fallback* for "this cart has no manifest" had been left in the `else`
of the palette call:

```c
if (ms_cart_find_kind(cart, MS_A_MANIFEST, &a) == 0)
    ms_manifest_parse(&g->man, (const char *)a.data, a.size);
g->n_cyc = ms_pal_declare(...);
if (g->n_cyc == 0xFF) g->n_cyc = 0;
else
    ms_manifest_parse(&g->man, "title=Untitled\nmode=rich\nvoices=16\n", 36);
```

Every cart that declares a palette — which is every cart — parsed its real
manifest and then replaced it with a placeholder that names no boot song. `boot_song`
was always empty, so `ms_game_music` was never called, so the player never
started. Measured before the fix: `game load rc=0 title='Untitled' boot='' playing=0`,
while parsing the same bytes by hand gave `title='Star Bunny 32' boot='music'`.

The fallback now sits in the `else` of the *manifest* lookup, where it belongs,
and `ms_pal_declare` is only asked about a manifest that exists.

## Bug 2 — the clock could not leave the first block

The old player advanced by comparing a free-running microsecond counter with a
**block-local** frame index:

```c
for (int f = 0; f < frames; f++)
    if (player.next_us <= f * 1000000u / rate) { player_tick(...); }
```

`next_us` grows without bound; `f` resets to 0 every block. On a 32 kHz console
the right-hand side can never exceed 7968 µs (255 frames), so once the song's
own tick interval carried the counter past that — 96 ppqn at 120 bpm is 5208 µs,
two ticks — the comparison was false forever. Measured: **tick 2 after 40 blocks**
(1.3 s of audio).

It was worse than stalled. `player_tick` re-walked each track from its first byte
and re-applied every event up to the current tick, so every note was retriggered
on every tick it spanned, and the cost of the sequencer grew with the square of
the song length.

## The sequencer now

Cursors, not replays. One `ms_trk_cur_t` per track holds the next event and the
absolute tick it falls on; the song stays in ROM and nothing is allocated.

- **Time is frames in Q16.** `acc_q16 += Δtick × (usq × rate << 16) / (ppqn × 10^6)`.
  A tempo change is exact integer arithmetic and nothing rounds until the sample
  it renders on.
- **A tempo meta comes back as type `0xFF`** so its own tick is mapped with the
  tempo that was in force there, then applied forward. A tempo change retimes
  the music after it, never the beat it sits on.
- **The block is split at event boundaries.** A note notated for tick 480 lands
  on frame 16000 of a 32 kHz, 480 ppqn, 120 bpm song, not on the next 256-frame
  edge. The mixer became `mix_block()`, and `ms_synth_render()` walks events and
  mixes between them.
- **A loop rewinds and silences** what is still sounding, so a loop never stacks
  a held note on its own repeat. A non-looping song lets its tail ring and stops.
- **Eight tracks, not four.** A hand-written file uses five: a tempo track and
  one per part. Four was a guess a real theme broke; the cursors cost 24 bytes
  each.
- **Running status is cancelled by meta and sysex**, as the standard says,
  instead of leaving `0xFF` in place to be misread as the next event's status.

## Bug 3 — the program change was lost

`ms_synth_note_on` recovered a channel's program by scanning for another
*sounding* voice on that channel. A cart sends its program changes at tick 0,
before the first note, so every one of them was discarded and every part played
GM program 0. `ms_synth_t` now carries `prog[MS_MIDI_CH]`, set by a program
change whether or not anything is sounding, and applied to notes already held on
that channel.

## Bug 4 — the mix was 40 dB down

With the sequencer fixed the theme played and still measured as a whisper: peak
**261 of 32767**. The per-sample expression divided by `128 × 127` twice, so one
voice at full velocity, full envelope and full patch volume produced about 1 % of
full scale — under a sound effect, silence.

Level is now computed in one place, each factor in its own scale, with a fixed
per-voice headroom of a quarter of full scale (four voices reach full scale):

```c
a = sample;                                        /* -128..127        */
a = a * env_pos / 127;                             /* envelope         */
a = a * lvl     / 254;                             /* velocity         */
a = a * patch_vol / 127;
a = a * (vol_master + 1) / 128;
a *= 64;                                           /* 4 voices = FS    */
```

Measured after: the same 8 seconds of the same theme peaks at **4128 of 32767**
with every one of 1000 blocks voiced.

## Measured

`tools/music_test.c`, nine checks, from its own output:

| Claim | Number |
|---|---|
| a note at tick 480 starts on frame 16000, not a block edge | `15900 frames: 0 voices, 16200: 1` |
| a tempo change takes effect at its own tick | `23900: 0, 24300: 1` (map says 24000) |
| a held note is voiced once, not once per tick | `age 1 -> 1` over 1.25 s of one note |
| a loop comes round instead of stopping | `peak 1408, playing 1, ticks 9` after four lengths |
| a program change at tick 0 survives to the first note | `program 33` on channel 1 |
| the cart's theme plays through 8 s | `5 tracks, peak 4128, 1000 of 1000 blocks voiced, 177 events` |
| and it keeps voices busy | `1089280 voice-frames over 256000 frames` |

`mosaic budget --frames 300`, before and after:

| Cart | voice-frames before | after |
|---|---|---|
| star-bunny-32 | 0 | **2291** |
| unbalanced | 0 | 648 |
| the other four | 0 | 532 each |

Audio cost on the host model: **0.127 ms** of a 1.858 ms frame (11.2 % of
budget), against 0.000 ms when nothing played. `ctest` is **20/20** and `npm
test` **18 pass / 0 fail**; all six carts validate.

## What this cost, and what it did not

Nothing in the cart format changed. No cart was rebuilt for this; the same
`music` asset that measured silent now plays. The one behaviour change a cart
author can feel is that a program change on a channel applies from the first
note, which is what everyone assumed already.

Still not done: pitch bend (`0xE0`) and channel pressure are parsed and dropped;
there is no tempo map outside the song's own track; a song is still loaded from
the one MIDI asset a cart carries, which is the platform's rule — one theme, one
file, and `ms_game_music(g, slot, loop)` picks the slot.
