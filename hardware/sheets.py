#!/usr/bin/env python3
"""sheets.py — rev 3 drawing set, redrawn from scratch.

Orthographic, third angle, no isometric.  The face is at the TOP of every
section and the depth axis runs downward, because that is how the object is
held and looked at; the previous set had Z up, which drew the assembly from
the back and read upside down.  Every dimension comes from pcb_arch.
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from reportlab.pdfgen import canvas
from reportlab.lib.colors import HexColor, white
import pcb_arch as A

MM = 72/25.4
PW, PH = 594.0, 420.0
INK   = HexColor("#1b1b1b")
GREY  = HexColor("#6f6d66")
FAINT = HexColor("#bdbab0")
F_PLATE = HexColor("#eae8e1")
F_CYD   = HexColor("#cbd6d3")
F_SPC   = HexColor("#e6e1d2")
F_PCB   = HexColor("#4e7358")
F_MID   = HexColor("#d9d3c1")
F_BACK  = HexColor("#eceae3")
F_CART  = HexColor("#c9a64f")
F_BAT   = HexColor("#98a3b0")
F_DECK  = HexColor("#cfc3a4")
ACC = HexColor("#a8641f")

# ---------------------------------------------------------------- primitives
def poly(c, pts, fill=None, stroke=INK, lw=0.3, dash=None):
    p = c.beginPath(); p.moveTo(*pts[0])
    for q in pts[1:]:
        p.lineTo(*q)
    p.close()
    c.setLineWidth(lw)
    if dash: c.setDash(dash)
    c.setFillColor(fill if fill is not None else white)
    c.setStrokeColor(stroke)
    c.drawPath(p, fill=1, stroke=1)
    if dash: c.setDash([])

def hole(c, pts, lw=0.3):
    poly(c, pts, fill=white, stroke=INK, lw=lw)

def box(c, x, y, w, h, fill=None, lw=0.3, stroke=INK, dash=None):
    poly(c, [(x, y), (x+w, y), (x+w, y+h), (x, y+h)], fill, stroke, lw, dash)

def txt(c, x, y, s, size=2.4, anchor="l", color=INK, bold=False, rot=0):
    c.saveState(); c.translate(x, y); c.rotate(rot)
    c.setFillColor(color)
    c.setFont("Helvetica-Bold" if bold else "Helvetica", size)
    if anchor == "c": c.drawCentredString(0, 0, s)
    elif anchor == "r": c.drawRightString(0, 0, s)
    else: c.drawString(0, 0, s)
    c.restoreState()

def dimh(c, x1, x2, y, label=None, size=2.3, tick=1.3, above=True):
    c.setStrokeColor(GREY); c.setLineWidth(0.18)
    c.line(x1, y, x2, y)
    for x in (x1, x2):
        c.line(x, y-tick, x, y+tick)
    if label:
        txt(c, (x1+x2)/2, y + (0.9 if above else -2.0), label, size, "c", INK)

def dimv(c, y1, y2, x, label=None, size=2.3, tick=1.3, left=True):
    c.setStrokeColor(GREY); c.setLineWidth(0.18)
    c.line(x, y1, x, y2)
    for y in (y1, y2):
        c.line(x-tick, y, x+tick, y)
    if label:
        c.saveState(); c.translate(x - 1.0, (y1+y2)/2); c.rotate(90)
        txt(c, 0, 0, label, size, "c", INK); c.restoreState()

def leader(c, x1, y1, x2, y2, label, anchor="l", color=INK, size=2.4):
    c.setStrokeColor(color); c.setLineWidth(0.18)
    c.line(x1, y1, x2, y2)
    c.line(x2, y2, x2 + (6 if anchor == "l" else -6), y2)
    txt(c, x2 + (6.8 if anchor == "l" else -6.8), y2 + 0.9, label, size, anchor, color)

def sheettitle(c, title, sub, num):
    c.setFillColor(white); c.rect(0, 0, PW, PH, fill=1, stroke=0)
    c.setStrokeColor(FAINT); c.setLineWidth(0.35); c.rect(9, 9, PW-18, PH-18)
    txt(c, 14, PH-21, title, 8.4, "l", INK, True)
    txt(c, 14, PH-28, sub, 4.4, "l", GREY)
    txt(c, PW-14, 12.5, "MOSAIC · handheld · rev 3 · mm · third angle · 1:1 unless noted",
        3.6, "r", GREY)
    txt(c, PW-14, PH-21, "SHEET %d / 4" % num, 5.0, "r", GREY)

# ---------------------------------------------------------------- sheet 1
def sheet1(c):
    sheettitle(c, "FRONT VIEW  ·  the face, 1:1",
               "looking at the front of the device: top edge up, +X right, +Y up. "
               "Every opening is a real cut in the face plate.", 1)
    cx, cy, s = 200.0, 252.0, 1.0
    P = lambda x, y: (cx + x*s, cy + y*s)
    poly(c, [P(*p) for p in A.station()], F_PLATE, INK, 0.55)
    for cut in A.face_cutouts():
        hole(c, [P(*p) for p in cut], 0.3)
    # speaker slots: outline only, the pill is already white
    for (sx, sy) in A.SPK:
        pill, sl = A.slots(sx, sy)
        for q in sl:
            poly(c, [P(*p) for p in q], None, INK, 0.25)
    # top edge openings, hidden from the front
    box(c, *P(-A.CART_SLOT_W/2, 25.5), A.CART_SLOT_W*s, 5.0*s, None, 0.3, INK, [1.4, 1.0])
    c.setStrokeColor(ACC); c.setLineWidth(0.15)
    c.line(*P(29.0, 30.4), *P(30.0, 34.0))
    txt(c, *P(30.6, 33.6), "cart slot 57.6 x 8.4 through the top edge", 3.2, "l", ACC)
    for (u, v) in A.SS_TOP:
        poly(c, [P(u + A.SS_CAP/2*math.cos(t), 27.6 + A.SS_CAP/2*math.sin(t))
                 for t in [2*math.pi*i/32 for i in range(32)]], None, ACC, 0.35, [1.2, 0.9])
    poly(c, [P(A.PWR[0] + 1.6*math.cos(t), 27.6 + 1.6*math.sin(t))
             for t in [2*math.pi*i/32 for i in range(32)]], None, ACC, 0.35, [1.2, 0.9])

    # overall dimensions
    vy = P(0, -A.H/2)[1] - 12
    dimh(c, P(-A.W/2, 0)[0], P(A.W/2, 0)[0], vy, "%.1f" % A.W)
    dimv(c, P(0, -A.H/2)[1], P(0, A.H/2)[1], P(A.W/2, 0)[0] + 12, "%.1f" % A.H)

    # feature callouts
    leader(c, *P(0, 12), P(0, 12)[0]+58, P(0, 12)[1]+34,
           "display window 59.2 x 44.8  R2.0", "l")
    leader(c, *P(-62+8, 2+8), P(-62, 2)[0]-26, P(-62, 2)[1]-30,
           "d-pad: true plus, 7.80 arms, 24.20 across", "r")
    leader(c, *P(62+8, 2+8), P(70, 2)[0]+22, P(70, 2)[1]+38,
           "ABXY: 4 x 10.36", "l")
    leader(c, *P(-36.5, 24.5), P(-36.5, 24.5)[0]-18, P(0, 22)[1]+46,
           "speaker 10 x 15 R5", "r")
    leader(c, *P(42+9.5, -16), P(42, -16)[0]+24, P(0, -26)[1]-14,
           "knob: cbore 19.0 x 1.2, shaft 8.2", "l")
    leader(c, *P(-14, 27.5), P(-70, 22)[0]-2, P(0, 22)[1]+52,
           "power 3.2 through the top edge", "r")

    # notes
    nx, ny = 352, PH - 60
    txt(c, nx, ny, "CUTS IN THE FACE PLATE", 4.6, "l", INK, True)
    rows = [("lecture", ""),
            ("display window", "59.2 x 44.8  R2.0  at (0, 1.5)"),
            ("d-pad", "plus, 7.80 arms, 24.20 across, at (-62, 2)"),
            ("ABXY", "4 x %.2f at (+-11.70, +-13.00), centre (62, 2)" % A.BOD),
            ("speakers", "2 x 10 x 15 R5 at (+-36.5, 17.5)"),
            ("grille", "4 slot pairs, 1.30 x 12, +-40 deg, +-2.60 offset"),
            ("knobs", "2 x cbore 19.0 x 1.2 + shaft 8.2 at (+-42, -16)")]
    y = ny - 7
    for a, b in rows[1:]:
        txt(c, nx, y, a, 3.6, "l", GREY)
        txt(c, nx + 30, y, b, 3.6, "l", INK)
        y -= 5.6
    y -= 6
    txt(c, nx, y, "THE TOP EDGE, DRAWN DASHED HERE", 4.6, "l", INK, True)
    y -= 7
    for a, b in [("cartridge slot", "57.6 x 8.4, centred, GB cart 57 x 65 x 8"),
                 ("USB-C", "9.2 wide at x 35.0"),
                 ("START / SELECT", "caps 5.6 at x 44.5 / 51.0"),
                 ("power", "3.2 at x -45.0")]:
        txt(c, nx, y, a, 3.6, "l", GREY)
        txt(c, nx + 30, y, b, 3.6, "l", INK)
        y -= 5.6
    y -= 6
    txt(c, nx, y, "The face carries nothing but the controls and the screen.", 3.8, "l", ACC)

# ---------------------------------------------------------------- sheet 2
def slab(c, ox, oy, s, y0, y1, z0, z1, fill, lw=0.3, dash=None, stroke=INK):
    if y1 <= y0 or z1 <= z0: return
    box(c, ox + y0*s, oy - z1*s, (y1-y0)*s, (z1-z0)*s, fill, lw, stroke, dash)

def sheet2(c):
    sheettitle(c, "SECTIONS  ·  2:1  ·  the face is at the TOP, depth runs downward",
               "A-A at x = -62 through the d-pad; B-B at x = 0 through the screen, the cell "
               "and the cartridge.  Horizontal axis is +Y (top edge to the right).", 2)
    s = 2.0
    oyA, oxA = 300.0, 118.0
    oyB, oxB = 300.0, 372.0

    # ---- A-A : d-pad column
    zA = A.DPAD[1]
    txt(c, oxA + 61*s, oyA + 14, "A-A", 6.0, "c", INK, True)
    slab(c, oxA, oyA, s, -30.5, zA - A.DPARM, 0, A.T_FACE, F_PLATE)
    slab(c, oxA, oyA, s, zA + A.DPARM, 30.5, 0, A.T_FACE, F_PLATE)
    slab(c, oxA, oyA, s, zA - A.DPARM, zA + A.DPARM, A.T_FACE, A.Z_MEM_FOOT, F_MID)
    slab(c, oxA, oyA, s, -15, 19, A.Z_MEM_FOOT, A.Z_MEM_FOOT + 0.5, F_DECK)
    slab(c, oxA, oyA, s, zA - 4.0, zA + 4.0, A.Z_MEM_FOOT + 0.5, A.F2PCB, F_CART)
    slab(c, oxA, oyA, s, -17, 17, A.Z_DECK, A.Z_DECK_B, F_DECK)
    slab(c, oxA, oyA, s, -30.5, -17, A.Z_MID, A.Z_DECK_B, F_SPC)
    slab(c, oxA, oyA, s, 17, 30.5, A.Z_MID, A.Z_DECK_B, F_SPC)
    slab(c, oxA, oyA, s, -30.5, 30.5, A.Z_DECK_B, A.Z_BOARD, F_SPC)
    slab(c, oxA, oyA, s, -30.5, 30.5, A.Z_BOARD, A.Z_BOARD_B, F_PCB)
    slab(c, oxA, oyA, s, -30.5, 30.5, A.Z_BOARD_B, A.Z_BACK, F_MID)
    slab(c, oxA, oyA, s, -30.5, 30.5, A.Z_BACK, A.D_TOTAL, F_BACK)
    for z, lab in [(0, "0"), (A.T_FACE, "1.905"), (A.Z_MEM_FOOT, "4.750"),
                   (A.F2PCB, "7.000"), (A.Z_DECK_B, "8.600"), (A.Z_MID, "7.905"),
                   (A.Z_BOARD, "11.405"), (A.Z_BOARD_B, "13.005"),
                   (A.Z_BACK, "23.495"), (A.D_TOTAL, "25.400")]:
        c.setStrokeColor(FAINT); c.setLineWidth(0.15)
        c.line(oxA - 10, oyA - z*s, oxA - 2, oyA - z*s)
        txt(c, oxA - 11, oyA - z*s - 0.8, lab, 2.4, "r", GREY)
    leader(c, oxA + 8, oyA - 3.2*s, oxA - 26, oyA - 3.2*s - 8,
           "button body 2.845", "r")
    leader(c, oxA + 12, oyA - 5.0*s, oxA + 56, oyA - 5.0*s - 14,
           "donor membrane 0.50 + dome 1.60 + carbon 0.15", "l")
    leader(c, oxA + 10, oyA - 8.1*s, oxA + 46, oyA - 8.1*s - 20,
           "FR4 deck 1.60, contact face at 7.000", "l")
    dimv(c, oyA, oyA - 25.4*s, oxA + 63, "25.400")

    # ---- B-B : screen, cell, cart
    txt(c, oxB + 61*s, oyA + 14, "B-B", 6.0, "c", INK, True)
    slab(c, oxB, oyB, s, -30.5, -29.6, 0, A.T_FACE, F_PLATE)
    slab(c, oxB, oyB, s, 29.6, 30.5, 0, A.T_FACE, F_PLATE)
    slab(c, oxB, oyB, s, -29.6, 29.6, A.Z_CYD, A.Z_CYD + A.T_GLASS, F_CYD)
    slab(c, oxB, oyB, s, -28.0, 28.0, A.Z_CYD + A.T_GLASS, A.Z_CYD + A.T_GLASS + A.T_CYDPCB, F_PCB)
    slab(c, oxB, oyB, s, -28.0, 28.0, A.Z_CYD + A.T_GLASS + A.T_CYDPCB,
         A.CYD_BACK, F_MID, dash=[1.2, 0.8])
    slab(c, oxB, oyB, s, -30.5, 30.5, A.Z_MID, A.Z_BOARD, F_SPC)
    slab(c, oxB, oyB, s, -27.9, 27.9, A.Z_BOARD, A.Z_BOARD_B, F_PCB)
    slab(c, oxB, oyB, s, -30.5, A.BAT_C[1] - A.BAT_H/2, A.Z_BOARD_B, A.Z_BACK, F_MID)
    slab(c, oxB, oyB, s, A.BAT_C[1] + A.BAT_H/2, 30.5, A.Z_BOARD_B, A.Z_BACK, F_MID)
    slab(c, oxB, oyB, s, A.BAT_C[1] - A.BAT_H/2, A.BAT_C[1] + A.BAT_H/2,
         A.Z_BOARD_B, A.BAT_Z0, F_MID)
    slab(c, oxB, oyB, s, -25.0, 10.0, A.BAT_Z0, A.BAT_Z1, F_BAT)
    slab(c, oxB, oyB, s, -30.5, 30.5, A.BAT_Z1, A.Z_BACK, F_MID)
    slab(c, oxB, oyB, s, -30.5, 30.5, A.Z_BACK, A.D_TOTAL, F_BACK)
    slab(c, oxB, oyB, s, 18.5, 30.5, A.Z_CART0, A.Z_CART1, F_CART)
    # the cart continues outside: break it off
    c.setStrokeColor(INK); c.setLineWidth(0.4)
    c.line(oxB + 30.5*s, oyB - A.Z_CART1*s, oxB + 34*s, oyB - A.Z_CART1*s)
    c.line(oxB + 30.5*s, oyB - A.Z_CART0*s, oxB + 34*s, oyB - A.Z_CART0*s)
    txt(c, oxB + 33*s, oyB - (A.Z_CART0 + A.Z_CART1)/2*s + 6,
        "GB cart 57 x 65 x 8\n12 in, 53 out", 3.0, "l", ACC)
    lens = [
        (0, "0  face"),
        (A.T_FACE, "%.3f  plate" % A.T_FACE),
        (A.CYD_BACK, "%.3f  display" % A.CYD_BACK),
        (A.Z_BOARD, "%.3f  board" % A.Z_BOARD),
        (A.BAT_Z0, "%.3f  cell top" % A.BAT_Z0),
        (A.Z_CART0, "%.3f  cart" % A.Z_CART0),
        (A.Z_BACK, "%.3f  panel" % A.Z_BACK),
        (A.D_TOTAL, "%.3f" % A.D_TOTAL)]
    for z, lab in lens:
        c.setStrokeColor(FAINT); c.setLineWidth(0.15)
        c.line(oxB - 8, oyB - z*s, oxB - 1, oyB - z*s)
        txt(c, oxB - 9, oyB - z*s - 0.8, lab, 2.3, "r", GREY)
    leader(c, oxB + 30, oyB - 18.0*s, oxB + 30, oyB - 18.0*s + 20,
           "cell 65 x 35 x 10\ny -25.0 to +10.0", "l", ACC)
    leader(c, oxB - 2, oyB - 24.4*s, oxB - 30, oyB - 24.4*s - 6,
           "back panel 1.905", "r")
    dimv(c, oyB, oyB - A.D_TOTAL*s, oxB - 16, "%.3f" % A.D_TOTAL)

# ---------------------------------------------------------------- sheet 3
def sheet3(c):
    sheettitle(c, "EXPLODED ELEVATION  ·  face on top, separated downward",
               "Thicknesses exaggerated 3:1 along the depth axis so the sheet metal is "
               "visible; all plan dimensions are 1:1 and true.", 3)
    x0, w = 58.0, 175.5
    zx = 3.0
    gap = 23.0
    y = 330.0
    rows = [("face plate", "304 #4, 1.905", 0.0, A.T_FACE, F_PLATE),
            ("display assembly", "CYD, 6.000", A.Z_CYD, A.CYD_BACK, F_CYD),
            ("spacer", "POM, 3.500", A.Z_MID, A.Z_BOARD, F_SPC),
            ("motherboard", "FR4, 1.600", A.Z_BOARD, A.Z_BOARD_B, F_PCB),
            ("cell", "3000 mAh LiPo, 65 x 35 x 10", A.BAT_Z0, A.BAT_Z1, F_BAT),
            ("mid-frame", "POM, 10.490, cell pocket through", A.Z_BOARD_B, A.Z_BACK, F_MID),
            ("back panel", "304 #4, 1.905", A.Z_BACK, A.D_TOTAL, F_BACK)]
    for name, sub, z0, z1, fill in rows:
        h = max((z1-z0)*zx, 1.6)
        yi = name == "cell"
        ww = 120.0 if yi else w
        xx = x0 + (w-ww)/2
        box(c, xx, y, ww, h, fill, 0.4, INK, [1.6, 1.2] if yi else None)
        c.setStrokeColor(FAINT); c.setLineWidth(0.15)
        c.line(x0 + w + 6, y + h/2, x0 + w + 16, y + h/2)
        txt(c, x0 + w + 17, y + h/2 + 1.0, name, 4.2, "l", INK, True)
        txt(c, x0 + w + 17, y + h/2 - 3.6, sub, 3.2, "l", GREY)
        txt(c, x0 + w + 17, y + h/2 - 7.8, "z %.3f - %.3f" % (z0, z1), 3.2, "l", ACC)
        # separation dashed
        c.setStrokeColor(FAINT); c.setLineWidth(0.2); c.setDash([1.2, 1.2])
        c.line(x0 + 2, y, x0 + w - 2, y)
        c.setDash([])
        y -= (h + gap)
    txt(c, x0, y + 2, "D = 25.400  ·  the seven layers sum to the band width exactly", 3.8, "l", ACC)

    # stack table
    tx = 372.0; ty = 300.0
    txt(c, tx, ty, "STACK, measured from the front outer surface", 4.4, "l", INK, True)
    ty -= 8
    txt(c, tx, ty, "part", 3.4, "l", GREY)
    txt(c, tx + 78, ty, "z0", 3.4, "r", GREY)
    txt(c, tx + 104, ty, "z1", 3.4, "r", GREY)
    txt(c, tx + 124, ty, "t", 3.4, "r", GREY)
    ty -= 1.6
    c.setStrokeColor(FAINT); c.line(tx, ty, tx + 124, ty); ty -= 5.0
    for name, z0, z1 in [("face plate", 0.0, A.T_FACE),
                         ("display", A.Z_CYD, A.CYD_BACK),
                         ("spacer", A.Z_MID, A.Z_BOARD),
                         ("motherboard", A.Z_BOARD, A.Z_BOARD_B),
                         ("mid-frame", A.Z_BOARD_B, A.Z_BACK),
                         ("back panel", A.Z_BACK, A.D_TOTAL)]:
        txt(c, tx, ty, name, 3.6, "l", INK)
        txt(c, tx + 78, ty, "%.3f" % z0, 3.6, "r", INK)
        txt(c, tx + 104, ty, "%.3f" % z1, 3.6, "r", INK)
        txt(c, tx + 124, ty, "%.3f" % (z1-z0), 3.6, "r", GREY)
        ty -= 5.4
    c.setStrokeColor(FAINT); c.line(tx, ty + 2, tx + 124, ty + 2)
    txt(c, tx, ty - 4, "sum %.3f" % (A.T_FACE + (A.CYD_BACK-A.Z_CYD) + A.T_SPACER
                                     + A.T_BOARD + A.T_MID + A.T_BACK), 3.8, "l", ACC, True)

# ---------------------------------------------------------------- sheet 4
def sheet4(c):
    sheettitle(c, "LAYER PLANS  ·  1:2  ·  the parts as they are cut",
               "Outline plus the openings that matter; the DXF is the manufacturing copy.", 4)
    s = 0.5
    cx = 96.0
    pan = [("face plate", A.face_cutouts(), False),
           ("motherboard", None, True),
           ("mid-frame", None, True),
           ("back panel", None, True)]
    ycent = [330.0, 250.0, 170.0, 88.0]
    for (name, cuts, isb), yc in zip(pan, ycent):
        txt(c, cx, yc + 34, name.upper(), 4.2, "c", INK, True)
        poly(c, [(cx + p[0]*s, yc + p[1]*s) for p in A.station()], F_PLATE if not isb else F_BACK, INK, 0.45)
        if name == "face plate":
            for q in cuts:
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in q], 0.2)
        elif name == "motherboard":
            poly(c, [(cx + p[0]*s, yc + p[1]*s) for p in A.MB], F_PCB, INK, 0.45)
            for e in A.ENC:
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in A.rrect(A.ENC_WIN, A.ENC_WIN, 0.6, *e)], 0.2)
            for (hx, hy) in ((45, 0), (-45, 0)):
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in A.circle(1.5, hx, hy)], 0.2)
            txt(c, cx, yc - 20, "D3 sits on the top edge, x 30 - 57", 3.0, "c", GREY)
        elif name == "mid-frame":
            for q in [A.rrect(A.CART_SLOT_W + 2, A.CART_INSERT + 4, 2.0,
                              A.CART_X, A.H/2 - A.CART_INSERT/2 - 2),
                      A.rrect(*A.BAT_POCKET, 2.0, *A.BAT_C),
                      A.rrect(14.6, 14.6, 0.6, *A.ENC[0]),
                      A.rrect(14.6, 14.6, 0.6, *A.ENC[1])]:
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in q], 0.2)
            txt(c, cx, yc - 22, "cart channel top, cell pocket 66 x 36 through", 3.0, "c", GREY)
        else:
            for q in [A.rrect(52.0, 7.0, 2.0, 0, -18.0)]:
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in q], 0.2)
            for (hx, hy) in ((-70, 0), (70, 0), (-30, 24), (30, 24), (-30, -24), (30, -24)):
                hole(c, [(cx + p[0]*s, yc + p[1]*s) for p in A.circle(1.1, hx, hy)], 0.2)
            txt(c, cx, yc - 20, "vent band 52 x 7 low, 6 x M2", 3.0, "c", GREY)

def main():
    os.makedirs(A.OUT, exist_ok=True)
    path = os.path.join(A.OUT, "rev3_sheets.pdf")
    c = canvas.Canvas(path, pagesize=(PW*MM, PH*MM))
    for f in (sheet1, sheet2, sheet3, sheet4):
        c.saveState(); c.scale(MM, MM); c.setLineJoin(1); f(c); c.restoreState()
        c.showPage()
    c.save()
    print("wrote", path)

if __name__ == "__main__":
    main()
