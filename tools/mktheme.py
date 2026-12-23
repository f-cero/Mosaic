#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Mosaic — tools/mktheme.py: author a Standard MIDI File as text.

midicore has no PCM, so a game's music is an SMF played by a sequencer whose
cost is per note, not per sample (docs/41). That makes a 1 KB text file the
right authoring format: readable in a diff, reviewable in a pull request, and
regenerable byte-for-byte.

Why this exists: the audit (docs/42) found all six carts playing the same
154-byte stub, and none of them could be given a real theme because there was no
way to write one short of a DAW and a binary blob nobody can review. This tool is
the missing step. It is not a sequencer — no audio, no rendering — just notation
to bytes.

    tools/mktheme.py game.notes -o theme.mid

Notation
--------
    # comment
    name=Star Bunny 32 theme
    bpm=138                 tempo only; MIDI resolution is tpqn below
    tpqn=96                 ticks per quarter note
    ch0 prog=80 vol=100     program change (GM) and channel volume
    ch1 prog=33 vol=95
    ch9 drum                channel 9 is the noise-drum channel
    bar 1 ch0 C5/2 F5/2 A5/4 G5/2 F5/2 E5/4
    bar 1 ch1 F2/4 -/4 F2/4 C3/4
    bar 1 ch9 K/4 H/4 S/4 H/4

Durations are in sixteenth notes: `/2` is an eighth, `/4` a quarter, `/16` a
whole note in 4/4. A bar is 16 sixteenths; the tool refuses a bar that
overflows and pads a short one with a rest, reporting the pad.

    C#4/4   sharp          Bb3/4  flat
    C4+E4+G4/4             a chord: every note shares the duration
    -/4                    a rest of four sixteenths
    .                      extend the previous note by one sixteenth (a tie)
    K S H O                drums: kick 36, snare 38, closed hat 42, open hat 46

