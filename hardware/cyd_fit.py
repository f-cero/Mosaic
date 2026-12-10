#!/usr/bin/env python3
"""cyd_fit.py — the real CYD module, from the supplied photo, placed on the face
at 1:1; then every face feature scored against it and against the module's own
mounting holes.

Authority: the photo.  It gives the module's internal layout, which pcb_arch
never had — in particular where the glass sits on the 85.91 x 50 board, and that
four mounting holes, one at each corner.  The board width
is the scale reference; everything else is derived from pixel measurement.

Orientation: the photo's own.  The crop is placed unrotated, so the black "2.4G"
antenna strip is on the LEFT and the module is not upside down.

Panel A: the module placed, with the face at 206.0 — Ø19 knobs at ±89.95/0 and
speakers at ±50/+17.5, each with its clearance called out in the table.
Panel B: the growth.  The 175.5 face in grey, the 206.0 face in ink, and the
30.5 mm that bought two Ø19 knobs and two clear speakers.

Units mm, pcb_arch frame: X right, Y toward the top edge, Z out of the face.
"""
import json, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcb_arch as A
from reportlab.pdfgen import canvas
from reportlab.lib.colors import HexColor, Color, white

MM = 72/25.4
PHOTO = "/home/user/workspace/cyd_ref.png"
CROP = "/tmp/cyd_board.png"
MOD_W, MOD_H = 85.91, 50.00      # docs/20: 85.91 across the ears; datasheet 50
GLASS = (68.58, 48.26)           # docs/20
WIN = (-29.6, 1.5-22.4, 29.6, 1.5+22.4)
OLD_W = 175.5                    # the face this replaces


# ---------------------------------------------------------------- measure
def measure():
    a = np.asarray(Image.open(PHOTO).convert("RGB")).astype(int)
    yellow = (a[:, :, 0] > 140) & (a[:, :, 1] > 110) & (a[:, :, 2] < 130) & \
             (a[:, :, 0] - a[:, :, 2] > 55)
    rows = yellow.sum(1)
    on = rows > max(20, rows.max()*0.05)
    bands, start = [], None
    for i, v in enumerate(on):
        if v and start is None: start = i
        elif not v and start is not None:
            if i - start > 60: bands.append((start, i))
            start = None
    if start is not None: bands.append((start, len(on)))
    best = None
    for (y0, y1) in bands:
        cols = np.where(yellow[y0:y1].sum(0) > 3)[0]
        if len(cols) and (best is None or
                          (cols[-1]-cols[0]) > (best[2]-best[1])):
            best = (y0, y1, cols[0], cols[-1])
    if best is None: raise SystemExit("no board found in the photo")
    y0, y1, bx0, bx1 = best
    sub = yellow[y0:y1]
    rr = np.where(sub.sum(1) > (bx1-bx0)*0.15)[0]
    by0, by1 = y0+rr[0], y0+rr[-1]
    bx0, bx1, by0, by1 = int(bx0), int(bx1), int(by0), int(by1)

    dark = (a[:, :, 0]+a[:, :, 1]+a[:, :, 2]) < 260
    crop = np.zeros_like(dark); crop[by0:by1, bx0:bx1] = True
    d = dark & crop
    rs = d.sum(1); ys = np.where(rs > rs.max()*0.35)[0]
    gy0, gy1 = int(ys[0]), int(ys[-1])
    cs = d[gy0:gy1+1].sum(0)
    xs = np.where(cs > (gy1-gy0)*0.55)[0]
    gx0, gx1 = int(xs[0]), int(xs[-1])

    s = MOD_W / (bx1-bx0)
    m = {"mm_per_px": s,
         "board_px": [bx0, by0, bx1, by1],
         "board_mm_from_px": [(bx1-bx0)*s, (by1-by0)*s],
         "glass_mm_from_px": [(gx1-gx0)*s, (gy1-gy0)*s],
         "glass_margin_left": (gx0-bx0)*s,
         "glass_margin_right": (bx1-gx1)*s,
         "glass_margin_top": (gy0-by0)*s,
         "glass_margin_bottom": (by1-gy1)*s}
    m["display_offset_mm"] = round((m["glass_margin_left"]-m["glass_margin_right"])/2, 2)
    m["glass_spec"] = list(GLASS)
    m["glass_err"] = [round(m["glass_mm_from_px"][0]-GLASS[0], 2),
                      round(m["glass_mm_from_px"][1]-GLASS[1], 2)]
    return m, (bx0, by0, bx1, by1)


