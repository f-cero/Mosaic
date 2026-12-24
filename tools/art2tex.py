#!/usr/bin/env python3
"""art2tex.py -- generated art into the renderer's texture bank.

The renderer's contract is fixed and old, and it is the constraint that makes
this pipeline short: a texture is 64x64 8bpp indices (`MS_R3D_TEXDIM`), and a
palette is 256 RGB565 entries (`MS_MAT_N`). So the job is

    key the background -> crop to content -> bottom-align in a 64x64 cell
    -> area-reduce -> median-cut to 255 colours -> reserve index 0

Index 0 is not a colour here: in the billboard pass a texel is opaque or it is
index 0, and that is the entire alpha model (PLAT-061 gives per-object opacity on
top of it). So a sprite's background becomes 0 and nothing else may.

The sky is the exception. It is RGB565 directly, because a sky is a smooth
gradient and quantising it to 256 colours would band it at exactly the place the
eye is looking. Rows are stored *even in elevation*, not in screen y -- see
docs/51. A screen-space strip would slide non-physically as the camera pitches;
an elevation strip cannot, because the row is derived from the ray every frame.

Bottoms are aligned because a billboard's `y` is its centre: in the corridor demo
`y = MS_FIX(15)` with `size = 30` puts the feet on the floor. Anything standing on
the ground therefore has its contact point on row 63.

Two things about keying, both learned by looking at the output rather than the
code.

  RESAMPLING, NOT KEYING, PUTS MAGENTA ON THE TREE. The key colour was correctly
  removed from the 64x64 cell; what arrived was magenta *dots* inside the
  canopy. A thin frond is mostly background at source resolution, so the LANCZOS
  reduce sampled magenta from between the leaves and wrote it into pixels the
  mask called opaque. The fix is not a tighter key -- that eats the leaves -- it
  is to replace every keyed pixel's colour with the nearest subject colour
  *before* the resize, so the reducer can only ever average real paint. Eight
  dilation steps covers any fringe the 60 px fit can see.

  A DESPILL PASS STILL MATTERS on the rim itself: pixels half-way between leaf
  and key are a blend of the two, and magenta's signature (red and blue high,
  green low) survives a soft alpha. Pulling those two channels toward the green
  one only where that signature is strong leaves a red kart red and an orange
  frond orange.

`--owners` is the debugging mode, and it exists because "the dark line at the
horizon" was guessed at three times and wrong three times. It replaces the three
surfaces with flat, physically impossible colours -- floor green, wall blue, sky
magenta -- so a single frame says which pass owns the pixel instead of which pass
the code suggests should.
"""
import sys
import numpy as np
from PIL import Image

TEXDIM = 64


