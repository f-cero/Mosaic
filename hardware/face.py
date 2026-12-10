#!/usr/bin/env python3
"""The face of the device, built from the rules — 1:1 sheet and cut file.

Written from scratch rather than grown out of cyd_fit.py, which was a fit-check
document that accumulated panels.  This file answers one question: what is on the
face, where is it, and what does the plate get cut to.  Every position here is
derived, in this file, from the measurements the owner gave; nothing is copied
from the old layout, and the derived envelope is asserted against pcb_arch.py so
the two can never drift apart silently.

Derivation, in order:
  1. The donor pad is 143 wide, 61 tall, ends R30.5, shoulders 32 long and 50
     apart edge-to-edge.  Its diamonds are measured, not chosen: X-B 22 c/c
     vertical, Y-A 28 c/c horizontal, perimeter c/c ~18 (hypot(14,11)=17.80).
  2. The face buttons are the donor's, at the donor's pitch, in a cluster that
     sits where the donor puts it: 2 mm above centre.
  3. The display is the CYD's own footprint, centred, glass 68.58 x 48.26 on an
     85.91 x 50.00 board, antenna strip to the left.  Its four corner holes are
     the plate's register and each needs 2 mm of seating room.
  4. Nothing may overlap the module, so the button bores clear 42.955 + 1.5.
  5. The knobs are Ø19 and fixed.  They go outboard of the clusters, on the
     button line (thumb reach), and the face grows in X until they fit.
  6. Speakers are 10 x 15 x 3.5 pills at the top of the face either side of the
     screen, symmetric, with GBA-heritage slots clipped to the pill.

Everything is scored at the bottom: bore-to-module, knob-to-bore, knob-to-wall,
body-to-wall, speaker-to-window, slot-inside-pill, window-inside-module.
"""
import json, math, os
import ezdxf
from reportlab.pdfgen import canvas
from reportlab.lib.pagesizes import A3, landscape
from reportlab.lib.colors import Color, black, HexColor

import pcb_arch as A

OUT = os.path.dirname(os.path.abspath(__file__)) + "/out"

# ------------------------------------------------------------------ donor
DONOR_W, DONOR_H, R_END = 143.0, 61.0, 30.5
SHOULDER_L, SHOULDER_GAP = 32.0, 50.0
AB_V, AB_H, BOD = 22.0, 28.0, 10.36          # measured c/c, and the bore
BORE_R = BOD / 2
CLUSTER_Y = 2.0                               # donor puts the diamond above centre
DP_ARM, DP_LEN = 7.80, 24.20                  # cross: 7.8 arm, 24.2 overall

WIN = (59.2, 44.8, 1.5)                       # window w, h, centre y
GLASS = (68.58, 48.26)
MODULE = (85.91, 50.00)
MOD_EDGE = MODULE[0] / 2                      # 42.955

SPK_X = 50.0
SPK = ((10.0, 15.0, 5.0), 17.5)               # w, h, r ; centre y (symmetric x)
SLOT = (1.30, 12.0, 40.0, 2.60, 3)            # w, l, angle deg, pitch, count
KNOB_D, BODY = 19.0, (12.5, 12.5)
BUSH_D = 7.10

CLEAR_MOD = 1.5      # bore to module footprint
CLEAR_BTN = 1.5      # knob to bore
CLEAR_WALL = 1.5     # knob to inner wall
CLEAR_BODY = 1.0     # encoder body to inner wall
SEAT = 2.00
HOLES = [(-39.2, 20.3), (39.2, 20.3), (-39.2, -20.3), (39.2, -20.3)]
HOLE_D = 3.20


def wall(x, y, w=None, h=None, t=None, r=None):
    """Clearance from an inside point to the inner wall of the stadium face."""
    w, h = (w or A.W), (h or A.H)
    t = A.T if t is None else t
    r = A.R_OUT if r is None else r
    hw, hh = w / 2, h / 2
    ax, ay = abs(x), abs(y)
    cx, cy = hw - r, hh - r
    ir = r - t
    if ay <= cy:
        return hw - t - ax
    if ax <= cx:
        return hh - t - ay
    return ir - math.hypot(ax - cx, ay - cy)


