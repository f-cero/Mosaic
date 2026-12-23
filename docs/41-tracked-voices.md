# 41 — Tracked voices: an engine, not a note

*`ms_audio.c` (PLAT-037).*

## The problem a one-shot cannot solve

`PLAYSFX` allocates a voice, plays it, releases it. That is exactly right for a
jump, a hit, a coin — events. It is exactly wrong for anything that is *on*:
an engine whose pitch follows speed, wind that follows altitude, a reactor hum
that follows how badly the player is doing.

Retriggering an sfx to change its pitch restarts the attack envelope, so a
continuous sweep becomes a fast series of clicks. That is the defect PLAT-037
exists to remove, and it is why a tracked voice is a *handle the cart owns*
rather than a function call.

## The API

```c
int  h = ms_synth_track_open(&s, program, mhz, vel);   /* -1 when four are open */
ms_synth_track_glide(&s, h, 100);        /* 100 ms to double the pitch          */
ms_synth_track_pitch(&s, h, 900000);     /* 900 Hz                              */
ms_synth_track_level(&s, h, 70);         /* 0..127                              */
ms_synth_track_close(&s, h);             /* release, never a cut                */
```

Frequencies are **milli-Hz**, not note numbers. An engine at idle is a fraction
of a hertz away from another engine at idle, and a note number cannot express
that; 900 000 is 900 Hz and the integer is the whole interface. `ms_note_mhz`
converts a note when a pad wants to be on a chord.

From bytecode, the same four calls: `TRKOPEN dst, program, hz` (16.16 Hz),
`TRKSET h, hz, vel`, `TRKGLIDE h, ms`, `TRKCLOSE h`.

## Why the pitch glides instead of jumping

`ms_synth_track_pitch` sets a target. The render loop moves the voice's phase
increment toward it by `slew` units per sample, and `slew` is derived from the
current increment and `glide_ms` — so the glide is **exponential**: it takes
`glide_ms` to *double* the pitch, whatever pitch it started from. That is how a
real engine, and a real portamento, behave: constant time per octave, not
constant Hz per second.

The level ramps the same way, at `MS_TRACK_LVL_STEP` (32 of 32768 per sample,
so a full sweep is ~85 ms at 22 kHz). A load change is a swell, not a step.

Both are stepped **per sample**, not per block. That has a property worth
stating because it is tested: the audio does not depend on how large a block the
caller rendered. Two 512-sample blocks and one 1024-sample block produce
byte-identical output.

## Lifecycle, and the two ways it can go wrong

- The voice is **sustained** (`ttl = VOICE_HOLD`). Nothing releases it but
  `TRKCLOSE`, `all_off`, or a reset.
- It lives in the **SFX pool**, and allocation steals it **last**: an untracked
  voice is always preferred as the victim. An engine that cuts out because a
  jump sound played is a bug the player hears immediately, so the policy is
  written down and asserted.
- If a tracked voice *is* stolen (four tracks plus a full pool), the track's
  handle is cleared at the moment of the steal (`voice_unown`), so no handle can
  ever point at a voice that now belongs to somebody else.

`TRKCLOSE` sets the voice to the release stage from its current level instead of
stopping it. A cut is a click; a release is the sound of something spinning down,
which is what the player is being told.

## What is tested

`tools/track_test.c`, 20 checks: the frequency asked for is the frequency
reached; the voice is sustained; a pitch change moves part of the way in one
sample and arrives inside `glide_ms` without touching the envelope; glide 0
jumps; the level ramps and arrives; 2×512 equals 1×1024; forty sfx do not steal
a track; four handles and a refused fifth; close frees the handle and releases
the voice; `all_off` drops every track; zero and 20 kHz are clamped; bad handles
are refused quietly; equal temperament (C4, A4, A3, A5, A0); and the same calls
making the same samples.

## The tuner, found on the way

Building this turned up a real defect: `note_inc` multiplied a **C-relative**
ratio table by **440** (which is A), so every MIDI note played a major sixth
sharp — the engine and the soundtrack would not have been in the same key.
`ms_note_mhz` now derives from C4 = 261.6256 Hz and the octave from `note / 12`,
and `note_inc` reads from it. C4 is 261.626 Hz, A4 is 440.000, A0 is 27.500.

## Not done

- **No pitch bend wheel, no portamento per channel.** A tracked voice *is* the
  portamento; MIDI channels keep their own semantics.
- **No per-track filter.** The wavetable voices have no filter, so an engine is
  built from layers (fundamental + a harmonic an octave up) rather than shaped.
  Two handles is the recipe; `docs/39` has it.
- **No more than four.** More is a mix, and a mix is a song.
