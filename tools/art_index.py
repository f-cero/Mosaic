#!/usr/bin/env python3
"""art_index.py — turn generated PNG art into Mosaic engine data.

    tools/art_index.py [art_dir] [out_header]

Reads the PNGs in art/shoot-gate (wall, floor, ceil, hostile_a, hostile_b,
soldier_back, rifle_fp, flash), keys magenta (#FF00FF) as transparency for the
sprites, downscales each to its 32-bit-era budget (64x64 textures and cards, a
~94 px rifle, a 24 px flash), quantises each to a small palette, and writes
ONE shared 256-entry RGB565 palette plus 8bpp indices as a C header
(tools/shoot_gate_art.h). Index 0 is transparent / unused: the r3d sprite pass
skips texel 0 and the world grid treats cell 0 as empty, so it can be neither.

The engine's texture currency is a 64x64 byte surface indexed into the world's
palette (ms_r3d.h). That is exactly what this emits, so a cart or a demo can
`#include "shoot_gate_art.h"` and point w.tex / w.pal straight at it.
"""
import os
import sys
from PIL import Image

TEX = 64
DITHER = getattr(getattr(Image, "Dither", Image), "NONE", 0)


def key_magenta(im):
    """RGB on flat #FF00FF -> RGBA with the magenta keyed out."""
    im = im.convert("RGB")
    w, h = im.size
    src = im.load()
    out = Image.new("RGBA", (w, h))
    px = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b = src[x, y]
            if r > 140 and b > 140 and g < 120 and (r - g) > 70 and (b - g) > 70:
                px[x, y] = (0, 0, 0, 0)
            else:
                px[x, y] = (r, g, b, 255)
    return out


def resize_rgba(im, size):
    """Lanczos on premultiplied alpha so edges do not pick up the key colour."""
    return im.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")


