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
    """A room you can actually play: floor, pit, three ledges, a wall, a ramp."""
    g = [[EMPTY] * W for _ in range(H)]

    for c in range(W):
        g[0][c] = SOLID
        g[H - 1][c] = SOLID
    for r in range(H):
        g[r][0] = SOLID
        g[r][W - 1] = SOLID

    # floor row 26, with a pit at cols 15-18
    for c in range(1, W - 1):
        if 15 <= c <= 18:
            continue
        g[26][c] = SOLID
    for c in range(15, 19):
        g[28][c] = HAZARD              # spikes at the bottom of the pit

    # three one-way ledges climbing to the right
    for c in range(6, 12):
        g[22][c] = ONEWAY
    for c in range(14, 21):
        g[18][c] = ONEWAY
    for c in range(24, 31):
        g[14][c] = ONEWAY

    # solid roof over the right side, and the pillar you can cling to
    for c in range(30, 37):
        g[9][c] = SOLID
    for r in range(19, 26):
        g[r][30] = SOLID

    # ramp: three slope cells, each rising 8 px, up to a solid shelf
    g[25][35] = SLOPE_R
    g[24][36] = SLOPE_R
    g[23][37] = SLOPE_R
    g[23][38] = SOLID

    # two cover blocks on the floor
    for c in range(8, 10):
        g[25][c] = SOLID
    for c in range(25, 27):
        g[25][c] = SOLID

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
    assert any("P" in r for r in rows) is False   # spawn is declared in the .mpj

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
