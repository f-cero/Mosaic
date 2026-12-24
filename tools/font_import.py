#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""font_import.py — an SVG font to a Mosaic FNT1 font asset (PLAT-086, docs/63).

    python3 tools/font_import.py font.svg -o font.fnt --sizes 8,16,24
    python3 tools/font_import.py --selftest

Reads an SVG font (SVG 1.1 <font>/<font-face>/<glyph unicode="A" d="...">),
rasterizes every glyph outline at each requested pixel size (8..32) and writes
a FNT1 blob (core/include/mosaic/ms_font.h) covering ASCII 32..127 with the
plain glyphs and the 1-px drop-shadow variant. Characters the SVG font does
not define become blank glyphs with the font's default advance.

Path commands: M L H V C S Q T Z, absolute and relative. A/a (arcs) are
refused with a message. Curves are flattened to line segments, each glyph is
scanline-filled with the nonzero winding rule at 4x4 supersampling, and a
pixel is ink when its coverage is at least 50%.

Widths are proportional by default: a glyph's advance is round(h-adv * size /
units-per-em) cells (8-px cells, at least 1 and never narrower than its ink);
--mono gives every glyph the same width. Put the resulting .fnt next to the
cart and add `font=fonts/yourfont.fnt` to the .mpj project (docs/63).
"""
import argparse
import math
import re
import sys
import xml.etree.ElementTree as ET

FIRST, LAST = 32, 127
GLYPHS = LAST - FIRST + 1
MAX_CELLS = 4
HDR, FACE = 8, 8

# ---------------------------------------------------------------- SVG font --


def _local(tag):
    return tag.rsplit("}", 1)[-1]


def parse_svg_font(text):
    """<font> -> dict(upm, asc, dadv, glyphs={code: (hadv, d)}, missing=(hadv, d))."""
    try:
        root = ET.fromstring(text)
    except ET.ParseError as e:
        raise ValueError(f"not XML: {e}")
    face_el = None
    glyph_el = {}
    missing = None
    dadv = None
    for el in root.iter():
        t = _local(el.tag)
        if t == "font-face" and face_el is None:
            face_el = el
        elif t == "font" and dadv is None:
            dadv = el.get("horiz-adv-x")
        elif t == "missing-glyph":
            missing = el
        elif t == "glyph":
            u = el.get("unicode")
            if u is None or len(u) != 1:
                continue                       # ligatures / empty glyphs: skipped
            glyph_el[ord(u)] = el
    if face_el is None:
        raise ValueError("no <font-face> element: not an SVG font")
    upm = float(face_el.get("units-per-em", 1000))
    asc = float(face_el.get("ascent", upm * 0.8))

    def hadv(el):
        v = el.get("horiz-adv-x") if el is not None else None
        return float(v) if v not in (None, "") else dflt

    dflt = float(dadv) if dadv else upm
    glyphs = {c: (hadv(el), el.get("d") or "") for c, el in glyph_el.items()}
    miss = (hadv(missing), (missing.get("d") or "") if missing is not None else "")
    return dict(upm=upm, asc=asc, dflt=dflt, glyphs=glyphs, missing=miss)


# ------------------------------------------------------------------- paths --

NUM = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
CMDS = set("MmLlHhVvCcSsQqTtZzAa")


def _flatten_cubic(p0, p1, p2, p3, tol, out, depth=0):
    """Append the points (excluding p0) of a cubic flattened within `tol`."""
    dx, dy = p3[0] - p0[0], p3[1] - p0[1]
    chord = math.hypot(dx, dy)
    d1 = abs((p1[0] - p3[0]) * dy - (p1[1] - p3[1]) * dx)
    d2 = abs((p2[0] - p3[0]) * dy - (p2[1] - p3[1]) * dx)
    if depth >= 10 or (chord > 1e-12 and (d1 + d2) <= tol * chord) or (chord <= 1e-12 and d1 + d2 <= tol):
        out.append(p3)
        return
    q0 = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)
    q1 = ((p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2)
    q2 = ((p2[0] + p3[0]) / 2, (p2[1] + p3[1]) / 2)
    r0 = ((q0[0] + q1[0]) / 2, (q0[1] + q1[1]) / 2)
    r1 = ((q1[0] + q2[0]) / 2, (q1[1] + q2[1]) / 2)
    s = ((r0[0] + r1[0]) / 2, (r0[1] + r1[1]) / 2)
    _flatten_cubic(p0, q0, r0, s, tol, out, depth + 1)
    _flatten_cubic(s, r1, q2, p3, tol, out, depth + 1)


def parse_path(d, tol=0.02):
    """SVG path data -> list of closed polygons [(x, y), ...] in font units."""
    polys, cur = [], []
    cx = cy = sx = sy = 0.0
    i, n = 0, len(d)
    cmd = None
    prev_kind = None
    last_c2 = last_q = (0.0, 0.0)

    def skip():
        nonlocal i
        while i < n and d[i] in " ,\t\r\n":
            i += 1

    def num():
        nonlocal i
        skip()
        m = NUM.match(d, i)
        if not m:
            raise ValueError(f"bad number at offset {i} in path {d[:40]!r}")
        i = m.end()
        return float(m.group(0))

    def finish():
        nonlocal cur
        if len(cur) > 2:
            polys.append(cur)
        cur = []

    while True:
        skip()
        if i >= n:
            break
        ch = d[i]
        if ch in CMDS:
            cmd = ch
            i += 1
            if cmd in "Zz":
                finish()
                cx, cy = sx, sy
                prev_kind = "Z"
                continue
        elif cmd is None:
            raise ValueError("path does not start with a command")
        else:
            # implicit repeat: M/m continues as L/l, everything else repeats
            if cmd == "M":
                cmd = "L"
            elif cmd == "m":
                cmd = "l"
        rel = cmd.islower()
        c = cmd.upper()
        ox, oy = (cx, cy) if rel else (0.0, 0.0)
        if c == "M":
            x, y = num() + ox, num() + oy
            finish()
            cur = [(x, y)]
            cx, cy = x, y
            sx, sy = x, y
            prev_kind = None
        elif c == "L":
            x, y = num() + ox, num() + oy
            cur.append((x, y))
            cx, cy = x, y
            prev_kind = "L"
        elif c == "H":
            cx = num() + ox
            cur.append((cx, cy))
            prev_kind = "L"
        elif c == "V":
            cy = num() + oy
            cur.append((cx, cy))
            prev_kind = "L"
        elif c in "CS":
            if c == "C":
                x1, y1 = num() + ox, num() + oy
            else:
                if prev_kind in ("C", "S"):
                    x1, y1 = 2 * cx - last_c2[0], 2 * cy - last_c2[1]
                else:
                    x1, y1 = cx, cy
            x2, y2 = num() + ox, num() + oy
            x, y = num() + ox, num() + oy
            pts = []
            _flatten_cubic((cx, cy), (x1, y1), (x2, y2), (x, y), tol, pts)
            cur.extend(pts)
            last_c2 = (x2, y2)
            cx, cy = x, y
            prev_kind = c
        elif c in "QT":
            if c == "Q":
                x1, y1 = num() + ox, num() + oy
            else:
                if prev_kind in ("Q", "T"):
                    x1, y1 = 2 * cx - last_q[0], 2 * cy - last_q[1] if False else (2 * cx - last_q[0], 2 * cy - last_q[1])
                else:
                    x1, y1 = cx, cy
            x, y = num() + ox, num() + oy
            c1 = (cx + 2.0 / 3.0 * (x1 - cx), cy + 2.0 / 3.0 * (y1 - cy))
            c2 = (x + 2.0 / 3.0 * (x1 - x), y + 2.0 / 3.0 * (y1 - y))
            pts = []
            _flatten_cubic((cx, cy), c1, c2, (x, y), tol, pts)
            cur.extend(pts)
            last_q = (x1, y1)
            cx, cy = x, y
            prev_kind = c
        elif c == "A":
            raise ValueError("SVG path arcs (A/a) are not supported; convert the "
                             "outline to lines and curves first")
        else:
            raise ValueError(f"unsupported path command {cmd!r}")
    finish()
    return polys


# ----------------------------------------------------------- rasterization --


def _add_span(acc, x0, x1, weight):
    w = len(acc)
    if x1 <= 0 or x0 >= w:
        return
    x0 = max(x0, 0.0)
    x1 = min(x1, float(w))
    if x1 <= x0:
        return
    i0 = int(x0)
    i1 = int(x1 - 1e-9)
    if i0 == i1:
        acc[i0] += (x1 - x0) * weight
        return
    acc[i0] += (i0 + 1 - x0) * weight
    for k in range(i0 + 1, i1):
        acc[k] += weight
    acc[i1] += (x1 - i1) * weight


def rasterize(polys, w, h, ss=4):
    """Nonzero-winding scanline fill, ss x ss supersampled -> 0/1 pixels."""
    acc = [[0.0] * w for _ in range(h)]
    for sub in range(h * ss):
        y = (sub + 0.5) / ss
        xs = []
        for poly in polys:
            m = len(poly)
            for k in range(m):
                x1, y1 = poly[k]
                x2, y2 = poly[(k + 1) % m]
                if (y1 <= y < y2) or (y2 <= y < y1):
                    t = (y - y1) / (y2 - y1)
                    xs.append((x1 + t * (x2 - x1), 1 if y2 > y1 else -1))
        if not xs:
            continue
        xs.sort(key=lambda p: p[0])
        wind = 0
        start = 0.0
        for x, d in xs:
            prev = wind
            wind += d
            if prev == 0 and wind != 0:
                start = x
            elif prev != 0 and wind == 0 and x > start:
                _add_span(acc[sub // ss], start, x, 1.0 / ss)
    return [[1 if acc[y][x] >= 0.5 else 0 for x in range(w)] for y in range(h)]


def glyph_bitmap(info, code, size, force_w=0):
    """One glyph at `size` px -> (w_cells, rows[ht*8][w_cells*8] of 0/1)."""
    upm, asc = info["upm"], info["asc"]
    scale = size / upm
    hadv, d = info["glyphs"].get(code, info["missing"])
    polys = parse_path(d, tol=max(upm / 400.0, 0.02)) if d.strip() else []
    adv_px = hadv * scale
    xs = [p[0] for poly in polys for p in poly]
    xshift = max(0.0, -min(xs) * scale) if xs else 0.0
    tp = [[((x + (xshift / scale)) * scale, (asc - y) * scale) for (x, y) in poly] for poly in polys]
    maxx = max((p[0] for poly in tp for p in poly), default=0.0)
    wpx = int(math.ceil(max(adv_px, maxx) - 1e-6))
    wpx = max(8, min(wpx, 8 * MAX_CELLS))
    hpx = ((size + 7) // 8) * 8
    bits = rasterize(tp, wpx, hpx) if tp else [[0] * wpx for _ in range(hpx)]
    ink_cols = 0
    for y in range(hpx):
        for x in range(wpx - 1, -1, -1):
            if bits[y][x]:
                ink_cols = max(ink_cols, x + 1)
                break
    if force_w:
        w_cells = force_w
    else:
        w_cells = max(1, int(adv_px / 8.0 + 0.5), (ink_cols + 7) // 8)
        w_cells = min(w_cells, MAX_CELLS)
    out = []
    for y in range(hpx):
        row = [0] * (w_cells * 8)
        for x in range(min(wpx, w_cells * 8)):
            row[x] = bits[y][x]
        out.append(row)
    return w_cells, out


# ---------------------------------------------------------------- FNT1 -----

def pack_tile(vals):
    out = bytearray(16)
    for y in range(8):
        for x in range(8):
            out[y * 2 + (x >> 2)] |= (vals[y][x] & 3) << ((x & 3) * 2)
    return bytes(out)


def face_tiles(glyphs, ht, shadow):
    tiles = bytearray()
    for variant in range(2 if shadow else 1):
        for code in range(FIRST, LAST + 1):
            w, bits = glyphs[code]
            h = len(bits)
            for row in range(ht):
                for col in range(w):
                    vals = [[0] * 8 for _ in range(8)]
                    for y in range(8):
                        yy = row * 8 + y
                        for x in range(8):
                            xx = col * 8 + x
                            ink = bits[yy][xx] if yy < h and xx < len(bits[0]) else 0
                            if ink:
                                vals[y][x] = 1
                            elif (variant == 1 and xx > 0 and yy > 0 and yy - 1 < h
                                  and bits[yy - 1][xx - 1]):
                                vals[y][x] = 2
                    tiles += pack_tile(vals)
    return bytes(tiles)


def build_fnt(info, sizes, mono=False, shadow=True):
    faces = []
    for size in sizes:
        ht = (size + 7) // 8
        glyphs = {c: glyph_bitmap(info, c, size) for c in range(FIRST, LAST + 1)}
        if mono:
            mw = max(w for w, _ in glyphs.values())
            glyphs = {c: glyph_bitmap(info, c, size, force_w=mw) for c in range(FIRST, LAST + 1)}
        maxw = max(w for w, _ in glyphs.values())
        faces.append(dict(px=size, ht=ht, maxw=maxw, glyphs=glyphs))
    hdr = bytes([1, len(faces), FIRST, LAST, 1 if shadow else 0, 0, 0, 0])
    recs, widths, tiles = bytearray(), bytearray(), bytearray()
    for f in faces:
        base = len(tiles) // 16
        recs += bytes([f["ht"], f["maxw"], 3 if shadow else 1, f["px"], base & 255, (base >> 8) & 255, 0, 0])
        widths += bytes([f["glyphs"][c][0] for c in range(FIRST, LAST + 1)])
        tiles += face_tiles(f["glyphs"], f["ht"], shadow)
    return hdr + bytes(recs) + bytes(widths) + bytes(tiles), faces


def check_fnt(blob):
    """Structural check mirroring ms_check_font; returns (ok, reason)."""
    if len(blob) < HDR + FACE + 1:
        return False, "short"
    if blob[0] != 1:
        return False, "version"
    nf = blob[1]
    if not 1 <= nf <= 4:
        return False, "nfaces"
    first, last = blob[2], blob[3]
    if not (32 <= first <= last <= 127):
        return False, "range"
    G = last - first + 1
    woff, toff = HDR + nf * FACE, HDR + nf * FACE + nf * G
    if len(blob) < toff:
        return False, "truncated"
    tc = 0
    for fi in range(nf):
        r = blob[HDR + fi * FACE:HDR + (fi + 1) * FACE]
        ht, mw, vm = r[0], r[1], r[2]
        if not (1 <= ht <= MAX_CELLS and 1 <= mw <= MAX_CELLS and vm & 1 and vm & ~3 == 0):
            return False, f"face {fi}"
        if r[4] | (r[5] << 8) != tc:
            return False, f"face {fi} tile_base"
        nvar = (vm & 1) + ((vm >> 1) & 1)
        ws = blob[woff + fi * G:woff + (fi + 1) * G]
        if any(w < 1 or w > mw for w in ws):
            return False, f"face {fi} width"
        tc += nvar * sum(ws) * ht
        if tc > 8192:
            return False, "too many tiles"
    if len(blob) != toff + tc * 16:
        return False, f"size {len(blob)} != {toff + tc * 16}"
    return True, "ok"


# --------------------------------------------------------------- selftest --

SELFTEST_SVG = """<?xml version="1.0"?>
<svg xmlns="http://www.w3.org/2000/svg"><defs>
<font id="selftest" horiz-adv-x="6">
<font-face font-family="Selftest" units-per-em="10" ascent="8" descent="-2"/>
<glyph unicode=" " horiz-adv-x="4"/>
<glyph unicode="#" d="M0 0 L6 0 L6 8 L0 8 Z"/>
<glyph unicode="X" d="M0 0 L6 0 L6 8 L0 8 Z M1 1 L1 7 L5 7 L5 1 Z"/>
<glyph unicode="O" d="M3 0 C1.5 0 0 2 0 4 C0 6 1.5 8 3 8 C4.5 8 6 6 6 4 C6 2 4.5 0 3 0 Z M3 2 C3.9 2 4.5 2.9 4.5 4 C4.5 5.1 3.9 6 3 6 C2.1 6 1.5 5.1 1.5 4 C1.5 2.9 2.1 2 3 2 Z"/>
</font></defs></svg>
"""


def selftest():
    nfail = 0
    n = 0

    def chk(name, cond, detail=""):
        nonlocal nfail, n
        n += 1
        if not cond:
            nfail += 1
            print(f"  FAIL {name}  {detail}")
        return cond

    info = parse_svg_font(SELFTEST_SVG)
    chk("parse: units-per-em / ascent / default advance", info["upm"] == 10 and info["asc"] == 8 and info["dflt"] == 6)
    chk("parse: 4 glyphs + space", sorted(info["glyphs"]) == [32, 35, 79, 88])

    w, bits = glyph_bitmap(info, ord("#"), 8)
    chk("'#' 8 px: one cell wide, top-left ink, bottom-right empty",
        w == 1 and bits[0][0] == 1 and bits[7][7] == 0 and bits[7][0] == 0)
    ink = sum(sum(r) for r in bits)
    chk("'#' 8 px: partial coverage is thresholded, not all-ink", 20 <= ink <= 44, f"ink {ink}")

    w, bits = glyph_bitmap(info, ord("X"), 8)
    chk("'X' 8 px: outline pixel ink, the hole is empty, the outer corner is empty",
        w == 1 and bits[0][0] == 1 and bits[2][2] == 0 and bits[7][7] == 0)

    w, bits = glyph_bitmap(info, ord(" "), 8)
    chk("space: blank, width from the advance", w == 1 and sum(sum(r) for r in bits) == 0)

    w, bits = glyph_bitmap(info, ord("X"), 16)
    chk("'X' 16 px: proportional width grows to two cells, the hole scales", w == 2 and bits[4][4] == 0 and bits[0][0] == 1)

    w, bits = glyph_bitmap(info, ord("O"), 16)
    h, ww = len(bits), len(bits[0])
    ink = sum(sum(r) for r in bits)
    chk("'O' 16 px: a curved ring — centre empty, left/top ink, corner empty",
        bits[8][4] == 0 and any(bits[6][x] for x in range(ww)) and bits[0][0] == 0,
        f"ink {ink}")

    try:
        parse_path("M0 0 A1 1 0 0 1 2 2")
        arc = False
    except ValueError:
        arc = True
    chk("arcs are refused with a ValueError", arc)

    blob, faces = build_fnt(info, [8, 16])
    ok, why = check_fnt(blob)
    chk("FNT1: two faces, 96 glyphs, plain + shadow, valid structure", ok and len(faces) == 2, why)
    chk("FNT1: face records at 8 and 16 px", faces[0]["px"] == 8 and faces[1]["px"] == 16 and faces[1]["ht"] == 2)
    # shadow variant exists: tile count = 2 variants x sum(widths) x ht
    sums = [sum(f["glyphs"][c][0] for c in range(FIRST, LAST + 1)) for f in faces]
    tiles = (len(blob) - (HDR + 2 * FACE + 2 * GLYPHS)) // 16
    chk("FNT1: tile count = 2 variants x sum(widths) x height", tiles == 2 * sums[0] * 1 + 2 * sums[1] * 2,
        f"{tiles} tiles, sums {sums}")
    # shadow pixels present in the shadow variant, absent in the plain one
    toff = HDR + 2 * FACE + 2 * GLYPHS
    plain = blob[toff:toff + sums[0] * 16]
    shad = blob[toff + sums[0] * 16:toff + 2 * sums[0] * 16]
    shadow_px = 0
    for t in range(sums[0]):
        for y in range(8):
            for x in range(8):
                b = shad[t * 16 + y * 2 + (x >> 2)]
                if (b >> ((x & 3) * 2)) & 3 == 2:
                    shadow_px += 1
    chk("shadow variant carries index-2 pixels", shadow_px > 10, f"{shadow_px} shadow pixels")

    blob2, _ = build_fnt(info, [16], mono=True)
    ok2, why2 = check_fnt(blob2)
    nf = blob2[1]
    ws = blob2[HDR + nf * FACE:HDR + nf * FACE + GLYPHS]
    chk("--mono gives every glyph the widest advance", ok2 and len(set(ws)) == 1 and ws[ord(" ")] == 2, why2 + f" widths {sorted(set(ws))}")

    print(f"font_import: selftest: {n - nfail}/{n} checks passed")
    return 1 if nfail else 0


# ------------------------------------------------------------------ main ---

def main():
    ap = argparse.ArgumentParser(description="SVG font -> Mosaic FNT1 font asset")
    ap.add_argument("svg", nargs="?", help="SVG font file")
    ap.add_argument("-o", "--out", help="output .fnt (FNT1) file")
    ap.add_argument("--sizes", default="8,16", help="comma list of pixel heights (8..32)")
    ap.add_argument("--mono", action="store_true", help="force one width for every glyph")
    ap.add_argument("--no-shadow", action="store_true", help="omit the shadow variant")
    ap.add_argument("--selftest", action="store_true", help="run the built-in checks")
    a = ap.parse_args()
    if a.selftest:
        sys.exit(selftest())
    if not a.svg or not a.out:
        ap.error("need an SVG font file and -o OUT.fnt")
    sizes = sorted(set(int(x) for x in a.sizes.split(",") if x.strip()))
    if not sizes or any(s < 8 or s > 32 for s in sizes):
        sys.exit("font_import: --sizes wants pixel heights in 8..32 (e.g. 8,16,24,32)")
    try:
        info = parse_svg_font(open(a.svg, encoding="utf-8").read())
    except (OSError, ValueError) as e:
        sys.exit(f"font_import: {a.svg}: {e}")
    if not info["glyphs"]:
        sys.exit(f"font_import: {a.svg}: no <glyph unicode=...> entries")
    blob, faces = build_fnt(info, sizes, mono=a.mono, shadow=not a.no_shadow)
    ok, why = check_fnt(blob)
    if not ok:
        sys.exit(f"font_import: internal error: built an invalid font ({why})")
    open(a.out, "wb").write(blob)
    have = sum(1 for c in info["glyphs"] if FIRST <= c <= LAST)
    print("font_import: %s -> %s: %d glyphs (%d defined), faces %s px, %d bytes" %
          (a.svg, a.out, GLYPHS, have, ",".join(str(f["px"]) for f in faces), len(blob)))


if __name__ == "__main__":
    main()