The output is SMF type 1: track 0 carries the tempo, one track per channel.
"""
import sys


DRUMS = {"K": 36, "S": 38, "H": 42, "O": 46}
SEMI = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def note_number(tok):
    """'C#4' -> 61. Octave -1 is MIDI 0, so C4 (middle C) is 60."""
    if not tok:
        raise ValueError("empty note")
    letter = tok[0].upper()
    if letter not in SEMI:
        raise ValueError(f"bad note name {tok!r}")
    i, semi = 1, SEMI[letter]
    while i < len(tok) and tok[i] in "#b":
        semi += 1 if tok[i] == "#" else -1
        i += 1
    octave = int(tok[i:])
    n = (octave + 1) * 12 + semi
    if not 0 <= n <= 127:
        raise ValueError(f"note {tok!r} is out of MIDI range")
    return n


def varint(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append((v & 0x7F) | 0x80)
        v >>= 7
    return bytes(reversed(out))


def track_bytes(events, tpqn):
    """events: list of (tick, order, payload bytes). Delta-encode and close."""
    events = sorted(events, key=lambda e: (e[0], e[1]))
    body = bytearray()
    last = 0
    for tick, _, payload in events:
        body += varint(tick - last) + payload
        last = tick
    body += varint(0) + b"\xff\x2f\x00"          # end of track
    return b"MTrk" + len(body).to_bytes(4, "big") + bytes(body)


def parse(path):
    cfg = {"bpm": 120, "tpqn": 96, "name": path}
    chans = {}          # ch -> {"prog", "vol", "drum", "events": [(tick, order, bytes)]}
    bars = {}           # (bar, ch) -> list of (note or None, duration, tie)
    last_bar = 0
    for lineno, raw in enumerate(open(path, encoding="utf-8"), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        try:
            if line.startswith("bar "):
                head, rest = line[4:].split(None, 1)
                bar, rest = int(head), rest.strip()
                chtok, rest = rest.split(None, 1)
                ch = int(chtok[2:])
                bars.setdefault((bar, ch), []).extend(rest.split())
                last_bar = max(last_bar, bar)
                continue
            parts = line.split()
            if parts[0].startswith("ch") and parts[0][2:].isdigit():
                ch = int(parts[0][2:])
                c = chans.setdefault(ch, {"prog": None, "vol": 100, "drum": ch == 9,
                                          "events": []})
                for part in parts[1:]:
                    if "=" in part:
                        k, v = [s.strip() for s in part.split("=", 1)]
                    else:
                        k, v = part.strip(), ""
                    if k == "prog":
                        c["prog"] = int(v)
                    elif k == "vol":
                        c["vol"] = int(v)
                    elif k == "drum":
                        c["drum"] = True
                    else:
                        raise ValueError(f"unknown channel key {k!r}")
                continue
            key, val = [s.strip() for s in line.split("=", 1)]
            if key == "name":
                cfg["name"] = val
            elif key == "bpm":
                cfg["bpm"] = int(val)
            elif key == "tpqn":
                cfg["tpqn"] = int(val)
            else:
                raise ValueError(f"unknown line {key!r}")
        except (ValueError, IndexError) as e:
            sys.exit(f"{path}:{lineno}: {e}")

    tpqn = cfg["tpqn"]
    tick16 = tpqn // 4                    # one sixteenth in ticks
    if tpqn % 4:
        sys.exit(f"{path}: tpqn must be a multiple of 4")
    bar_ticks = tick16 * 16               # 4/4

    # ---- lay the notes out on the grid -------------------------------------
    for (bar, ch), toks in sorted(bars.items()):
        c = chans.setdefault(ch, {"prog": None, "vol": 100, "drum": ch == 9,
                                  "events": []})
        pos = (bar - 1) * bar_ticks
        start = pos
        prev = None                       # (tick, note) of the last note, for ties
        for tok in toks:
            if tok == ".":
                if prev is None:
                    sys.exit(f"{path}: tie with nothing to tie to, bar {bar}")
                tick, n = prev
                c["events"].append((tick, 1, bytes([0x80 | ch, n, 0])))
                c["events"].append((pos + tick16, 1, bytes([0x90 | ch, n, 100])))
                prev = (tick, n)
                pos += tick16
                continue
            if "/" not in tok:
                sys.exit(f"{path}: {tok!r} needs a duration, e.g. C4/4")
            lhs, dur = tok.rsplit("/", 1)
            length = int(dur) * tick16
            if lhs == "-":
                prev = None
                pos += length
                continue
            if c["drum"]:
                notes = []
                for letter in lhs:
                    if letter.upper() not in DRUMS:
                        sys.exit(f"{path}: unknown drum {letter!r}")
                    notes.append(DRUMS[letter.upper()])
            else:
                notes = [note_number(n) for n in lhs.split("+")]
            for n in notes:
                c["events"].append((pos, 0, bytes([0x90 | ch, n, 100])))
                c["events"].append((pos + length, 1, bytes([0x80 | ch, n, 0])))
            prev = (pos, notes[0]) if len(notes) == 1 else None
            pos += length
        end = (bar - 1) * bar_ticks + bar_ticks
        if pos > end:
            sys.exit(f"{path}: bar {bar} ch{ch} runs past the bar ({pos - start} of "
                     f"{bar_ticks} ticks) — 4/4 holds 16 sixteenths")
        if pos < end:
            print(f"{path}: bar {bar} ch{ch} padded with a rest "
                  f"({(end - pos) // tick16} sixteenths)")

    # ---- emit ---------------------------------------------------------------
    out = bytearray(b"MThd" + (6).to_bytes(4, "big") + (1).to_bytes(2, "big")
                    + (1 + len(chans)).to_bytes(2, "big") + tpqn.to_bytes(2, "big"))
    us = int(round(60_000_000 / cfg["bpm"]))
    t0 = [(0, 0, b"\xff\x03" + bytes([len(cfg["name"])]) + cfg["name"].encode("latin-1")[:127]),
          (0, 1, b"\xff\x51\x03" + us.to_bytes(3, "big")),
          (0, 2, b"\xff\x58\x04\x04\x02\x18\x08")]
    out += track_bytes(t0, tpqn)
    for ch in sorted(chans):
        c = chans[ch]
        ev = list(c["events"])
        if c["prog"] is not None:
            ev.append((0, -1, bytes([0xC0 | ch, c["prog"]])))
        if c["vol"] != 100:
            ev.append((0, -1, bytes([0xB0 | ch, 7, c["vol"]])))
        out += track_bytes(ev, tpqn)

    # SMF length field
    out[4:8] = (6).to_bytes(4, "big")
    return bytes(out), cfg, last_bar


def main(argv):
    if len(argv) < 2:
        sys.exit("usage: mktheme.py <notes> [-o out.mid]")
    src = argv[1]
    dst = argv[argv.index("-o") + 1] if "-o" in argv else src.rsplit(".", 1)[0] + ".mid"
    data, cfg, bars = parse(src)
    with open(dst, "wb") as f:
        f.write(data)
    print(f"{dst}: {len(data)} bytes, {bars} bars at {cfg['bpm']} BPM, "
          f"{cfg['tpqn']} tpqn")


if __name__ == "__main__":
    main(sys.argv)