def solve(pad=0.0):
    """Smallest W that holds the donor diamond, the module, and a Ø19 knob.

    Returns (W, abxy_x, enc_x).  Grows W until the knob has its clearance to the
    bore and to the wall; those two close simultaneously because the bore is
    fixed by the module and the knob's own radius is fixed by the purchase.
    """
    abxy_x = MOD_EDGE + CLEAR_MOD + BORE_R + AB_H / 2        # 63.65
    knob_r = KNOB_D / 2
    enc_x = abxy_x + AB_H / 2 + BORE_R + CLEAR_BTN + knob_r  # 93.85
    w = 2 * (enc_x + knob_r + A.T + CLEAR_WALL) + 2 * pad    # 213.6
    return w, abxy_x, enc_x


W_SOLVED, ABXY_X, ENC_X = solve()

# ------------------------------------------------------------------ consistency
def _same(a, b, tol=0.06):
    return abs(a - b) <= tol


def verify_model():
    """The number this file derives must be the number the model carries."""
    bad = []
    if not _same(W_SOLVED, A.W, 0.2):  bad.append("W %.3f vs %.3f" % (W_SOLVED, A.W))
    if not _same(ABXY_X, A.ABXY[0]):  bad.append("ABXY %.3f vs %.3f" % (ABXY_X, A.ABXY[0]))
    if not _same(ENC_X, A.ENC[1][0]): bad.append("ENC %.3f vs %.3f" % (ENC_X, A.ENC[1][0]))
    if not (_same(A.AB_XY[0], AB_H / 2) and _same(A.AB_XY[1], AB_V / 2)):
        bad.append("diamond %.2f/%.2f vs %.1f/%.1f (c/c)" % (2*A.AB_XY[0], 2*A.AB_XY[1], AB_H, AB_V))
    if not _same(A.KNOB_D, KNOB_D):   bad.append("knob %.2f" % A.KNOB_D)
    if bad:
        raise SystemExit("face.py and pcb_arch.py disagree:\n  " + "\n  ".join(bad))


# ------------------------------------------------------------------ geometry
def rrect(w, h, r, cx=0.0, cy=0.0, n=8):
    r = min(r, w / 2, h / 2)
    hw, hh = w / 2 - r, h / 2 - r
    pts = []
    for cxs, cys, a0 in ((hw, hh, 0), (-hw, hh, 90), (-hw, -hh, 180), (hw, -hh, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + cxs + r * math.cos(a), cy + cys + r * math.sin(a)))
    return pts


def plus(arm, ln, cx, cy):
    a, h = arm / 2, ln / 2
    return [(cx - a, cy - h), (cx + a, cy - h), (cx + a, cy - a), (cx + h, cy - a),
            (cx + h, cy + a), (cx + a, cy + a), (cx + a, cy + h), (cx - a, cy + h),
            (cx - a, cy + a), (cx - h, cy + a), (cx - h, cy - a), (cx - a, cy - a)]


def rotate(pts, cx, cy, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


def buttons():
    return [(ABXY_X + dx, CLUSTER_Y + dy)
            for dx, dy in ((0, AB_V / 2), (AB_H / 2, 0), (-AB_H / 2, 0), (0, -AB_V / 2))]


def _inside(px, py, poly):
    """Ray-cast point-in-polygon (even-odd)."""
    c = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > py) != (y2 > py):
            if px < x1 + (py - y1) * (x2 - x1) / (y2 - y1):
                c = not c
    return c