def fit_card(im, dim):
    """Crop to the opaque bbox, centre it in a square card, resize to dim x dim."""
    bb = im.split()[3].getbbox()
    im = im.crop(bb)
    w, h = im.size
    s = max(w, h)
    card = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    card.paste(im, ((s - w) // 2, (s - h) // 2))
    return resize_rgba(card, (dim, dim))


def quantise(im, k, alpha_cut=128):
    """-> (idx list, local palette). idx 0 = transparent; local palette is
    0-based and idx>0 names local[idx-1]."""
    im = im.convert("RGBA")
    w, h = im.size
    data = list(im.getdata())
    opaque = [i for i, p in enumerate(data) if p[3] >= alpha_cut]
    strip = Image.new("RGB", (len(opaque), 1))
    strip.putdata([data[i][:3] for i in opaque])
    q = strip.quantize(colors=k, method=Image.MEDIANCUT, dither=DITHER)
    flat = q.getpalette()[: k * 3]
    qpal = [tuple(flat[i * 3:i * 3 + 3]) for i in range(len(flat) // 3)]
    qidx = list(q.getdata())
    idx = [0] * (w * h)
    for n, i in enumerate(opaque):
        idx[i] = qidx[n] + 1
    return idx, qpal


class Pal:
    def __init__(self):
        self.entries = []
        self.map = {}

    def add(self, rgb):
        if rgb in self.map:
            return self.map[rgb]
        if len(self.entries) >= 255:
            raise SystemExit("palette overflow (255 colours)")
        self.map[rgb] = len(self.entries) + 1
        self.entries.append(rgb)
        return self.map[rgb]

    def rgb565(self, rgb):
        r, g, b = rgb
        return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def emit(f, name, vals, per=16, fmt="%d"):
    f.write("static const uint8_t %s[%d] = {\n" % (name, len(vals)))
    for i in range(0, len(vals), per):
        f.write("    " + ",".join(fmt % v for v in vals[i:i + per]) + ",\n")
    f.write("};\n\n")


def main():
    art = sys.argv[1] if len(sys.argv) > 1 else "art/shoot-gate"
    out = sys.argv[2] if len(sys.argv) > 2 else "tools/shoot_gate_art.h"
    pal = Pal()
    tex_out = []
    report = []

    # ---- surfaces: 64x64, no key, 28 colours each -------------------------
    for name, k, tex_id in (("floor", 28, 0), ("ceil", 28, 1), ("wall", 28, 2)):
        im = Image.open(os.path.join(art, name + ".png")).convert("RGB")
        im = im.resize((TEX, TEX), Image.LANCZOS).convert("RGBA")
        idx, qpal = quantise(im, k)
        gidx = [0 if v == 0 else pal.add(qpal[v - 1]) for v in idx]
        tex_out += gidx
        report.append("%-12s tex %d  %dx%d  %d colours  (src %s)" % (
            name, tex_id, TEX, TEX, len(set(gidx)), Image.open(os.path.join(art, name + ".png")).size))

    # ---- cards: 64x64, keyed, 26 colours each -----------------------------
    for name, k, tex_id in (("hostile_a", 26, 3), ("hostile_b", 26, 4), ("soldier_back", 26, 5)):
        im = key_magenta(Image.open(os.path.join(art, name + ".png")))
        card = fit_card(im, TEX)
        idx, qpal = quantise(card, k)
        gidx = [0 if v == 0 else pal.add(qpal[v - 1]) for v in idx]
        tex_out += gidx
        solid = sum(1 for v in gidx if v)
        report.append("%-12s tex %d  %dx%d  %d colours  %d opaque px of %d" % (
            name, tex_id, TEX, TEX, len(set(v for v in gidx if v)), solid, TEX * TEX))

    # ---- weapon viewmodel: crop, scale to ~94 px tall (max 124 wide) ------
    src = Image.open(os.path.join(art, "rifle_fp.png"))
    sw, sh = src.size
    keyed = key_magenta(src)
    bb = keyed.split()[3].getbbox()
    crop = keyed.crop(bb)
    scale = 94.0 / crop.height
    if crop.width * scale > 124:
        scale = 124.0 / crop.width
    ww, wh = max(1, round(crop.width * scale)), max(1, round(crop.height * scale))
    wim = resize_rgba(crop, (ww, wh))
    widx, wqpal = quantise(wim, 26)
    wg = [0 if v == 0 else pal.add(wqpal[v - 1]) for v in widx]
    # muzzle tip: the barrel points to the upper left; understand_images put the
    # tip at (0.03, 0.12) of the generated frame, in weapon-box pixels below.
    mx = round((0.03 * sw - bb[0]) * scale)
    my = round((0.12 * sh - bb[1]) * scale)
    wx, wy = 320 - ww - 4, 240 - wh
    report.append("rifle_fp     weapon %dx%d at (%d,%d)  muzzle (%d,%d)  %d colours  %d opaque px" % (
        ww, wh, wx, wy, mx, my, len(set(v for v in wg if v)), sum(1 for v in wg if v)))

    # ---- muzzle flash: 24x24, keyed, 8 colours -----------------------------
    im = key_magenta(Image.open(os.path.join(art, "flash.png")))
    card = fit_card(im, 24)
    fidx, fqpal = quantise(card, 8)
    fg = [0 if v == 0 else pal.add(fqpal[v - 1]) for v in fidx]
    report.append("flash        sprite 24x24  %d colours  %d opaque px" % (
        len(set(v for v in fg if v)), sum(1 for v in fg if v)))

    # ---- header ------------------------------------------------------------
    with open(out, "w") as f:
        f.write("/* SPDX-License-Identifier: Apache-2.0 */\n")
        f.write("/* GENERATED by tools/art_index.py from art/shoot-gate/*.png — do not edit.\n")
        f.write(" * One 256-entry RGB565 palette, six 64x64 8bpp texture cards and the\n")
        f.write(" * weapon viewmodel + muzzle flash. Index 0 is transparent. */\n")
        f.write("#ifndef MOSAIC_SHOOT_GATE_ART_H\n#define MOSAIC_SHOOT_GATE_ART_H\n")
        f.write("#include <stdint.h>\n\n")
        f.write("#define SG_TEXDIM %d\n" % TEX)
        f.write("#define SG_NTEX 6\n")
        f.write("#define SG_TEX_FLOOR 0\n#define SG_TEX_CEIL 1\n#define SG_TEX_WALL 2\n")
        f.write("#define SG_TEX_HOSTILE_A 3\n#define SG_TEX_HOSTILE_B 4\n#define SG_TEX_SOLDIER 5\n")
        f.write("#define SG_WPN_W %d\n#define SG_WPN_H %d\n" % (ww, wh))
        f.write("#define SG_WPN_X %d\n#define SG_WPN_Y %d\n" % (wx, wy))
        f.write("#define SG_WPN_MUZZLE_X %d\n#define SG_WPN_MUZZLE_Y %d\n" % (mx, my))
        f.write("#define SG_FLASH_W 24\n#define SG_FLASH_H 24\n")
        f.write("#define SG_PAL_N %d\n\n" % (len(pal.entries) + 1))
        f.write("static const uint16_t sg_pal[256] = {\n")
        # index 0 is reserved (transparent / empty), so the first colour is 1
        vals = [0] + [pal.rgb565(c) for c in pal.entries]
        vals += [0] * (256 - len(vals))
        for i in range(0, 256, 8):
            f.write("    " + ",".join("0x%04x" % v for v in vals[i:i + 8]) + ",\n")
        f.write("};\n\n")
        emit(f, "sg_tex", tex_out)
        emit(f, "sg_weapon", wg)
        emit(f, "sg_flash", fg)
        f.write("#endif\n")

    print("art_index: %s -> %s  (%d palette entries incl. 0)" % (art, out, len(pal.entries) + 1))
    for r in report:
        print("  " + r)


if __name__ == "__main__":
    main()