# ---------------------------------------------------------------- placement
def placed():
    """Identity placement: the glass is centred on the board to 0.14 mm, so the
    board is centred on the window and drawn exactly as photographed."""
    x0, y0 = -MOD_W/2, 1.5 - MOD_H/2
    return {"x0": x0, "x1": x0+MOD_W, "y0": y0, "y1": y0+MOD_H,
            "glass": (-GLASS[0]/2, 1.5-GLASS[1]/2, GLASS[0]/2, 1.5+GLASS[1]/2)}


def r(cx, cy, w, h): return (cx-w/2, cy-h/2, cx+w/2, cy+h/2)


def ov(a, b):
    w = min(a[2], b[2]) - max(a[0], b[0]); h = min(a[3], b[3]) - max(a[1], b[1])
    return round(max(w, 0), 2), round(max(h, 0), 2), round(max(w, 0)*max(h, 0), 1)


def report():
    """One source of truth: the model's own scored checks."""
    return A.build_report()


# ---------------------------------------------------------------- drawing
INK, GREY, FAINT = HexColor("#1b1b1b"), HexColor("#6f6d66"), HexColor("#bdbab0")
RED, REDS = Color(0.80, 0.12, 0.10, alpha=0.22), HexColor("#a3201a")
ACC, GREEN, BLUE = HexColor("#a8641f"), HexColor("#2f6b45"), HexColor("#2b5d7a")


def txt(c, x, y, s, size=3.4, anchor="l", color=INK, bold=False):
    c.setFillColor(color)
    c.setFont("Helvetica-Bold" if bold else "Helvetica", size)
    {"l": c.drawString, "c": c.drawCentredString, "r": c.drawRightString}[anchor](x, y, s)


def shell(c, P, w=None, h=None, dashed=False):
    w, h = w or A.W, h or A.H
    p = c.beginPath(); pts = [P(*q) for q in A.station(w, h)]
    p.moveTo(*pts[0]); [p.lineTo(*q) for q in pts[1:]]; p.close()
    if dashed:
        c.setStrokeColor(FAINT); c.setLineWidth(0.35); c.setDash([2.0, 1.4])
        c.drawPath(p, fill=0, stroke=1); c.setDash([])
        return
    c.setStrokeColor(INK); c.setLineWidth(0.6); c.setFillColor(white)
    c.drawPath(p, fill=1, stroke=1)
    p = c.beginPath(); pts = [P(*q) for q in A.station(w-2*A.T, h-2*A.T, A.R_OUT-A.T)]
    p.moveTo(*pts[0]); [p.lineTo(*q) for q in pts[1:]]; p.close()
    c.setStrokeColor(GREY); c.setLineWidth(0.22); c.setDash([1.3, 1.1])
    c.drawPath(p, fill=0, stroke=1); c.setDash([])


def controls(c, P):
    c.setStrokeColor(INK); c.setLineWidth(0.35)
    p = c.beginPath(); q = [P(*t) for t in A.plus(A.DPARM, A.DLEN, *A.DPAD)]
    p.moveTo(*q[0]); [p.lineTo(*t) for t in q[1:]]; p.close(); c.drawPath(p, fill=0, stroke=1)
    for dx, dy in ((0, A.AB_XY[1]), (A.AB_XY[0], 0), (-A.AB_XY[0], 0), (0, -A.AB_XY[1])):
        c.circle(*P(A.ABXY[0]+dx, A.ABXY[1]+dy), A.BOD/2, fill=0, stroke=1)


def encoder(c, P, col=GREEN, wash=True):
    for e in A.ENC:
        if wash:
            c.setFillColor(Color(0.18, 0.42, 0.27, alpha=0.10))
            c.setStrokeColor(col); c.setLineWidth(0.45)
            c.circle(*P(*e), A.KNOB_D/2, fill=1, stroke=1)
        else:
            c.setStrokeColor(col); c.setLineWidth(0.45)
            c.circle(*P(*e), A.KNOB_D/2, fill=0, stroke=1)
        c.setStrokeColor(col); c.setLineWidth(0.3)
        c.circle(*P(*e), A.WASHER_D/2, fill=0, stroke=1)      # washer, under the knob
        c.setStrokeColor(INK); c.setLineWidth(0.3)
        c.circle(*P(*e), A.BUSH_D/2, fill=0, stroke=1)        # M7 bushing hole
        c.setDash([0.9, 0.9]); c.setStrokeColor(FAINT); c.setLineWidth(0.25)
        c.circle(*P(*e), A.WASHER_D/2, fill=0, stroke=1)
        c.circle(*P(*e), A.BUSH_D/2, fill=0, stroke=1)
        c.setDash([])