def grille(sx, sy):
    """Diagonal pill slots, clipped to the pill: each endpoint must be inside."""
    w, l, ang, pitch, n = SLOT
    sw, sh, sr = SPK[0]
    out, ok = [], True
    inner = rrect(sw - 2 * 0.55, sh - 2 * 0.55, max(sr - 0.55, 0.1), sx, sy)
    for i in range(n):
        off = (i - (n - 1) / 2) * pitch
        cx, cy = sx, sy + off
        lo, hi = w, l
        for _ in range(24):                      # longest slot that stays in the pill
            mid = (lo + hi) / 2
            s = rotate(rrect(w, mid, w / 2, cx, cy), cx, cy, ang)
            ends = [s[0], s[len(s) // 8], s[len(s) // 4]]
            if all(_inside(x, y, inner) for x, y in s):
                lo = mid
            else:
                hi = mid
        s = rotate(rrect(w, lo, w / 2, cx, cy), cx, cy, ang)
        out.append(s)
        if lo < w * 2.5 or not all(_inside(x, y, inner) for x, y in s):
            ok = False
    return out, ok


def face_cutouts():
    cw, ch, cy = WIN
    cut = [rrect(cw, ch, 2.0, 0, cy), plus(DP_ARM, DP_LEN, -ABXY_X, CLUSTER_Y)]
    for bx, by in buttons():
        cut.append([(math.cos(2 * math.pi * i / 48) * BORE_R + bx,
                     math.sin(2 * math.pi * i / 48) * BORE_R + by) for i in range(48)])
    for sx in (-SPK_X, SPK_X):
        cut.append(rrect(SPK[0][0], SPK[0][1], SPK[0][2], sx, SPK[1]))
        cut += grille(sx, SPK[1])[0]
    for ex in (-ENC_X, ENC_X):
        cut.append([(math.cos(2 * math.pi * i / 48) * (BUSH_D / 2 + 0.05) + ex,
                     math.sin(2 * math.pi * i / 48) * (BUSH_D / 2 + 0.05)) for i in range(48)])
    return cut


def outline():
    hw = W_SOLVED / 2 - R_END
    pts = [(hw, -A.H / 2)]
    for i in range(49):
        a = -math.pi / 2 + math.pi * i / 48
        pts.append((hw + R_END * math.cos(a), R_END * math.sin(a)))
    pts.append((-hw, A.H / 2))
    for i in range(49):
        a = math.pi / 2 + math.pi * i / 48
        pts.append((-hw + R_END * math.cos(a), R_END * math.sin(a)))
    return pts


# ------------------------------------------------------------------ scoring
def score():
    knob_r = KNOB_D / 2
    body_r = math.hypot(BODY[0], BODY[1]) / 2
    cw, ch, cy = WIN
    rows = []
    add = lambda n, v, need: rows.append({"what": n, "mm": round(v, 2), "need": need, "ok": v >= need})
    for ex in (-ENC_X, ENC_X):
        t = "R" if ex > 0 else "L"
        add("knob %s to wall" % t, wall(ex, 0.0, W_SOLVED) - knob_r, CLEAR_WALL)
        add("body %s to wall" % t, wall(ex, 0.0, W_SOLVED) - body_r, CLEAR_BODY)
        add("knob %s to A/Y bore" % t,
            min(math.hypot(ex - bx, -by) for bx, by in buttons()) - knob_r - BORE_R, CLEAR_BTN)
        add("knob %s to module" % t, abs(ex) - knob_r - MOD_EDGE, 1.0)
        hx, hy = min(HOLES, key=lambda h: math.hypot(ex - h[0], h[1] - 0.0))
        add("knob %s to corner hole" % t, math.hypot(ex - hx, -hy) - knob_r - HOLE_D / 2, SEAT)
    for bx, by in buttons():
        add("bore (%.1f,%.1f) to module" % (bx, by), abs(bx) - BORE_R - MOD_EDGE, CLEAR_MOD)
        add("bore (%.1f,%.1f) to window" % (bx, by),
            max(abs(bx) - cw / 2, abs(by - cy) - ch / 2) - BORE_R, 1.0)
    for sx in (-SPK_X, SPK_X):
        add("speaker %+0.0f to window" % sx, abs(sx) - SPK[0][0] / 2 - cw / 2, 1.5)
        add("speaker %+0.0f to hole" % sx,
            min(math.hypot(sx - hx, SPK[1] - hy) for hx, hy in HOLES) - HOLE_D / 2 - SPK[0][0] / 2, SEAT)
        add("grille %+0.0f inside pill" % sx, 1.0 if grille(sx, SPK[1])[1] else -1.0, 1.0)
    add("window inside module", MODULE[0] / 2 - cw / 2 - 0.0, 4.0)
    add("window inside glass", GLASS[1] / 2 - ch / 2, 1.5)
    return rows


# ------------------------------------------------------------------ dxf
def write_dxf(path=None):
    path = path or os.path.join(OUT, "face_plate.dxf")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    doc = ezdxf.new("R2010")
    msp = doc.modelspace()
    for name, col in (("OUTLINE", 7), ("CUTOUT", 1), ("CENTER", 4)):
        doc.layers.add(name, color=col)
    def pl(pts, layer):
        msp.add_lwpolyline([(x, y) for x, y in pts], close=True, dxfattribs={"layer": layer})
    pl(outline(), "OUTLINE")
    for c in face_cutouts():
        pl(c, "CUTOUT")
    for ex in (-ENC_X, ENC_X):
        msp.add_line((ex, -A.H / 2 + 2), (ex, A.H / 2 - 2), dxfattribs={"layer": "CENTER"})
    msp.add_line((-W_SOLVED / 2 + 2, CLUSTER_Y), (W_SOLVED / 2 - 2, CLUSTER_Y),
                 dxfattribs={"layer": "CENTER"})
    doc.saveas(path)
    return path


# ------------------------------------------------------------------ sheet
MM = 72.0 / 25.4
PW, PH = landscape(A3)
INK, GREY, ACC, FAINT = black, HexColor("#7a7a7a"), HexColor("#b03020"), HexColor("#c8c8c8")


def sheet(path=None):
    path = path or os.path.join(OUT, "face_A3.pdf")
    c = canvas.Canvas(path, pagesize=landscape(A3))
    c.setTitle("Esper — face, 1:1")
    ox, oy = 150 * MM, 148 * MM
    P = lambda x, y: (ox + x * MM, oy + y * MM)

    def poly(pts, stroke=INK, fill=None, w=0.5, dash=None):
        c.saveState(); c.setLineWidth(w)
        if dash: c.setDash(dash[0], dash[1])
        c.setStrokeColor(stroke)
        p = c.beginPath()
        x, y = P(*pts[0]); p.moveTo(x, y)
        for q in pts[1:]:
            x, y = P(*q); p.lineTo(x, y)
        p.close()
        if fill is not None: c.setFillColor(fill)
        c.drawPath(p, stroke=1, fill=0 if fill is None else 1)
        c.restoreState()

    def circ(cx, cy, r, stroke=INK, w=0.5, dash=None):
        c.saveState(); c.setLineWidth(w)
        if dash: c.setDash(dash[0], dash[1])
        c.setStrokeColor(stroke)
        c.circle(*P(cx, cy), r * MM, stroke=1, fill=0)
        c.restoreState()

    def t(x, y, s, size=7.5, al="l", col=INK, rot=0.0):
        c.saveState(); c.setFillColor(col)
        c.setFont("Helvetica", size)
        sw_ = c.stringWidth(s, "Helvetica", size) / MM
        right = x + (sw_ if al == "l" else sw_ / 2 if al == "c" else 0.0)
        if right > 402.0:
            x -= right - 402.0
        x, y = P(x, y)
        c.translate(x, y); c.rotate(rot)
        if al == "c": c.drawCentredString(0, 0, s)
        elif al == "r": c.drawRightString(0, 0, s)
        else: c.drawString(0, 0, s)
        c.restoreState()

    def ta(x, y, s_, size=7.5, al="l", col=INK):
        """Text in page millimetres — the face itself is drawn through P()."""
        c.saveState(); c.setFillColor(col)
        c.setFont("Helvetica", size)
        sw_ = c.stringWidth(s_, "Helvetica", size) / MM
        right = x + (sw_ if al == "l" else sw_ / 2 if al == "c" else 0.0)
        if right > 404.0:
            x -= right - 404.0
        c.translate(x * MM, y * MM)
        if al == "c": c.drawCentredString(0, 0, s_)
        elif al == "r": c.drawRightString(0, 0, s_)
        else: c.drawString(0, 0, s_)
        c.restoreState()

    def dim(x1, y1, x2, y2, label, off=0.0, size=7.0, vert=False):
        """Dimension with witness lines; off is the perpendicular offset."""
        c.saveState(); c.setLineWidth(0.35); c.setStrokeColor(GREY)
        if vert:
            xo = (x1 + off)
            c.line(*P(xo, y1), *P(xo, y2))
            for yy in (y1, y2): c.line(*P(xo - 1.2, yy), *P(xo + 1.2, yy))
            c.line(*P(xo, y1 - 1.8), *P(xo, y1)); c.line(*P(xo, y2), *P(xo, y2 + 1.8))
            t(xo - 1.6, (y1 + y2) / 2, label, size, "c", INK, 90)
        else:
            yo = (y1 + off)
            c.line(*P(x1, yo), *P(x2, yo))
            for xx in (x1, x2): c.line(*P(xx, yo - 1.2), *P(xx, yo + 1.2))
            c.line(*P(x1, y1), *P(x1, yo)); c.line(*P(x2, y2), *P(x2, yo))
            t((x1 + x2) / 2, yo + 1.4, label, size, "c")
        c.restoreState()

    # ---------------- face at 1:1
    poly(outline(), w=0.9)
    cw, ch, cy = WIN
    poly(rrect(cw, ch, 2.0, 0, cy), w=0.7)
    poly(plus(DP_ARM, DP_LEN, -ABXY_X, CLUSTER_Y), w=0.7)
    for bx, by in buttons():
        circ(bx, by, BORE_R, w=0.7)
    for sx in (-SPK_X, SPK_X):
        poly(rrect(SPK[0][0], SPK[0][1], SPK[0][2], sx, SPK[1]), w=0.7)
        for s in grille(sx, SPK[1])[0]:
            poly(s, w=0.5)
    for ex in (-ENC_X, ENC_X):
        circ(ex, 0, BUSH_D / 2 + 0.05, w=0.7)
        circ(ex, 0, KNOB_D / 2, GREY, 0.45, (3, 2))
        circ(ex, 0, math.hypot(*BODY) / 2, FAINT, 0.4, (1, 2))
    # module reference: outline, glass, corner holes (all behind the plate)
    mw, mh = MODULE
    poly(rrect(mw, mh, 1.0, 0, cy), FAINT, w=0.4, dash=(4, 2))
    for hx, hy in HOLES:
        circ(hx, hy, HOLE_D / 2, GREY, 0.4, (2, 1.5))
        circ(hx, hy, HOLE_D / 2 + SEAT, ACC, 0.4, (2, 1.5))
    t(mw / 2 - 1.5, cy + mh / 2 + 2.2, "CYD board %.2f x %.2f (behind)" % MODULE, 5.6, "r", GREY)
    t(-mw / 2 + 1.5, cy + mh / 2 + 2.2, "antenna strip -> left", 5.6, "l", GREY)

    # ---------------- dimensions, all placed outside the outline
    dim(-W_SOLVED / 2, -A.H / 2, W_SOLVED / 2, -A.H / 2, "%.1f  overall" % W_SOLVED, -9)
    dim(-W_SOLVED / 2, -A.H / 2, -W_SOLVED / 2, A.H / 2, "61.0", -10, vert=True)
    dim(-ENC_X, 0, ENC_X, 0, "%.2f  knob c/c" % (2 * ENC_X), 38)
    dim(-SPK_X, SPK[1] + SPK[0][1] / 2, SPK_X, SPK[1] + SPK[0][1] / 2,
        "%.0f  speaker c/c" % (2 * SPK_X), 46)
    dim(-cw / 2, cy + ch / 2, cw / 2, cy + ch / 2, "%.1f  window" % cw, 6)
    dim(ABXY_X - AB_H / 2, -11.0, ABXY_X + AB_H / 2, -11.0, "%.1f  Y-A c/c" % AB_H, -27)
    t(-ABXY_X - 15, 4.0, "d-pad %.1f cross · %.1f arm" % (DP_LEN, DP_ARM), 5.8, "r", GREY)
    t(ENC_X - 12, -13.5, "Ø19 knob · 1.50 wall", 5.8, "c", GREY)
    t(0, -26.0, "corner holes ±39.2 / ±20.3, Ø%.1f + %.1f seat" % (HOLE_D, SEAT), 5.8, "c", GREY)

    # ---------------- annotation block
    bx, by = 268, 262
    ta(bx, by, "ESPER — FACE, 1:1", 13, "l")
    ta(bx, by - 5.2, "built from the measured donor and the CYD's own footprint", 7, "l", GREY)
    y = by - 14
    ta(bx, y, "DERIVED, IN THIS ORDER", 7.6, "l"); y -= 5.4
    for line in (
        "donor 143 x 61, ends R30.5, shoulder 32 long / 50 gap",
        "diamond measured: X-B 22 by Y-A 28 c/c, perimeter 17.80",
        "cluster at (±%.2f, %.1f) — donor's 2 mm above centre" % (ABXY_X, CLUSTER_Y),
        "bores clear module edge %.3f + 1.5 → A bore ends 82.83" % MOD_EDGE,
        "Ø19 knob outboard, button line: needs 1.5 bore, 1.5 wall",
        "solved W %.2f, carried %.1f, knob at ±%.2f" % (W_SOLVED, A.W, ENC_X),
        "speakers ±%.0f / +%.1f, symmetric, no vertical move" % (SPK_X, SPK[1]),
    ):
        ta(bx + 2, y, line, 6.6, "l", GREY); y -= 4.3

    y -= 3
    ta(bx, y, "CUTOUTS ON THIS PLATE", 7.6, "l"); y -= 4.2
    hdr = ("x", "y", "size")
    ta(bx + 2, y, "feature", 6.2, "l", GREY)
    ta(bx + 88, y, "x", 6.2, "c", GREY); t(bx + 108, y, "y", 6.2, "c", GREY)
    ta(bx + 132, y, "size", 6.2, "r", GREY); y -= 3.4
    rows = [("screen window", 0.0, cy, "%.1f x %.1f r2.0" % (cw, ch)),
            ("d-pad cross", -ABXY_X, CLUSTER_Y, "%.1f arm / %.1f" % (DP_ARM, DP_LEN))]
    for n, (bxx, byy) in zip(("X", "A", "Y", "B"), buttons()):
        rows.append(("bore %s" % n, bxx, byy, "Ø%.2f" % BOD))
    for s, sx in (("L", -SPK_X), ("R", SPK_X)):
        rows.append(("speaker %s pill" % s, sx, SPK[1], "10.0 x 15.0 r5"))
        rows.append(("grille %s, %d slots" % (s, SLOT[4]), sx, SPK[1], "%.2f x %.1f @%.0f°" % (SLOT[0], SLOT[1], SLOT[2])))
    for s, ex in (("L", -ENC_X), ("R", ENC_X)):
        rows.append(("encoder %s bore" % s, ex, 0.0, "Ø%.2f (M7)" % (BUSH_D + 0.1)))
    for name, x, yy, sz in rows:
        ta(bx + 2, y, name, 6.4, "l")
        ta(bx + 88, y, "%+.2f" % x, 6.4, "c")
        ta(bx + 108, y, "%+.2f" % yy, 6.4, "c")
        ta(bx + 132, y, sz, 6.4, "r")
        y -= 3.9

    # ---------------- scored
    y -= 2
    ta(bx, y, "SCORED", 7.6, "l"); y -= 4.0
    bad = 0
    for r in score():
        if not r["ok"]: bad += 1
        ta(bx + 2, y, r["what"], 6.0, "l", INK if r["ok"] else ACC)
        ta(bx + 118, y, "%.2f" % r["mm"], 6.0, "r", INK if r["ok"] else ACC)
        ta(bx + 126, y, "≥%.1f" % r["need"], 6.0, "r", GREY)
        y -= 3.5
    ta(bx, y - 2, "%d checks, %d failing" % (len(score()), bad), 7, "l", ACC if bad else INK)
    ta(bx, y - 7, "solved %.2f to carried %.1f: a 0.1 mm vector, surplus to the wall" % (W_SOLVED, A.W), 6, "l", GREY)

    # ---------------- footer
    ta(20, 16, "14 ga 304 (0.075 in, 1.905) — the plate thickness is the sheet, not a wall.", 7.4, "l", GREY)
    ta(20, 11, "Print at 100% on A3 (or Letter split at the centreline) to judge the feel; "
              "this drawing is true 1:1.", 7.4, "l", GREY)
    ta(400, 16, "docs/22-device-rules.md governs every number here.", 7.4, "r", GREY)
    ta(400, 11, "face.py — generated, not hand-drawn", 7.4, "r", GREY)
    c.showPage(); c.save()
    return path


def main():
    verify_model()
    dxf = write_dxf()
    pdf = sheet()
    print(json.dumps({"face": pdf, "dxf": dxf, "w_solved": round(W_SOLVED, 2), "w_carried": A.W,
                      "enc_x": round(ENC_X, 2), "abxy_x": round(ABXY_X, 2),
                      "checks": score(), "clean": all(r["ok"] for r in score())}, indent=1))


if __name__ == "__main__":
    main()
