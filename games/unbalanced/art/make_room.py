#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Unbalanced — one-room authoring.

The room is defined once, here, and written twice: as `room.txt` (collision,
packed into the cart) and `level.png` (the art the player sees). Two hand-kept
sources would drift, so there is one source and two outputs. Re-run after
editing `build()`:

    python3 games/unbalanced/art/make_room.py
"""
import pathlib
from PIL import Image

W, H = 40, 30      # cells of 8 px = 320 x 240, the only shipping resolution
EMPTY, SOLID, ONEWAY, SLOPE_R, HAZARD = ".", "#", "-", "/", "^"

PAL = {
    "sky0":   (14, 16, 26),
    "sky1":   (18, 21, 34),
    "sky2":   (23, 27, 42),
    "stone":  (58, 64, 78),
    "light":  (110, 120, 138),
    "dark":   (30, 33, 42),
    "plank":  (128, 96, 54),
    "plank2": (86, 62, 36),
    "spike":  (176, 52, 44),
    "spike2": (232, 104, 84),
    "ramp":   (74, 82, 96),
}


def build():
    """A room you can actually play, built around the first encounter.

    The husk sits 64 px from the spawn: just outside its 56 px sight, so the
    level opens with you walking into its notice rather than being ambushed by
    it. Everything else is there to be in the way of that fight - a pit to jump,
    ledges to fight from, a pillar to cling to, a ramp to run up.
    """
    g = [[EMPTY] * W for _ in range(H)]

    for c in range(W):
        g[0][c] = SOLID
        g[H - 1][c] = SOLID
    for r in range(H):
        g[r][0] = SOLID
        g[r][W - 1] = SOLID

    # floor: four rows of bedrock from row 26 down, with a pit at cols 19-22.
    # One row of "floor" and three of empty read as a shelf floating in the dark;
    # bedrock reads as ground, and the pit is 3 cells of drop with spikes at the
    # bottom of it.
    for r in range(26, H):
        for c in range(1, W - 1):
            if 19 <= c <= 22 and r < H - 1:
                continue
            g[r][c] = SOLID
    for c in range(19, 23):
        g[H - 1][c] = HAZARD

    # three one-way ledges climbing to the right
    for c in range(5, 12):
        g[22][c] = ONEWAY
    for c in range(13, 20):
        g[18][c] = ONEWAY
    for c in range(23, 30):
        g[14][c] = ONEWAY

    # two cover blocks on the floor: a step to jump, and one past the pit
    g[25][14] = SOLID
    g[25][26] = SOLID

    # the pillar you can cling to, and a ramp up to a shelf
    for r in range(21, 26):
        g[r][32] = SOLID
    g[25][35] = SLOPE_R
    g[24][36] = SLOPE_R
    g[23][37] = SLOPE_R
    g[23][38] = SOLID

    # markers: they occupy no cell, so the collision grid and the art grid stay
    # the same grid. 'P' is the spawn, 'E' is one husk (UB-004).
    g[25][2] = "P"
    g[25][10] = "E"

    return ["".join(row) for row in g]

def draw_cell(px, x, y, ch):
    for yy in range(8):
        for xx in range(8):
            g = (y + yy) / 240.0
            bg = PAL["sky0"] if g < 0.34 else PAL["sky1"] if g < 0.7 else PAL["sky2"]
            px[x + xx, y + yy] = bg
    if ch == "#":
        for yy in range(8):
            for xx in range(8):
                c = PAL["stone"]
                if yy < 2:
                    c = PAL["light"]
                elif yy == 7 or xx == 7:
                    c = PAL["dark"]
                px[x + xx, y + yy] = c
    elif ch == "-":
        for xx in range(8):
            px[x + xx, y + 1] = PAL["plank"]
            px[x + xx, y + 2] = PAL["plank"]
            px[x + xx, y + 3] = PAL["plank2"]
    elif ch == "/":
        for xx in range(8):
            top = 7 - xx
            for yy in range(top, 8):
                px[x + xx, y + yy] = PAL["light"] if yy == top else PAL["ramp"]
    elif ch == "^":
        for xx in range(8):
            hh = 6 - abs(3 - xx)
            for yy in range(8 - hh, 8):
                px[x + xx, y + yy] = PAL["spike2"] if yy == 8 - hh else PAL["spike"]


def main():
    root = pathlib.Path(__file__).resolve().parents[1]
    demo = root / "demo" / "assets"
    demo.mkdir(parents=True, exist_ok=True)

    rows = build()
    assert len(rows) == H
    for i, r in enumerate(rows):
        assert len(r) == W, (i, len(r))

    (demo / "room.txt").write_text("\n".join(rows) + "\n")

    img = Image.new("RGB", (320, 240))
    px = img.load()
    for cy, row in enumerate(rows):
        for cx, ch in enumerate(row):
            draw_cell(px, cx * 8, cy * 8, ch)
    img.save(demo / "level.png")
    print("wrote", demo / "room.txt", "and", demo / "level.png")


if __name__ == "__main__":
    main()