def rgb565(a):
    a = np.asarray(a).astype(np.int32)
    return ((((a[..., 0] * 31 + 127) // 255) << 11)
            | (((a[..., 1] * 63 + 127) // 255) << 5)
            | ((a[..., 2] * 31 + 127) // 255))


def bleed(a, solid, iters=8):
    """Propagate subject colour outward into the keyed region.

    The resize that follows averages 4-neighbourhoods; if some of those
    neighbours are still key-coloured the average is contaminated, and at 60 px
    a single contaminated texel is the magenta dot everyone notices. Filling
    outward first means every sample the reducer can reach is real paint.
    """
    out = a.copy()
    done = solid.copy()
    for _ in range(iters):
        acc = np.zeros_like(out)
        cnt = np.zeros(done.shape)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            acc += np.roll(np.roll(out, dy, 0), dx, 1) * \
                np.roll(np.roll(done, dy, 0), dx, 1)[..., None]
            cnt += np.roll(np.roll(done, dy, 0), dx, 1).astype(np.float64)
        new = (~done) & (cnt > 0)
        out[new] = acc[new] / cnt[new][:, None]
        done = done | new
        if done.all():
            break
    return out


def key_background(path):
    """Return the RGB crop of the subject, its soft alpha, and the key fraction."""
    im = Image.open(path).convert("RGB")
    a = np.asarray(im).astype(np.float64)
    corners = np.array([a[0, 0], a[0, -1], a[-1, 0], a[-1, -1]])
    key = np.median(corners, axis=0)
    d = np.sqrt(((a - key) ** 2).sum(axis=2))
    alpha = np.clip((d - 34.0) / 46.0, 0.0, 1.0)
    frac = float((alpha < 0.02).mean())
    if frac < 0.10 or frac > 0.985:
        raise SystemExit("%s: background is %.0f%% of the frame -- key %.0f,%.0f,%.0f "
                         "is not a background, refusing" % (path, frac * 100, *key))

    # despill: the key's signature is R and B high, G low. Only pixels carrying
    # that signature are touched, so a red body and an orange frond survive.
    spill = np.clip((np.minimum(a[..., 0], a[..., 2]) - a[..., 1]) / 90.0, 0.0, 1.0)
    g = a[..., 1:2]
    for c in (0, 2):
        a[..., c] = a[..., c] * (1.0 - 0.85 * spill) + g[..., 0] * 0.85 * spill

    a = bleed(a, alpha > 0.5)
    ys, xs = np.where(alpha > 0.02)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    return a[y0:y1, x0:x1], alpha[y0:y1, x0:x1], frac


def place(sub, mask, box=60):
    """Scale to fit `box`, bottom-align in the 64x64 cell, centre horizontally."""
    h, w = sub.shape[:2]
    s = min(box / h, box / w)
    nw, nh = max(1, int(round(w * s))), max(1, int(round(h * s)))
    rgb = Image.fromarray(sub.clip(0, 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)
    msk = Image.fromarray((mask * 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)
    ox, oy = (TEXDIM - nw) // 2, TEXDIM - nh
    canvas = Image.new("RGB", (TEXDIM, TEXDIM), (0, 0, 0))
    canvas.paste(rgb, (ox, oy))
    alpha = Image.new("L", (TEXDIM, TEXDIM), 0)
    alpha.paste(msk, (ox, oy))
    return canvas, np.asarray(alpha) > 110


def quantise(canvas, alpha=None):
    """255 colours + a reserved index 0, or 256 when the surface is opaque."""
    n = 255 if alpha is not None else 256
    q = canvas.quantize(colors=n, method=Image.MEDIANCUT, dither=Image.Dither.NONE)
    shift = 1 if alpha is not None else 0
    idx = np.asarray(q).astype(np.int32) + shift
    pal = list(q.getpalette() or [])
    pal = (pal + [0] * 768)[:768]
    pal565 = rgb565(np.array(pal, dtype=np.int32).reshape(256, 3))
    if alpha is not None:
        idx[~alpha] = 0
        pal565[0] = 0
    return idx.astype(np.uint8).reshape(TEXDIM * TEXDIM), pal565


def sprite(path):
    sub, mask, _ = key_background(path)
    return quantise(*place(sub, mask))


def surface(path):
    im = Image.open(path).convert("RGB").resize((TEXDIM, TEXDIM), Image.LANCZOS)
    return quantise(im)


def sky(path, w, h):
    """Rows even in elevation, RGB565, horizontally periodic, join behind you.

    Three things happen here that are not obvious from the call site.

    The generated panorama is only *asked* to tile; it does not. Its left and
    right edges meet at different colours, and the column mapping puts column 0
    straight ahead, so the join is a vertical line down the middle of the
    windscreen -- which is exactly where the eye is. So the last 12 % of the
    image is cross-faded into the first 12 % and the tail dropped: the result is
    genuinely periodic, and then rolled by half a turn so the join sits behind
    the camera where nothing can look at it.

    The bottom of the source is a mountain silhouette. Squashed into 64 rows it
    becomes a dark band lying along the horizon, which reads as a rendering
    artifact rather than as distance. The bottom 14 % is cropped before the
    resample; the horizon band the renderer needs is the glow just above it.
    """
    im = Image.open(path).convert("RGB")
    W, H = im.size
    im = im.crop((0, 0, W, int(H * 0.86)))
    a = np.asarray(im).astype(np.float64)
    n = max(2, int(a.shape[1] * 0.12))
    ramp = np.linspace(0.0, 1.0, n)[None, :, None]
    a[:, :n] = a[:, :n] * ramp + a[:, -n:] * (1.0 - ramp)
    a = a[:, :a.shape[1] - n]
    im = Image.fromarray(a.clip(0, 255).astype(np.uint8)).resize((w, h), Image.BILINEAR)
    return np.roll(rgb565(np.asarray(im)), w // 2, axis=1)


ASSETS = [
    # id, file, kind
    ("road",     "/tmp/a_road.png",      "surface"),
    ("rail",     "/tmp/a_barrier.png",   "surface"),
    ("kart_red", "/tmp/a_kar_red.png",   "sprite"),
    ("kart_blu", "/tmp/a_kar_blue.png",  "sprite"),
    ("truck",    "/tmp/a_kar_truck.png", "sprite"),
    ("palm",     "/tmp/a_palm.png",      "sprite"),
    ("sign",     "/tmp/a_board.png",     "sprite"),
    ("lamp",     "/tmp/a_lamp.png",      "sprite"),
]

SKY_W, SKY_H = 1024, 64
# Elevation of the first and last panorama row, in 1/65536 turns.
#   +45 deg = 0.125 turns = 8192 ; the last row sits exactly on the horizon.
SKY_LO, SKY_HI = 8192, 0

OWNER_FLOOR = (0, 255, 0)      # green  -- the plane pass wrote here
OWNER_WALL = (0, 0, 255)       # blue   -- a wall column wrote here
OWNER_SKY = (255, 0, 255)      # magenta -- the backdrop wrote here


def owners_override(tex, pals, skyfull, skyhalf):
    """Flat, physically impossible colours: one frame names the pass."""
    for i, col in ((0, OWNER_FLOOR), (1, OWNER_WALL)):
        tex[i] = np.zeros(TEXDIM * TEXDIM, dtype=np.uint8)
        pals[i] = rgb565(np.array([col], dtype=np.int32)).repeat(256)
    mag = rgb565(np.array([OWNER_SKY], dtype=np.int32))[0]
    skyfull[:] = mag
    skyhalf[:] = mag
    return tex, pals, skyfull, skyhalf


def emit(out, tex, pals, skyfull, skyhalf, fog):
    with open(out, "w") as f:
        f.write("/* Generated by tools/art2tex.py -- do not edit.\n"
                " * 8bpp 64x64 textures, one 256-entry RGB565 palette each, index 0\n"
                " * reserved for transparency in the billboard pass. Sky is RGB565,\n"
                " * rows even in elevation. */\n")
        f.write("#ifndef FS_ART_H\n#define FS_ART_H\n#include <stdint.h>\n\n")
        f.write("#define FS_NTEX %d\n" % len(pals))
        f.write("#define FS_SKY_W %d\n#define FS_SKY_H %d\n" % (SKY_W, SKY_H))
        f.write("#define FS_SKY_HALF_H %d\n" % (skyhalf.shape[0] if hasattr(skyhalf, "shape")
                                                 else 1))
        f.write("#define FS_SKY_LO (%d)\n#define FS_SKY_HI (%d)\n" % (SKY_LO, SKY_HI))
        f.write("#define FS_FOG 0x%04X\n\n" % int(fog))

        f.write("static const uint8_t FS_TEX[%d] = {\n" % tex.size)
        for i in range(0, tex.size, 32):
            f.write(",".join(str(int(v)) for v in tex[i:i + 32]) + ",\n")
        f.write("};\n\n")

        f.write("static const uint16_t FS_PAL[%d][256] = {\n" % len(pals))
        for p in pals:
            for i in range(0, 256, 16):
                f.write(",".join("0x%04X" % int(v) for v in p[i:i + 16]) + ",\n")
            f.write("\n")
        f.write("};\n\n")

        ids = ", ".join(str(i) for i in range(len(pals)))
        if len(pals) < 16:
            ids += ", " + ", ".join("0" for _ in range(16 - len(pals)))
        f.write("static const uint8_t FS_TEXPAL[16] = { %s };\n\n" % ids)

        for name, arr in (("FS_SKY", skyfull), ("FS_SKY_HALF", skyhalf)):
            arr = np.asarray(arr).ravel()
            f.write("static const uint16_t %s[%d] = {\n" % (name, arr.size))
            for i in range(0, arr.size, 16):
                f.write(",".join("0x%04X" % int(v) for v in arr[i:i + 16]) + ",\n")
            f.write("};\n\n")
        f.write("#endif\n")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else "tools/fs_art.h"
    owners = "--owners" in sys.argv

    tex, pals = [], []
    for name, path, kind in ASSETS:
        idx, pal = sprite(path) if kind == "sprite" else surface(path)
        tex.append(idx)
        pals.append(pal)
        cover = int((idx != 0).mean() * 100) if kind == "sprite" else 100
        print("%-9s %-9s %3d%% cover, %3d distinct indices"
              % (name, kind, cover, len(np.unique(idx))))

    full = sky("/tmp/a_sky.png", SKY_W, SKY_H)
    half = sky("/tmp/a_sky.png", SKY_W, SKY_H // 2)

    # The fog colour has to be the colour the panorama actually has at the
    # horizon, because the road's last drawn row is blended to it and then meets
    # the backdrop. Taking the median of the packed RGB565 *words* averages bit
    # fields that share no meaning -- the first attempt did exactly that and put a
    # hard dark line along the horizon, which is where the eye is. Channels first,
    # then pack.
    band = full[-1:].reshape(-1).astype(np.int32)
    fog = int((int(round(((band >> 11) & 31).mean())) << 11)
              | (int(round(((band >> 5) & 63).mean())) << 5)
              | int(round((band & 31).mean())))

    if owners:
        tex, pals, full, half = owners_override(tex, pals, full, half)
        fog = int(rgb565(np.array([OWNER_SKY], dtype=np.int32))[0])
        print("OWNERS MODE: floor green, wall blue, sky magenta, fog magenta")

    emit(out, np.concatenate(tex), pals, full, half, fog)
    import os
    print("\n%s  %.1f KiB  (sky %.0f KiB)" % (out, os.path.getsize(out) / 1024,
                                              full.size * 2 / 1024))


main()
