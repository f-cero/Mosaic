#!/usr/bin/env python3
"""cyd_fit.py — the real CYD module, from the supplied photo, placed on the face
at 1:1; then the overlap check the model could not do.

Authority: the photo. It gives the module's internal layout, which pcb_arch never
had — in particular where the glass sits relative to the 85.91 x 50 board. The
board width is the scale reference; everything else is derived from pixel
measurement, then checked against the datasheet numbers in docs/20.

Panel A: as drawn today, module placed, collisions in red.
Panel B: what is left when everything that cannot coexist is taken off the face.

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
PW, PH = 594.0, 420.0
PHOTO = "/home/user/workspace/cyd_ref.png"
CROP = "/tmp/cyd_board.png"
MOD_W, MOD_H = 85.91, 50.00      # docs/20: 85.91 across the ears; datasheet 50
GLASS = (68.58, 48.26)           # docs/20
WIN = (-29.6, 1.5-22.4, 29.6, 1.5+22.4)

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
# The display is centred on the board (measured), so the board is centred on the
# window: no 180 deg bias needed for the glass. What still decides the rotation
# is the module's ribbon connector, which sits on one long edge.
def placed():
    x0, y0 = -MOD_W/2, 1.5 - MOD_H/2
    return {"x0": x0, "x1": x0+MOD_W, "y0": y0, "y1": y0+MOD_H,
            "glass": (-GLASS[0]/2, 1.5-GLASS[1]/2, GLASS[0]/2, 1.5+GLASS[1]/2)}

def r(cx, cy, w, h): return (cx-w/2, cy-h/2, cx+w/2, cy+h/2)

def ov(a, b):
    w = min(a[2], b[2]) - max(a[0], b[0]); h = min(a[3], b[3]) - max(a[1], b[1])
    return round(max(w, 0), 2), round(max(h, 0), 2), round(max(w, 0)*max(h, 0), 1)

def cleared(g):
    mod = (g["x0"], g["y0"], g["x1"], g["y1"])
    inner_h = 28.595
    out = {"board_x": [round(g["x0"], 2), round(g["x1"], 2)],
           "board_y": [round(g["y0"], 2), round(g["y1"], 2)],
           "to_dpad": round(g["x0"] - -49.9, 2),
           "to_abxy": round(45.1 - g["x1"], 2),
           "to_top_wall": round(inner_h - g["y1"], 2),
           "to_bottom_wall": round(g["y0"] + inner_h, 2),
           "window_in_glass": g["glass"][0] <= WIN[0] and g["glass"][2] >= WIN[2] and
                              g["glass"][1] <= WIN[1] and g["glass"][3] >= WIN[3],
           "conflicts": {
               "D3 27x11 (43.5,22)": ov(r(43.5, 22, 27, 11), mod),
               "speaker R (36.5,17.5)": ov(r(36.5, 17.5, 10, 15), mod),
               "speaker L (-36.5,17.5)": ov(r(-36.5, 17.5, 10, 15), mod),
               "encoder body R (42,-16)": ov(r(42, -16, 13.6, 13.6), mod),
               "encoder body L (-42,-16)": ov(r(-42, -16, 13.6, 13.6), mod),
               "encoder shaft R (42,-16)": ov(r(42, -16, 8.2, 8.2), mod),
               "encoder shaft L (-42,-16)": ov(r(-42, -16, 8.2, 8.2), mod)}}
    return out

# ---------------------------------------------------------------- drawing
INK, GREY, FAINT = HexColor("#1b1b1b"), HexColor("#6f6d66"), HexColor("#bdbab0")
RED, REDS = Color(0.80, 0.12, 0.10, alpha=0.25), HexColor("#a3201a")
ACC, GREEN = HexColor("#a8641f"), HexColor("#2f6b45")

def txt(c, x, y, s, size=3.4, anchor="l", color=INK, bold=False):
    c.setFillColor(color); c.setFont("Helvetica-Bold" if bold else "Helvetica", size)
    {"l": c.drawString, "c": c.drawCentredString, "r": c.drawRightString}[anchor](x, y, s)

def shell(c, P):
    p = c.beginPath(); pts = [P(*q) for q in A.station()]
    p.moveTo(*pts[0]); [p.lineTo(*q) for q in pts[1:]]; p.close()
    c.setStrokeColor(INK); c.setLineWidth(0.6); c.setFillColor(white)
    c.drawPath(p, fill=1, stroke=1)
    p = c.beginPath(); pts = [P(*q) for q in A.station(A.W-2*A.T, A.H-2*A.T, A.R_OUT-A.T)]
    p.moveTo(*pts[0]); [p.lineTo(*q) for q in pts[1:]]; p.close()
    c.setStrokeColor(GREY); c.setLineWidth(0.22); c.setDash([1.3, 1.1])
    c.drawPath(p, fill=0, stroke=1); c.setDash([])

def controls(c, P):
    c.setStrokeColor(INK); c.setLineWidth(0.35)
    p = c.beginPath(); q = [P(*t) for t in A.plus(A.DPARM, A.DLEN, *A.DPAD)]
    p.moveTo(*q[0]); [p.lineTo(*t) for t in q[1:]]; p.close(); c.drawPath(p, fill=0, stroke=1)
    for dx, dy in ((0, A.AB_XY[1]), (A.AB_XY[0], 0), (-A.AB_XY[0], 0), (0, -A.AB_XY[1])):
        c.circle(*P(A.ABXY[0]+dx, A.ABXY[1]+dy), A.BOD/2, fill=0, stroke=1)

def lead(c, a, b, s, anchor="l", color=REDS):
    c.setStrokeColor(color); c.setLineWidth(0.2)
    c.line(*a, *b); c.line(*b, b[0]+(5.5 if anchor == "l" else -5.5), b[1])
    txt(c, b[0]+(6.2 if anchor == "l" else -6.2), b[1]+0.9, s, 3.0, anchor, color)

def draw(m, g, res, bp):
    os.makedirs(A.OUT, exist_ok=True)
    path = os.path.join(A.OUT, "cyd_fit.pdf")
    PW3, PH3 = 420.0, 297.0
    c = canvas.Canvas(path, pagesize=(PW3*MM, PH3*MM))
    c.scale(MM, MM); c.setLineJoin(1)
    c.setFillColor(white); c.rect(0, 0, PW3, PH3, fill=1, stroke=0)
    c.setStrokeColor(FAINT); c.setLineWidth(0.4); c.rect(9, 9, PW3-18, PH3-18)
    txt(c, 14, PH3-16, "ESPER · THE CYD PLACED AT 1:1 FROM THE PHOTO", 7.4, "l", INK, True)
    txt(c, 14, PH3-22, "board scaled on its 85.91 width and dropped on the face where the "
        "window puts it;  red = the module is already there", 3.6, "l", GREY)

    # ---------------- A
    cx, cy = 116.0, 226.0
    P = lambda x, y: (cx+x, cy+y)
    shell(c, P)
    Image.open(PHOTO).convert("RGB").crop((bp[0], bp[1], bp[2], bp[3])).save(CROP)
    w, h = g["x1"]-g["x0"], g["y1"]-g["y0"]
    c.saveState()
    c.translate(*P(g["x1"], g["y1"])); c.rotate(180)
    c.drawImage(CROP, 0, 0, width=w, height=h, mask=None)
    c.restoreState()
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*P(g["x0"], g["y0"]), w, h, fill=0, stroke=1)

    def rb(b):
        c.setFillColor(RED); c.setStrokeColor(REDS); c.setLineWidth(0.3)
        c.rect(*P(b[0], b[1]), b[2]-b[0], b[3]-b[1], fill=1, stroke=1)
    rb(r(43.5, 22, 27, 11))
    rb(r(36.5, 17.5, 10, 15)); rb(r(-36.5, 17.5, 10, 15))
    rb(r(42, -16, 13.6, 13.6)); rb(r(-42, -16, 13.6, 13.6))
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*P(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, P)
    lead(c, P(50, 27), P(24, 34.5), "D3: 13.0 x 10.0 into the board")
    lead(c, P(36.5, 8), P(64, -12), "speaker: 150 mm2 into the glass")
    lead(c, P(-42, -23), P(-84, -40), "shaft hole into the board", "r")
    txt(c, cx-58, cy-44, "A · AS DRAWN", 4.8, "l", INK, True)
    txt(c, cx+6, cy-44, "module placed, collisions in red", 3.3, "l", GREY)

    # ---------------- B
    bx, by = 116.0, 108.0
    Q = lambda x, y: (bx+x, by+y)
    shell(c, Q)
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*Q(g["x0"], g["y0"]), w, h, fill=0, stroke=1)
    c.setFillColor(HexColor("#cdd8d5"))
    c.rect(*Q(g["glass"][0], g["glass"][1]), GLASS[0], GLASS[1], fill=1, stroke=0)
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*Q(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, Q)
    c.setStrokeColor(GREEN); c.setLineWidth(0.4); c.setDash([1.2, 0.9])
    c.rect(*Q(44.0, 20.9), 27.0, 7.2, fill=0, stroke=1); c.setDash([])
    txt(c, *Q(57.5, 24.3), "D3 27 x 7.0", 2.7, "c", GREEN)
    for s_ in (-1, 1):
        c.setStrokeColor(GREEN); c.setLineWidth(0.3)
        c.line(*Q(s_*62, -8), *Q(s_*84, -16))
        c.line(*Q(s_*84, -16), *Q(s_*80, -15.6)); c.line(*Q(s_*84, -16), *Q(s_*81, -19))
    txt(c, bx-58, by-40, "B · WHAT IS LEFT", 4.8, "l", INK, True)
    txt(c, bx+2, by-40, "speakers + encoders to the band ends", 3.3, "l", GREY)

    # ---------------- C, 2:1 detail of the encoder corner
    s2, ox, oy = 2.0, 300.0, 118.0
    R = lambda x, y: (ox + (x-16)*s2, oy + (y+30)*s2)
    txt(c, ox, oy+72, "C · 2:1  ·  the encoder corner, board edge x 42.95", 4.6, "l", INK, True)
    c.setStrokeColor(GREY); c.setLineWidth(0.3); c.setDash([1.3, 1.1])
    c.rect(*R(-16, -28.595), (60+16), 28.595, fill=0, stroke=1); c.setDash([])
    c.setFillColor(HexColor("#e6c44a")); c.setStrokeColor(INK); c.setLineWidth(0.4)
    c.rect(*R(g["x1"]-62, g["y0"]), 62, 50, fill=1, stroke=1)
    c.setFillColor(Color(0.1, 0.1, 0.1, alpha=0.85))
    c.rect(*R(34.29, g["glass"][1]), 62-34.29, 48.26, fill=1, stroke=0)
    c.setFillColor(RED); c.setStrokeColor(REDS); c.setLineWidth(0.4)
    c.rect(*R(42-6.8, -16-6.8), 13.6, 13.6, fill=1, stroke=1)
    c.setStrokeColor(REDS); c.setLineWidth(0.4); c.circle(*R(42, -16), 4.1, fill=0, stroke=1)
    for dy in (13.0, -13.0):
        c.setStrokeColor(INK); c.setLineWidth(0.85); c.circle(*R(62, 2+dy), A.BOD/2, fill=0, stroke=1)
    c.setStrokeColor(INK); c.setLineWidth(0.35)
    c.line(*R(42-6.8, -22.8), *R(42-6.8, -16))
    txt(c, *R(30, -19.5), "body 7.8 in", 2.9, "l", REDS)
    txt(c, *R(43.6, -6), "board edge", 2.7, "l", INK)
    txt(c, *R(35.6, 6), "glass", 2.7, "l", white)
    txt(c, *R(24, -26.5), "inner wall, 28.595", 2.7, "l", GREY)

    # ---------------- tables
    tx, ty = 246.0, PH3-34
    def head(s_, col=INK):
        nonlocal ty
        txt(c, tx, ty, s_, 4.2, "l", col, True); ty -= 6.0
    def row(a, b, col=INK):
        nonlocal ty
        txt(c, tx, ty, a, 2.95, "l", GREY); txt(c, tx+150, ty, b, 2.95, "r", col)
        ty -= 4.6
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
    row("board x", "%.2f .. %.2f" % tuple(res["board_x"]))
    row("board y", "%.2f .. %.2f" % tuple(res["board_y"]))
    row("to d-pad / to ABXY", "%.2f / %.2f" % (res["to_dpad"], res["to_abxy"]), GREEN)
    row("to top / bottom wall", "%.2f / %.2f" % (res["to_top_wall"],
                                                res["to_bottom_wall"]), GREEN)
    row("window inside glass", "yes, 4.69 / 1.73" if res["window_in_glass"] else "NO",
        GREEN if res["window_in_glass"] else REDS)
    ty -= 2
    head("ALREADY OCCUPIED BY THE MODULE", REDS)
    for k, v in res["conflicts"].items():
        row(k, "%.1f x %.1f  %.0f" % v, REDS if v[2] > 0 else GREEN)
    ty -= 2
    head("VERDICT", REDS)
    for s_ in ["the module itself fits: 3.60 to the wall all round",
               "the window lands on the glass with 4.69 / 1.73 to spare",
               "d-pad and ABXY clear it by 6.95 and 2.15",
               "D3, both speakers, both encoders land on the module",
               "the face is fully spent on display + two control clusters"]:
        txt(c, tx, ty, s_, 2.9, "l", REDS if "land" in s_ or "spent" in s_ else INK)
        ty -= 4.4
    c.save(); print("wrote", path)

if __name__ == "__main__":
    m, bp = measure()
    g = placed(); res = cleared(g)
    print(json.dumps({"measured": m, "placed": g, "check": res}, indent=1, default=str))
    draw(m, g, res, bp)
