#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Unbalanced — the sprite sheet, authored as text.

One 16-colour sprite ram for the whole game: the platform gives the sprite bank
16 entries at 4bpp, so the player and the enemy share one palette rather than
each dragging its own. A shared ram is also why the two read as the same world.

13 frames of 16x16, left to right:

    0 idle      1 walk A      2 walk B     3 air
    4 husk       5 husk step   6 telegraph  7 strike    8 exposed   9 dead
    10 spin A   11 spin B     12 spin C (recover)

The spin frames are APPENDED, never inserted: every index before them is baked
into the room and into the track list, so shifting the husk by one would quietly
give the enemy the player's legs.

A track is `first + count`, so a cycle's frames have to be adjacent: walk A and
walk B are 1 and 2 rather than 1 and 3.

The enemy's four frames are derived from one base silhouette and three
transforms (palette flare, leg shift, lunge), so the telegraph is guaranteed to
be the *same shape* as the walk — the player learns one outline and the flash
is the only thing that changes. That is the whole point of UB-004.

    python3 games/unbalanced/art/make_sprites.py
"""
import pathlib
from PIL import Image

# ---- the 16-entry sprite ram (index 0 is transparent) ----------------------
RAM = [
    (0, 0, 0, 0),        #  .  transparent
    (20, 20, 28, 255),   #  o  outline
    (236, 198, 160, 255),  # s  skin
    (58, 72, 104, 255),  #  h  hood
    (92, 112, 156, 255),  #  H  hood light
    (70, 122, 196, 255),  #  t  tunic
    (110, 164, 228, 255),  # T  tunic light
    (34, 38, 50, 255),   #  b  belt
    (46, 52, 70, 255),   #  p  pants
    (66, 44, 32, 255),   #  e  boot
    (246, 246, 252, 255),  # w  white
    (206, 44, 38, 255),  #  r  red
    (250, 200, 70, 255),  # a  amber
    (98, 102, 116, 255),  # g  husk
    (140, 146, 164, 255),  # G  husk light
    (56, 60, 72, 255),   #  d  husk dark
]
# The key string is the ram order above, not the order the letters read: a
# mismatch here silently swaps skin for hood and amber for husk.
KEYS = ".oshHtTbpewragGd"
IDX = {c: i for i, c in enumerate(KEYS)}

# ---- player ---------------------------------------------------------------
PLAYER_IDLE = [
    "................",
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "...ooTTTTTTo....",
    "..ostsTTTTtso...",
    "..ostttttttso...",
    "..oobbbbbbboo...",
    "...opppppppo....",
    "...oppo.oppo....",
    "...oeo...oeo....",
    "...ooo...ooo....",
]

PLAYER_WALK_A = [
    "................",
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "...ooTTTTTTo....",
    "..ostsTTTTtso...",
    "..ostttttttso...",
    "..oobbbbbbboo...",
    "...opppppppo....",
    "...oopo.opo.....",
    "..oeo....oeo....",
    "..ooo....ooo....",
]

PLAYER_AIR = [
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "..ooTTTTTTTToo..",
    "..osttttttttso..",
    "..osttttttttso..",
    "..oobbbbbbbboo..",
    "...opppppppo....",
    "..oppo..oppo....",
    "..oeo....oeo....",
    "..ooo....ooo....",
    "................",
]

PLAYER_WALK_B = [
    "................",
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "...ooTTTTTTo....",
    "..ostsTTTTtso...",
    "..ostttttttso...",
    "..oobbbbbbboo...",
    "...opppppppo....",
    "....oppoppo.....",
    ".....oeoeo......",
    ".....ooooo......",
]

PLAYER_SPIN_A = [
    "................",
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "....ooTTTTo.....",
    "...ostTTTTtso...",
    "...osttttttso...",
    "...oobbbbbboo...",
    "....opppppo.....",
    "....oppoppo.....",
    "....oeo.oeo.....",
    "....ooo.ooo.....",
]

# Mid-spin: arms out, tunic flared, stance wide. The reading has to be "this is
# not a walk and not a jump" at a glance, because the player is watching the
# husk and only half-watching themselves.
PLAYER_SPIN_B = [
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    ".....osssso.....",
    "..ooTTTTTTTToo..",
    ".ostttttttttso..",
    ".osttTTTTTTtso..",
    "..oobbbbbbbboo..",
    "...opppppppo....",
    "....oppoppo.....",
    "...oeo...oeo....",
    "...ooo...ooo....",
    "................",
]

# The recovery pose, and therefore the cancel beat: crouched, gathered, clearly
# OVER rather than mid-move. The frame that looks like "I am done, get me out"
# is the frame that may actually be cancelled into a dash.
PLAYER_SPIN_C = [
    "................",
    "................",
    "................",
    "......oooo......",
    ".....ohhHo......",
    "....ohsssso.....",
    "....oswsssso....",
    "....ooososso....",
    "...ooTTTTTTo....",
    "..osttTTtttso...",
    "..oobbbbbbboo...",
    "...opppppppo....",
    "..oppo...oppo...",
    "..oeo.....oeo...",
    "..ooo.....ooo...",
    "................",
]

# ---- the husk: one silhouette, four states --------------------------------
HUSK = [
    "................",
    "................",
    "....oooooooo....",
    "...ogggggggggo..",
    "..ogggggggggggo.",
    "..ogggggggggggo.",
    "..ogrwwrrwwrrgo.",
    "..ogggggggggggo.",
    "..ogggggggggggo.",
    "..oggGGGGGGGggo.",
    "...ogggggggggo..",
    "..ogggggggggggo.",
    "..oGogggggggoGo.",
    "..oGo.oggo..oGo.",
    "...oo..oo....oo.",
    "................",
]


def grid(rows, w=16, h=16):
    """Validate and return a list of 16 strings."""
    assert len(rows) == h, (len(rows), h)
    for i, r in enumerate(rows):
        assert len(r) == w, (i, len(r), r)
        for c in r:
            assert c in IDX, (c, i)
    return list(rows)


def recolor(rows, mapping):
    out = []
    for r in rows:
        out.append("".join(mapping.get(c, c) for c in r))
    return out


def shift_rows(rows, top, dx):
    """Shift rows >= top horizontally by dx, keeping the width."""
    out = list(rows)
    for y in range(top, len(rows)):
        r = out[y].ljust(16, ".")
        if dx > 0:
            out[y] = ("." * dx + r)[:16]
        elif dx < 0:
            out[y] = (r[-dx:] + "." * -dx)[:16]
    return out


def lunge(rows):
    """The strike: the body leans forward and the claws reach."""
    out = shift_rows(rows, 2, 2)
    claws = {
        10: "..G.............",
        11: "..G.............",
    }
    for y, art in claws.items():
        line = list(out[y])
        for x, ch in enumerate(art):
            if ch != "." and line[x] == ".":
                line[x] = ch
        out[y] = "".join(line)
    return out


def telegraph(rows):
    """The wind-up: same silhouette, body flared to amber, eyes unchanged.

    Identical outline is the contract - if the flash changed the shape too, the
    player would be reading two different enemies. The eyes stay white-and-red so
    a 16 px sprite still has a face at the moment it matters."""
    return recolor(rows, {"g": "a", "G": "a", "d": "a"})


def dead(rows):
    """The corpse: head gone, body down on the floor, eyes still out. A dead
    husk drawn as the amber strike frame reads as an enemy that is still
    attacking, which is the one thing a corpse must never look like."""
    return ["." * 16] * 6 + rows[6:]


def exposed(rows):
    """The punish window: same body, eyes out. The red line is the tell, so it
    is the thing that switches off."""
    return recolor(rows, {"r": "d", "w": "d"})


def frames():
    return [
        ("idle", grid(PLAYER_IDLE)),
        ("walk_a", grid(PLAYER_WALK_A)),
        ("walk_b", grid(PLAYER_WALK_B)),
        ("air", grid(PLAYER_AIR)),
        ("husk", grid(HUSK)),
        ("husk_step", shift_rows(grid(HUSK), 11, 1)),
        ("telegraph", telegraph(grid(HUSK))),
        ("strike", telegraph(lunge(grid(HUSK)))),
        ("exposed", exposed(grid(HUSK))),
        ("dead", dead(exposed(grid(HUSK)))),
        ("spin_a", grid(PLAYER_SPIN_A)),
        ("spin_b", grid(PLAYER_SPIN_B)),
        ("spin_c", grid(PLAYER_SPIN_C)),
    ]


def main():
    root = pathlib.Path(__file__).resolve().parents[1]
    demo = root / "demo" / "assets"
    demo.mkdir(parents=True, exist_ok=True)

    fs = frames()
    img = Image.new("RGBA", (16 * len(fs), 16), (0, 0, 0, 0))
    px = img.load()
    for fi, (_name, rows) in enumerate(fs):
        for y, r in enumerate(rows):
            for x, c in enumerate(r):
                px[fi * 16 + x, y] = RAM[IDX[c]]
    img.save(demo / "player.png")

    # a 6x contact sheet for eyeballing, not shipped in the cart
    sheet = Image.new("RGBA", (16 * len(fs) * 6, 16 * 6), (24, 26, 34, 255))
    sheet.alpha_composite(img.resize((16 * len(fs) * 6, 16 * 6), Image.NEAREST))
    sheet.save(root / "art" / "sprites-x6.png")
    print("wrote", demo / "player.png", "%d frames" % len(fs))


if __name__ == "__main__":
    main()
