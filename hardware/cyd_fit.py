#!/usr/bin/env python3
"""cyd_fit.py — the real CYD module, from the supplied photo, placed on the face
at 1:1; then the overlap check the model could not do.

Authority: the photo. It gives the module's internal layout, which pcb_arch never
had — in particular where the glass sits relative to the 85.91 x 50 board. The
board width is the scale reference; everything else is derived from pixel
measurement, then checked against the datasheet numbers in docs/20.

Orientation: the photo's own.  The board is drawn exactly as photographed, so
the black "2.4G" antenna strip is on the LEFT and the module is not upside down.

Panel A: as drawn today, module placed, collisions in red.
Panel B: the face with the encoders moved outboard and down, into the wings.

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
# Orientation is the photo's own: the crop is placed unrotated, so the "2.4G"
# antenna strip is on the left and the panel reads the right way up.  (An earlier
# revision rotated it 180 deg to compensate for a display offset that measurement
# shows does not exist — the glass is centred on the board to 0.14 mm — and that
# turned the whole module upside down.)
def placed():
    x0, y0 = -MOD_W/2, 1.5 - MOD_H/2
    return {"x0": x0, "x1": x0+MOD_W, "y0": y0, "y1": y0+MOD_H,
            "glass": (-GLASS[0]/2, 1.5-GLASS[1]/2, GLASS[0]/2, 1.5+GLASS[1]/2)}

def r(cx, cy, w, h): return (cx-w/2, cy-h/2, cx+w/2, cy+h/2)

def ov(a, b):
    w = min(a[2], b[2]) - max(a[0], b[0]); h = min(a[3], b[3]) - max(a[1], b[1])
    return round(max(w, 0), 2), round(max(h, 0), 2), round(max(w, 0)*max(h, 0), 1)

INNER_H = A.H/2 - A.T            # 28.595

def wall_clear(x, y, rad):
    """Room between a circle (x, y, rad) and the inner shell wall."""
    hw = A.W/2 - A.T - (A.R_OUT - A.T)
    r_ = A.R_OUT - A.T
    d = ((abs(x)-hw)**2 + y*y) ** 0.5 if abs(x) > hw else abs(y)
    return round(r_ - d - rad, 2)

def cleared(g):
    mod = (g["x0"], g["y0"], g["x1"], g["y1"])
    out = {"board_x": [round(g["x0"], 2), round(g["x1"], 2)],
           "board_y": [round(g["y0"], 2), round(g["y1"], 2)],
           "to_dpad": round(g["x0"] - -49.9, 2),
           "to_abxy": round(45.1 - g["x1"], 2),
           "to_top_wall": round(INNER_H - g["y1"], 2),
           "to_bottom_wall": round(g["y0"] + INNER_H, 2),
           "window_in_glass": g["glass"][0] <= WIN[0] and g["glass"][2] >= WIN[2] and
                              g["glass"][1] <= WIN[1] and g["glass"][3] >= WIN[3],
           "conflicts": {
               "speaker R (36.5, 17.5)": ov(r(36.5, 17.5, 10, 15), mod),
               "speaker L (-36.5, 17.5)": ov(r(-36.5, 17.5, 10, 15), mod)},
           "enc": {}}
    for e in A.ENC:
        tag = "R" if e[0] > 0 else "L"
        knob = r(e[0], e[1], A.KNOB_REC_D, A.KNOB_REC_D)
        out["enc"][tag] = {
            "pos": [round(e[0], 1), round(e[1], 1)],
            "to_board": round(min(abs(knob[0]), abs(knob[2])) - abs(g["x1"]), 2),
            "to_body_board": round(min(abs(e[0] - A.ENC_WIN/2), abs(e[0] + A.ENC_WIN/2))
                                   - abs(g["x1"]), 2),
            "to_wall": wall_clear(e[0], e[1], A.KNOB_REC_D/2),
            "to_wall_body": wall_clear(e[0], e[1], A.ENC_WIN/2),
            "to_abxy": round(((e[0]-A.ABXY[0])**2 + (e[1]-A.ABXY[1])**2) ** 0.5
                             - A.KNOB_REC_D/2 - A.BOD/2, 2),
            "over_module": ov(knob, mod)[2]}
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

def knobs(c, P, moved):
    for e in A.ENC:
        c.setStrokeColor(GREEN if moved else INK)
        c.setLineWidth(0.45 if moved else 0.35)
        c.setDash([1.4, 1.0] if moved else [])
        c.circle(*P(*e), A.KNOB_REC_D/2, fill=0, stroke=1)
        c.setDash([]); c.setLineWidth(0.3)
        c.circle(*P(*e), A.SHAFT_D/2, fill=0, stroke=1)

def marker(c, P, xy, n, col=REDS):
    x, y = P(*xy)
    c.setFillColor(white); c.setStrokeColor(col); c.setLineWidth(0.4)
    c.circle(x, y, 2.4, fill=1, stroke=1)
    txt(c, x, y-0.9, str(n), 2.6, "c", col, True)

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
        "window puts it;  drawn as photographed — antenna left, ribbon right", 3.6, "l", GREY)

    # ---------------- A
    cx, cy = 112.0, 234.0
    P = lambda x, y: (cx+x, cy+y)
    shell(c, P)
    Image.open(PHOTO).convert("RGB").crop((bp[0], bp[1], bp[2], bp[3])).save(CROP)
    w, h = g["x1"]-g["x0"], g["y1"]-g["y0"]
    c.drawImage(CROP, *P(g["x0"], g["y0"]), width=w, height=h, mask=None)
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*P(g["x0"], g["y0"]), w, h, fill=0, stroke=1)

    c.setFillColor(RED); c.setStrokeColor(REDS); c.setLineWidth(0.3)
    for s_ in A.SPK:
        c.rect(*P(s_[0]-A.SPK_W/2, s_[1]-A.SPK_H/2), A.SPK_W, A.SPK_H, fill=1, stroke=1)
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*P(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, P); knobs(c, P, False)
    marker(c, P, (36.5, 17.5), 1); marker(c, P, (A.ENC[1][0], A.ENC[1][1]), 2)
    txt(c, cx-86, cy-44, "A · AS PHOTOGRAPHED", 4.8, "l", INK, True)
    txt(c, cx+8, cy-44, "antenna left · 1:1 · collisions at today's positions", 3.3, "l", GREY)
    txt(c, cx-86, cy-50, "1  speaker: 41.9 mm² of the pill is over the glass — plan, not "
        "depth, so no thinner speaker helps", 3.0, "l", REDS)
    txt(c, cx-86, cy-54.6, "2  encoder: Ø19 knob + Ø13.6 body inside the board; "
        "shown at its new position, see B", 3.0, "l", REDS)

    # ---------------- B
    bx, by = 112.0, 140.0
    Q = lambda x, y: (bx+x, by+y)
    shell(c, Q)
    c.setStrokeColor(ACC); c.setLineWidth(0.45)
    c.rect(*Q(g["x0"], g["y0"]), w, h, fill=0, stroke=1)
    c.setFillColor(HexColor("#cdd8d5"))
    c.rect(*Q(g["glass"][0], g["glass"][1]), GLASS[0], GLASS[1], fill=1, stroke=0)
    c.setStrokeColor(HexColor("#c8621a")); c.setLineWidth(0.5)
    c.rect(*Q(WIN[0], WIN[1]), 59.2, 44.8, fill=0, stroke=1)
    controls(c, Q); knobs(c, Q, True)
    c.setStrokeColor(GREEN); c.setLineWidth(0.25); c.setDash([0.9, 0.8])
    for s_ in (-1, 1):
        c.line(*Q(s_*g["x1"], g["y0"]), *Q(s_*g["x1"], g["y1"]))
    c.setDash([])
    txt(c, bx-86, by-44, "B · ENCODERS IN THE WINGS", 4.8, "l", INK, True)
    e = res["enc"]["R"]
    txt(c, bx+8, by-44, "knob Ø%.0f at (%+.1f, %+.1f): %.2f off the board, %.2f off the wall"
        % (A.KNOB_REC_D, *e["pos"], e["to_board"], e["to_wall"]), 3.3, "l", GREY)
    txt(c, bx-86, by-49.6, "the module edge at ±%.2f is the line the knobs may not cross; "
        "each wing is 42.90 wide" % g["x1"], 2.9, "l", GREY)

    # ---------------- tables
    tx, ty = 248.0, PH3-34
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
    head("ENCODER, MOVED TO ±%.1f / %.1f" % tuple(res["enc"]["R"]["pos"]), GREEN)
    for tag in ("R", "L"):
        e = res["enc"][tag]
        row("%s: knob to board / to wall" % tag,
            "%.2f / %.2f" % (e["to_board"], e["to_wall"]),
            GREEN if min(e["to_board"], e["to_wall"]) > 0 else REDS)
        row("%s: body to board, knob to ABXY" % tag,
            "%.2f / %.2f" % (e["to_body_board"], e["to_abxy"]), GREEN)
    ty -= 2
    head("STILL ON THE MODULE", REDS)
    for k, v in res["conflicts"].items():
        row(k, "%.1f x %.1f  %.0f mm2" % v, REDS if v[2] > 0 else GREEN)
    ty -= 2
    head("VERDICT", INK)
    for s_, col in [("the module fits: 2.09 to the top wall, 5.09 to the bottom", INK),
                    ("the window lands on the glass with 4.69 / 1.73 to spare", INK),
                    ("d-pad and ABXY clear it by 6.95 and 2.15", INK),
                    ("both encoders clear it in plan, the wall and the ABXY cluster", GREEN),
                    ("the speakers still do not — that is a separate decision", REDS)]:
        txt(c, tx, ty, s_, 2.9, "l", col)
        ty -= 4.4

    # ---------------- notes
    nx, ny = 248.0, ty - 6
    txt(c, nx, ny, "WHAT MOVED, AND WHAT IS LEFT", 4.4, "l", INK, True)
    lines = [
        ("encoders", "x ±42.0 -> ±%.1f, y -16.0 -> %+.1f; knob Ø18 -> Ø%.0f."
         % (res["enc"]["R"]["pos"][0], res["enc"]["R"]["pos"][1], A.KNOB_D), INK),
        ("", "a Ø19 recess has NO legal position on this face — searched the", GREY),
        ("", "whole wing against module, d-pad, ABXY and wall: zero hits.", GREY),
        ("", "Ø%.0f recess now clears the board by %.2f, the wall by %.2f,"
         % (A.KNOB_REC_D, res["enc"]["R"]["to_board"], res["enc"]["R"]["to_wall"]), ACC),
        ("", "the ABXY cluster by %.2f; the Ø%.1f body by %.2f."
         % (res["enc"]["R"]["to_abxy"], A.ENC_WIN, res["enc"]["R"]["to_body_board"]), ACC),
        ("speakers", "unchanged: 41.9 mm² of each pill is still over the glass.", REDS),
        ("", "they need x >= 48.0; depth cannot save them.", GREY),
        ("face", "175.5 long, 85.91 module, 2 x 42.90 wings, donors fixed.", GREY),
    ]
    y = ny - 8
    for a, b, col in lines:
        if a:
            txt(c, nx, y, a, 3.1, "l", INK); txt(c, nx+26, y, b, 2.95, "l", col)
        else:
            txt(c, nx+26, y, b, 2.95, "l", col)
        y -= 5.0
    c.save(); print("wrote", path)

if __name__ == "__main__":
    m, bp = measure()
    g = placed(); res = cleared(g)
    print(json.dumps({"measured": m, "placed": g, "check": res}, indent=1, default=str))
    draw(m, g, res, bp)