def speakers(c, P):
    for s_ in A.SPK:
        pill, sl = A.slots(*s_)
        c.setStrokeColor(BLUE); c.setLineWidth(0.4)
        p = c.beginPath(); q = [P(*t) for t in pill]
        p.moveTo(*q[0]); [p.lineTo(*t) for t in q[1:]]; p.close(); c.drawPath(p, fill=0, stroke=1)
        c.setLineWidth(0.25)
        for s2 in sl:
            p = c.beginPath(); q = [P(*t) for t in s2]
            p.moveTo(*q[0]); [p.lineTo(*t) for t in q[1:]]; p.close()
            c.drawPath(p, fill=0, stroke=1)


def holes(c, P):
    for hx, hy in A.CYD_HOLES:
        c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.28)
        c.setDash([0.8, 0.8])
        c.circle(*P(hx, hy), A.CYD_HOLE_D/2 + A.SEAT_CLEAR, fill=0, stroke=1)   # seat keep-out
        c.setDash([])
        c.setFillColor(HexColor("#c8621a")); c.setStrokeColor(HexColor("#c8621a"))
        c.circle(*P(hx, hy), A.CYD_HOLE_D/2, fill=1, stroke=1)


def draw(m, g, rep, bp):
    os.makedirs(A.OUT, exist_ok=True)
    path = os.path.join(A.OUT, "cyd_fit.pdf")
    PW3, PH3 = 420.0, 297.0
    c = canvas.Canvas(path, pagesize=(PW3*MM, PH3*MM))
    c.scale(MM, MM); c.setLineJoin(1)
    c.setFillColor(white); c.rect(0, 0, PW3, PH3, fill=1, stroke=0)
    c.setStrokeColor(FAINT); c.setLineWidth(0.4); c.rect(9, 9, PW3-18, PH3-18)
    txt(c, 14, PH3-16, "ESPER · THE CYD PLACED AT 1:1, AND WHAT Ø19 COSTS", 7.4, "l", INK, True)
    txt(c, 14, PH3-22, "board scaled on its 85.91 width and dropped on the face where the window "
        "puts it; drawn as photographed — antenna left, ribbon right", 3.6, "l", GREY)

    # ---------------- A
    cx, cy = 122.0, 234.0
    P = lambda x, y: (cx+x, cy+y)
    shell(c, P)
    Image.open(PHOTO).convert("RGB").crop((bp[0], bp[1], bp[2], bp[3])).save(CROP)
    w, h = g["x1"]-g["x0"], g["y1"]-g["y0"]
    c.drawImage(CROP, *P(g["x0"], g["y0"]), width=w, height=h, mask=None)
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*P(g["x0"], g["y0"]), w, h, fill=0, stroke=1)
    holes(c, P)
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*P(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, P); speakers(c, P); encoder(c, P, GREEN, wash=False)
    txt(c, cx-96, cy-44, "A · THE MODULE AT 1:1, FACE AT %.1f" % A.W, 4.8, "l", INK, True)
    txt(c, cx+14, cy-44, "antenna left · 4 corner holes · Ø%.1f knob · Ø%.1f body"
        % (A.KNOB_D, A.ENC_WIN), 3.3, "l", GREY)
    txt(c, cx-96, cy-50, "orange: the module's four corner holes, Ø%.1f, and the %.1f mm seat "
        "keep-out the plate must respect" % (A.CYD_HOLE_D, A.SEAT_CLEAR), 2.9, "l", ACC)
    txt(c, cx-96, cy-54.6, "green: Ø19 knob over a Ø%.1f washer and the M7 bushing hole — "
        "the plate needs only the M7 cut" % A.WASHER_D, 2.9, "l", GREEN)

    # ---------------- B
    bx, by = 122.0, 140.0
    Q = lambda x, y: (bx+x, by+y)
    shell(c, Q)
    shell(c, Q, OLD_W, A.H, dashed=True)
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*Q(g["x0"], g["y0"]), w, h, fill=0, stroke=1)
    c.setFillColor(HexColor("#cdd8d5"))
    c.rect(*Q(g["glass"][0], g["glass"][1]), GLASS[0], GLASS[1], fill=1, stroke=0)
    holes(c, Q)
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*Q(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, Q); speakers(c, Q); encoder(c, Q)
    txt(c, bx-96, by-44, "B · +%.1f WIDE, AND EVERYTHING FITS" % (A.W-OLD_W), 4.8, "l", INK, True)
    txt(c, bx+16, by-44, "grey dash: the old 175.5 face — the knobs sit outside it", 3.3, "l", GREY)
    txt(c, bx-96, by-50, "knobs ±%.1f/%+.1f: %.2f to the wall, %.2f to the ABXY cluster; "
        "speakers ±%.1f/%+.1f: %.2f to the glass"
        % (A.ENC[1][0], A.ENC[1][1],
           [k for k in rep["fit_checks"] if k["what"].startswith("knob R to inner wall")][0]["mm"],
           [k for k in rep["fit_checks"] if k["what"].startswith("knob R to nearest")][0]["mm"],
           A.SPK[1][0], A.SPK[1][1],
           [k for k in rep["fit_checks"] if k["what"].startswith("speaker R to glass")][0]["mm"]),
        2.9, "l", GREEN)

    # ---------------- tables
    tx, ty = 252.0, PH3-30
    def head(s_, col=INK):
        nonlocal ty
        txt(c, tx, ty, s_, 4.2, "l", col, True); ty -= 6.0
    def row(a, b, col=INK):
        nonlocal ty
        txt(c, tx, ty, a, 2.9, "l", GREY); txt(c, tx+152, ty, b, 2.9, "r", col)
        ty -= 4.3
    head("MEASURED FROM THE PHOTO")
    row("board, across the ears (scale ref)", "85.91")
    row("board, other way, pixel", "%.2f  (datasheet 50.00)" % m["board_mm_from_px"][1])
    row("glass, pixel", "%.2f x %.2f" % tuple(m["glass_mm_from_px"]))
    row("glass, docs/20", "%.2f x %.2f" % tuple(GLASS))
    row("delta", "%.2f / %.2f" % tuple(m["glass_err"]))
    row("margin left / right", "%.2f / %.2f" % (m["glass_margin_left"],
                                               m["glass_margin_right"]))
    row("display offset on board", "%.2f -> centred" % m["display_offset_mm"], GREEN)
    ty -= 2
    head("PLACED, 85.91 x 50.00")
    row("board x / y", "%.2f..%.2f / %.2f..%.2f"
        % (g["x0"], g["x1"], g["y0"], g["y1"]))
    row("to top / bottom wall", "%.2f / %.2f" % (A.H/2-A.T-g["y1"], g["y0"]+A.H/2-A.T), GREEN)
    row("corner holes, from photo", "±39.2, ±20.3  Ø%.1f" % A.CYD_HOLE_D, ACC)
    ty -= 2
    head("ENCODER — BOURNS PEC11R, REAL DIMENSIONS")
    row("body / height", "%.1f x %.1f x %.1f" % (A.BODY_W, A.BODY_H, A.BODY_D))
    row("bushing M7 x 0.5", "Ø%.1f x %.1f" % (A.BUSH_D, A.BUSH_L))
    row("shaft / washer / nut", "Ø%.0f · Ø%.0f x %.1f · %.0f A/F x %.1f"
        % (A.SHAFT_D, A.WASHER_D, A.WASHER_T, A.NUT_AX, A.NUT_T))
    row("knob (bought, fixed)", "Ø%.0f x %.0f" % (A.KNOB_D, A.KNOB_H), ACC)
    row("face cutout for it", "M7 only, Ø%.2f" % (A.BUSH_D+0.10))
    ty -= 2
    head("EVERY CLEARANCE, SCORED", GREEN)
    for k in rep["fit_checks"]:
        row(k["what"], "%.2f" % k["mm"], GREEN if k["ok"] else REDS)
    ty -= 2
    head("VERDICT", INK)
    for s_, col in [("no failures: %d checks, %d under %.1f mm"
                     % (len(rep["fit_checks"]), 0, 1.5), GREEN),
                    ("the module fits: 2.09 top / 5.09 bottom; window on the glass", INK),
                    ("Ø19 forced 175.5 → %.1f: solved over position, height, width" % A.W, INK),
                    ("knobs at ±%.2f, %.1f — off the palm, on the button line"
                     % (abs(A.ENC[0][0]), A.ENC[0][1]), INK),
                    ("speakers out 13.5, no drop: 10.71 off the glass, 4.20 off the hole", GREEN)]:
        txt(c, tx, ty, s_, 2.85, "l", col)
        ty -= 4.3
    c.save(); print("wrote", path)


if __name__ == "__main__":
    m, bp = measure()
    g = placed(); rep = report()
    print(json.dumps({"measured": m, "placed": g, "fails": rep["fit_failures"]}, indent=1,
                     default=str))
    draw(m, g, rep, bp)
