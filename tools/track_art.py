#!/usr/bin/env python3
"""track_art.py -- the two surfaces the circuit needs, generated as indices.

Not from an image, because a road is a cross-section and an image is a picture.
The renderer samples this texture with u ACROSS the road and v ALONG it, so
column u is a position in the road's width: 0 at the left barrier, 63 at the
right. That is what makes the markings follow the circuit instead of running
down the screen -- the fault that made the last demo read as a straight line of
ground with a curve drawn on top of it.

    u  0..3    kerb, red and white in 8-row blocks
    u  4..6    white edge line
    u  7..27   asphalt
    u 28..35   centre dashes, 16 rows on, 16 off
    u 36..56   asphalt
    u 57..59   white edge line
    u 60..63   kerb

v repeats every 64 px of track, so a dash is 16 px of white followed by 16 px of
gap. On an 80 px wide road that is a 5 px lane line, which is what a kart track
looks like at this scale.

    ./track_art.py            # write tools/fs_trackart.h
"""
import sys

DIM = 64
TEXW = 256          # palette entries per surface, same as the renderer's contract


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


class Rng:
    """A tiny LCG. Deterministic output matters: a texture that changes on every
    regeneration makes a visual regression impossible to attribute."""
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def next(self, n):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.s >> 16) % n


def grass():
    """Mown infield: three greens in a coarse checker, noise on top, and a few
    dark tufts. Tiles by construction (the noise is per texel, the checker is
    modulo 8)."""
    pal = [(0, 0, 0)] * TEXW
    pal[0] = (34, 92, 40)
    pal[1] = (28, 80, 36)
    pal[2] = (40, 104, 46)
    pal[3] = (46, 116, 52)
    pal[4] = (24, 68, 30)
    pal[5] = (52, 126, 58)
    pal = [rgb565(*c) for c in pal]
    rng = Rng(7)
    tex = []
    for v in range(DIM):
        for u in range(DIM):
            base = 1 + (((u >> 3) ^ (v >> 3)) & 1)
            r = rng.next(100)
            if r < 6:
                i = 4
            elif r < 14:
                i = 3
            elif r < 24:
                i = 5
            else:
                i = base
            tex.append(i)
    return tex, pal


def road():
    """The cross-section above. The asphalt is two darks and a mid in noise, so a
    tiled repeat is not obvious; the kerbs and lines are exact because they are
    what the eye uses to read the road's direction."""
    pal = [(0, 0, 0)] * TEXW
    pal[0] = (58, 58, 62)          # asphalt, dark
    pal[1] = (74, 74, 78)          # asphalt, base
    pal[2] = (92, 92, 96)          # asphalt, light
    pal[3] = (216, 216, 208)       # white line
    pal[4] = (168, 36, 36)         # kerb red
    pal[5] = (198, 198, 190)       # kerb white
    pal[6] = (44, 44, 48)          # asphalt, darkest
    pal = [rgb565(*c) for c in pal]
    rng = Rng(11)
    tex = []
    for v in range(DIM):
        for u in range(DIM):
            if u <= 3 or u >= 60:
                i = 4 if ((v >> 3) & 1) == 0 else 5
            elif u <= 6 or u >= 57:
                i = 3
            elif 28 <= u <= 35 and ((v >> 4) & 1) == 0:
                i = 3
            else:
                r = rng.next(100)
                i = 0 if r < 22 else (2 if r < 32 else 1)
                if rng.next(100) < 2:
                    i = 6
            tex.append(i)
    return tex, pal


def un565(c):
    return (((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63,
            (c & 31) * 255 // 31)


def nearest(pal, used, r, g, b):
    best, bi = 1 << 30, 0
    for i in used:
        pr, pg, pb = un565(pal[i])
        d = (pr - r) ** 2 + (pg - g) ** 2 + (pb - b) ** 2
        if d < best:
            best, bi = d, i
    return bi


def mipv(tex, pal, sh):
    """Average the copy along v only, by 2**sh.

    A road's aliasing is in the distance between markings, which runs along the
    track. The cross-section across the road is what an eye reads a corner from,
    so u keeps full resolution -- a square 2x2 average turns the 16-on/16-off
    centre dash into flat grey and blurs the kerb on the way through."""
    used = sorted(set(tex))
    n = 1 << sh
    out = []
    for v in range(DIM):
        for u in range(DIM):
            rs = gs = bs = 0
            for k in range(n):
                r, g, b = un565(pal[tex[(((v << sh) + k) & (DIM - 1)) * DIM + u]])
                rs += r
                gs += g
                bs += b
            out.append(nearest(pal, used, rs // n, gs // n, bs // n))
    return out


def dump(out, name, typ, vals, per=16):
    out.append("static const %s %s[%d] = {" % (typ, name, len(vals)))
    for i in range(0, len(vals), per):
        out.append("    " + ",".join(str(x) for x in vals[i:i + per]) + ",")
    out.append("};")


def main():
    gtex, gpal = grass()
    rtex, rpal = road()
    out = ["/* SPDX-License-Identifier: Apache-2.0 */",
           "/* Generated by tools/track_art.py -- do not edit.",
           " *",
           " * Two surfaces for the circuit: an infield and a road whose u axis runs",
           " * ACROSS the road, so the markings are painted along the track rather",
           " * than down the screen. See the header of tools/track_art.py. */",
           "#ifndef FS_TRACKART_H", "#define FS_TRACKART_H",
           "#define FSTA_DIM %d" % DIM]
    dump(out, "FSTA_GRASS", "uint8_t", gtex)
    dump(out, "FSTA_GRASS_PAL", "uint16_t", gpal)
    dump(out, "FSTA_ROAD", "uint8_t", rtex)
    dump(out, "FSTA_ROAD_PAL", "uint16_t", rpal)
    # 2x and 4x for the grain; then 16x, because a 16 px stripe needs a 16 px
    # box before the average is a value rather than the stripe again
    for sh in (1, 2, 4):
        dump(out, "FSTA_ROAD%d" % (1 << sh), "uint8_t", mipv(rtex, rpal, sh))
    out.append("#endif")
    open("tools/fs_trackart.h", "w").write("\n".join(out) + "\n")
    print("wrote tools/fs_trackart.h (%.1f KB)" % (len("\n".join(out)) / 1024.0))
    return 0


if __name__ == "__main__":
    sys.exit(main())
