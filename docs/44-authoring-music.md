# 44 — Music: authoring a theme as text

*2026-12-22. `tools/mktheme.py`, the notation format, and what was measured.*

> The sequencer that plays this file is described in `docs/47-music.md`:
> 96 ppqn or 480 both work, five tracks fit, and a program change on a channel
> applies from the channel's first note. Timing is sample-accurate: an event
> written on tick 480 lands on frame 16000 at 32 kHz with a 500 ms quarter.

## Why a text format

midicore has no PCM. Its voices are wavetables driven by an SMF sequencer, so a
cart's music costs per note rather than per sample — a 1.3 KB file can carry a
full arrangement, and the 154-byte stub every demo used was a rounding error, not
a budget limit. Nothing forced the six carts to share one loop except that there
was no way to write a second one: you needed a DAW and a binary blob nobody can
review in a diff.

`tools/mktheme.py` is that missing step. It is not a sequencer — no audio, no
rendering — just notation to bytes:

```
tools/mktheme.py game.notes -o assets/theme.mid
```

## Notation

```
name=Star Bunny 32 theme
bpm=138
tpqn=96                 ticks per quarter note (must be a multiple of 4)

ch0 prog=80 vol=100     program change + channel volume
ch1 prog=33 vol=95
ch2 prog=4  vol=70
ch9 drum                channel 9 is the noise-drum channel

bar 1 ch0 C5/2 F5/2 A5/4 G5/2 F5/2 E5/4
bar 5 ch2 F4+G4+A4/4 -/4 F4+G4+A4/4 -/4
bar 1 ch9 K/4 H/4 S/4 H/4
```

| token | meaning |
|---|---|
| `C#4/4` | one note, duration in sixteenths (`/2` eighth, `/4` quarter, `/16` a whole in 4/4) |
| `Bb3/4` | flat |
| `C4+E4+G4/4` | a chord: every note shares the duration |
| `-/4` | a rest of four sixteenths |
| `.` | extend the previous note one sixteenth (a tie) |
| `K S H O` | kick 36, snare 38, closed hat 42, open hat 46 |

A bar is 16 sixteenths. The tool **refuses a bar that overflows** and pads a
short one with a rest, printing the pad — silence at the end of a bar is the most
common notation mistake and it should not be a mystery.

Output is SMF type 1: a tempo track, then one track per channel. The file is
deterministic — the same notes produce the same bytes, so it diffs cleanly.

## Playback: measured, not assumed

A theme that does not sound is worse than the stub, so this was measured before
pointing a cart at it, using `mosaic budget`'s voice-frames counter over 300
frames of the same cart:

| cart | music asset | voice-frames / 300 frames |
|---|---|---|
| star-bunny-32, this theme | 1321 B, 5 tracks | **0** |
| star-bunny-32, the old stub | 154 B | **0** |

Both read zero. The cart carries a song, the manifest names it, `ms_game_load` calls `ms_game_music`, `ms_player_start` sets `playing`, and `ms_synth_render` steps `player_tick` — yet no voice is ever allocated. Carried music has therefore never sounded, for any cart, and the shared 154-byte stub was silence. That is an engine defect, not a notation one, and it is tracked as PLAT-053.

So the tool ships with an honest status line: the notation is reviewable and the
file is a structurally valid SMF (type 1, five tracks, parsed by `ms_song_load`
into a mountable cart), and *sounding* is a separate, measured claim that is not
yet true.

## Recipe

```
cp -r games/star-bunny-32 /tmp/mygame
$EDITOR /tmp/mygame/art/theme.notes          # 8 bars is ~14 s at 138 BPM
tools/mktheme.py /tmp/mygame/art/theme.notes -o /tmp/mygame/demo/assets/theme.mid
mosaic build /tmp/mygame/demo/mygame.mpj -o /tmp/mygame.mcart
mosaic budget /tmp/mygame.mcart --frames 300 | grep voice-frames
```

Keep the `.notes` file next to the art (`art/theme.notes`) and the rendered `.mid`
in `demo/assets/`. The notes file is the source; the MIDI is a build product that
is checked in only because the cart packs bytes.
