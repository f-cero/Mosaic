#!/usr/bin/env python3
"""Device PCB architecture — parametric model, rev 3.

Units mm, origin at the centre of the device outline, X right, Y up (toward the
top edge), Z out of the face toward the user.  Front outer surface is Z = 0.

rev 3, all user-directed:
  * START/SELECT on the TOP PANEL — side-actuated tacts on D3, not on the face
  * d-pad is a true plus cutout; knobs get real counterbored holes
  * the 3000 mAh cell is fixed: D follows the cell, and the mid-frame is the
    pocket that holds it (a hollow frame, which is also the stiff member)
  * speakers at the top of the face, one either side of the screen
  * face-button contacts sit exactly where the SNES pad puts them (F2PCB), so
    the donor membrane and buttons drop in unchanged
"""
import json, math, os
import ezdxf

OUT = os.path.dirname(os.path.abspath(__file__)) + "/out"

# ---------------------------------------------------------------- envelope
W, H, T   = 213.6, 61.0, 1.905
R_OUT     = 30.5
# Blank may not exceed the neutral perimeter: 2*(W-2R) + 2*pi*R = 463.64.  The
# 175.5 face carried 3.84 of relief; that is kept.
BAND_FLAT = 493.00
VALLEY    = 1.92

# ---------------------------------------------------------------- Z stack
D_TOTAL   = 25.400
T_FACE    = 1.905
T_GLASS, T_CYDPCB, T_CYDCOMP = 1.100, 1.200, 3.200
Z_CYD     = T_FACE                                    # 1.905 glass on the plate
CYD_BACK  = Z_CYD + T_GLASS + T_CYDPCB + T_CYDCOMP    # 7.905
T_SPACER  = 3.500
Z_MID     = CYD_BACK                                  # 7.905
Z_BOARD   = Z_MID + T_SPACER                          # 11.405
T_BOARD   = 1.600
Z_BOARD_B = Z_BOARD + T_BOARD                         # 13.005
T_BACK    = 1.905
Z_BACK    = D_TOTAL - T_BACK                          # 23.495
T_MID     = Z_BACK - Z_BOARD_B                        # 10.490 mid-frame body

# ---------------------------------------------------------------- buttons (SNES donor)
# Donor: Super Famicom pad.  Sheet 0.50, dome 1.60, carbon 0.15.  Its PCB
# contact face sits 7.00 behind the front outer surface — the design is built
# to that; F2PCB is the one number to move if a caliper disagrees.
F2PCB     = 7.00
T_SHEET, T_DOME, T_CARBON = 0.50, 1.60, 0.15
Z_MEM_FOOT = F2PCB - (T_SHEET + T_DOME + T_CARBON)    # 4.750
T_DECK    = 1.60
Z_DECK    = F2PCB                                     # 7.000 contact face
Z_DECK_B  = Z_DECK + T_DECK                           # 8.600
BUTTON_BODY = Z_MEM_FOOT - T_FACE                     # 2.845 under the plate
DECK_POCKET = Z_DECK_B - Z_MID                        # 0.695 into the spacer

DPAD   = (-63.65, 2.0)
ABXY   = ( 63.65, 2.0)
DPARM, DLEN = 3.90, 24.20
BOD    = 10.36
AB_XY  = (14.00, 11.00)
MEMB_DPAD = (40.0, 34.0)
MEMB_ABXY = (37.0, 33.0)

# ---------------------------------------------------------------- face furniture
# The display is a real 85.91 x 50 module with a 68.58 x 48.26 glass, measured
# off the supplied photo; its display is centred on the board (0.14 mm), so the
# board is centred on the window.  Until now the model only knew a z band, which
# is why every plan collision below was invisible to fit_failures.
CYD_W, CYD_H = 85.91, 50.00
CYD_GLASS = (68.58, 48.26)
WIN_W, WIN_H, WIN_CY = 59.2, 44.8, 1.5
CYD_X = (-CYD_W/2, CYD_W/2)
CYD_Y = (WIN_CY - CYD_H/2, WIN_CY + CYD_H/2)

# Four mounting holes, one at each corner of the board — measured off the photo
# by locating the plated rings: the centres sit 3.79 mm in from both edges, so
# at ±(85.91/2 - 3.79) and ±(50/2 - 3.79).  The plate registers on them, so
# nothing else may come within SEAT of the hole edge — the screw head needs its
# 2 mm to seat.  Diameter is taken as 3.2 (M3 clearance); the ring measures
# 2.62 across, so 3.2 is the conservative bound and the caliper check can only
# relax the keep-out.
CYD_HOLES  = [(-39.2, 20.3), (39.2, 20.3), (-39.2, -20.3), (39.2, -20.3)]
CYD_HOLE_D = 3.20
SEAT_CLEAR = 2.00

# Speakers: out, and only out.  They start at ±36.5, +17.5, where they sit over
# the glass sliver and on top of the old (wrong) mid-height hole.  With the holes
# at the corners, clearing them needs no vertical move at all: sliding out to
# ±50 puts the pill 10.71 clear of the glass, 2.05 clear of the board edge and
# 5.80 from the corner hole centre, against the 3.60 keep-out.  Down was never
# needed — that 35.5 mm move came from a hole that does not exist.
SPK    = [(-50.0, 17.5), (50.0, 17.5)]
SPK_W, SPK_H, SPK_R, SPK_T = 10.0, 15.0, 5.0, 3.5
SLOT_W, SLOT_L, SLOT_A, SLOT_OFF = 1.30, 12.0, 40.0, 2.60

# Encoders live outboard of the button clusters, on the ABXY upper-button line —
# thumb reach, and nowhere near the palm.  Below the clusters is the palm heel,
# which is where an earlier build put them and why they were unusable; the band
# under the clusters is only 12 mm tall and cannot hold a Ø19 knob at any width.
# Inboard is closed too: the encoder body must stay off the 85.91 module, whose
# edge is at 42.955, which leaves nothing between module and cluster.
# Bourns PEC11R 12 mm incremental, datasheet rev 01/22: body 12.5 x 12.5 x 6.5,
# bushing M7 x 0.5 (7.1 dia) 7.5 long, shaft 6.0 dia, plain washer 12.0 x 0.5,
# nut 10.0 across corners x 2.0.  The knob is bought at 19.0 dia, so the knob —
# not the encoder — sets the space, and the face needs only the M7 clearance
# hole: washer and nut sit proud on the plate, under the knob.
# Solved by face.py, not chosen: the donor diamond is 22 c/c vertical by 28 c/c
# horizontal (halves 11 / 14), so the A bore ends at 63.65 + 14 + 5.18 = 82.83.
# The knob needs 1.5 there and 1.5 to the wall, and its own body needs 1.0, and
# that closes at W = 213.6 with the knob at (±93.85, 0.0): 1.52 to the bore,
# 1.55 to the wall, 2.16 for the 17.7 body.  Both ends are active at once, so
# the width is determined, not rounded up.  The z stack and the donor cluster
# are untouched by the move.
ENC    = [(-93.85, 0.0), (93.85, 0.0)]
BODY_W, BODY_H, BODY_D = 12.5, 12.5, 6.5
BUSH_D, BUSH_L         = 7.10, 7.50
SHAFT_D                = 6.00
WASHER_D, WASHER_T     = 12.0, 0.5
NUT_AX, NUT_T          = 10.0, 2.0
KNOB_D, KNOB_H         = 19.0, 15.0
KNOB_REC_D, KNOB_REC_T = 7.20, 0.00     # the plate's only encoder cutout: M7 hole
ENC_WIN                = 13.60

SS_TOP = [(44.5, 26.2), (51.0, 26.2)]
SS_CAP = 5.60

USB_C   = (35.0, 27.5, 9.20)
PWR     = (-45.0, 27.5)
SD      = (47.0, -26.0); SD_BODY = (14.5, 15.5); SD_WIN = (13.0, 2.4); SD_Z = 10.0

# ---------------------------------------------------------------- battery (fixed)
BAT_W, BAT_H, BAT_T = 65.0, 35.0, 10.0
BAT_C   = (0.0, 8.00)                        # y -9.5 .. +25.5: clear of the pogo block
BAT_Z1  = Z_BACK - 0.30                      # 23.195
BAT_Z0  = BAT_Z1 - BAT_T                     # 13.195
BAT_POCKET = (66.0, 36.0)                    # through the mid-frame
CELL_TO_BOARD = BAT_Z0 - Z_BOARD_B           # 0.190
CELL_TO_CYD   = 0.0                          # not a neighbouring face any more

# The cartridge is ours: a 2.0 mm board in a 7.65 mm shell, twelve 2.0 x 2.2
# pads at 2.54 pitch straddling the leading edge, contacted end-on by a sprung
# block.  It enters through the BOTTOM edge, not the top: the top edge is the
# shell's only press bend and it carries the top panel (USB-C, START/SELECT,
# power).  A 57 mm opening through a fold and a control strip is not a bay.
CART_W, CART_L, CART_T = 56.6, 47.2, 7.65      # shell outside; board 53.5 x 44.2 x 2.0
CART_X      = 0.0
CART_INSERT = 13.0                             # how much of it is inside
CART_STOP   = -H/2 + CART_INSERT               # -17.5, the leading edge / socket plane
Z_CART0     = Z_BOARD_B + 0.295                # 13.300, behind the motherboard
Z_CART1     = Z_CART0 + CART_T                 # 20.950, 2.545 under the panel
CART_SLOT_W, CART_SLOT_H = 56.9, 8.05          # 0.15 / 0.40 clearance, through the bottom band
CART_PROTRUDE = CART_L - CART_INSERT           # 34.2 outside the shell
# The contact is the board's plated END, not its face: no ramp, so insertion
# force stays 1:1 and the mouth depth is not owned by a wedge.
POGO_WAYS, POGO_PITCH, POGO_D = 12, 2.54, 6.0  # sprung block, 2.5 mm nominal stroke
POGO_TOP = CART_STOP + POGO_D                  # -11.5

# ---------------------------------------------------------------- boards
MB_IN  = 0.55
MB_W, MB_H = W - 2*T - 2*MB_IN, H - 2*T - 2*MB_IN
MB_R  = R_OUT - T - MB_IN
NOTCH  = (62.0, 22.0)


def station(w=W, h=H, r=None, n=48):
    r = h/2 if r is None else r
    hw = w/2 - r; hh = h/2; pts = [(hw, -hh)]
    for i in range(n+1):
        a = -math.pi/2 + math.pi*i/n
        pts.append((hw + r*math.cos(a), r*math.sin(a)))
    pts.append((-hw, hh))
    for i in range(n+1):
        a = math.pi/2 + math.pi*i/n
        pts.append((-hw + r*math.cos(a), r*math.sin(a)))
    return pts


def rrect(w, h, r, cx=0.0, cy=0.0, n=8):
    r = min(r, w/2, h/2)
    x0, x1 = cx-w/2+r, cx+w/2-r
    y0, y1 = cy-h/2+r, cy+h/2-r
    out = []
    for (ccx, ccy, a0) in ((x1, y0, -90), (x1, y1, 0), (x0, y1, 90), (x0, y0, 180)):
        for i in range(n+1):
            a = math.radians(a0 + 90*i/n)
            out.append((ccx + r*math.cos(a), ccy + r*math.sin(a)))
    return out


def circle(r, cx=0.0, cy=0.0, n=36):
    return [(cx + r*math.cos(2*math.pi*i/n), cy + r*math.sin(2*math.pi*i/n))
            for i in range(n)]


def plus(arm, length, cx=0.0, cy=0.0):
    """True cross, arms 2*arm wide, `length` across.  CCW."""
    a, L = arm, length/2
    return [(cx+a, cy-L), (cx+a, cy-a), (cx+L, cy-a), (cx+L, cy+a),
            (cx+a, cy+a), (cx+a, cy+L), (cx-a, cy+L), (cx-a, cy+a),
            (cx-L, cy+a), (cx-L, cy-a), (cx-a, cy-a), (cx-a, cy-L)]


def rot(pts, deg, cx=0.0, cy=0.0):
    a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    return [(cx + (x-cx)*c - (y-cy)*s, cy + (x-cx)*s + (y-cy)*c) for x, y in pts]


def clip_convex(subject, clip):
    def inside(p, a, b):
        return (b[0]-a[0])*(p[1]-a[1]) - (b[1]-a[1])*(p[0]-a[0]) >= 0
    def hit(p, q, a, b):
        x1, y1 = p; x2, y2 = q; x3, y3 = a; x4, y4 = b
        d = (x1-x2)*(y3-y4) - (y1-y2)*(x3-x4)
        if abs(d) < 1e-12:
            return q
        t = ((x1-x3)*(y3-y4) - (y1-y3)*(x3-x4))/d
        return (x1 + t*(x2-x1), y1 + t*(y2-y1))
    out = subject
    for i in range(len(clip)):
        a, b = clip[i], clip[(i+1) % len(clip)]
        if not out:
            return []
        inp, out = out, []
        for j in range(len(inp)):
            p, q = inp[j], inp[(j+1) % len(inp)]
            if inside(q, a, b):
                if not inside(p, a, b):
                    out.append(hit(p, q, a, b))
                out.append(q)
            elif inside(p, a, b):
                out.append(hit(p, q, a, b))
    return out


def slots(cx, cy):
    """Two diagonal slot pairs at +-40 deg, clipped to the speaker pill."""
    pill = rrect(SPK_W, SPK_H, SPK_R, cx, cy)
    out = []
    for ang in (SLOT_A, -SLOT_A):
        for off in (-SLOT_OFF, SLOT_OFF):
            s = [(x, y+off) for x, y in rrect(SLOT_L, SLOT_W, SLOT_W/2)]
            s = rot(s, ang)
            s = [(x+cx, y+cy) for x, y in s]
            c = clip_convex(s, pill)
            if len(c) > 2:
                out.append(c)
    return pill, out


def bbox(pts):
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    return min(xs), min(ys), max(xs), max(ys)


def area(pts):
    a = 0.0
    for i, p in enumerate(pts):
        q = pts[(i+1) % len(pts)]; a += p[0]*q[1] - q[0]*p[1]
    return abs(a)/2


def mb_outline():
    """Motherboard: a plain stadium.  With the cart moved to the top edge there
    is nothing to notch, and the cell sits behind the board, so it is one piece."""
    return station(MB_W, MB_H, MB_R)


MB = mb_outline()
D3 = rrect(27.0, 11.0, 1.0, 43.5, 22.0)
D3_Z = (T_FACE, Z_BOARD_B)                     # lives forward of the board, not beside the cell


def face_cutouts():
    cut = [rrect(59.2, 44.8, 2.0, 0.0, 1.5), plus(DPARM, DLEN, *DPAD)]
    cut += [circle(BOD/2, ABXY[0]+dx, ABXY[1]+dy)
            for dx, dy in ((0, AB_XY[1]), (AB_XY[0], 0), (-AB_XY[0], 0), (0, -AB_XY[1]))]
    for s in SPK:
        pill, sl = slots(*s)
        cut += [pill] + sl
    for e in ENC:
        cut += [circle(BUSH_D/2 + 0.05, *e)]        # M7 x 0.5 clearance
    return cut


# ---------------------------------------------------------------- report
def build_report():
    r = {}
    r["envelope"] = {
        "w": W, "h": H, "r": R_OUT, "D": D_TOTAL,
        "perimeter_outer": 2*(W-2*R_OUT) + 2*math.pi*R_OUT,
        "perimeter_neutral": 2*(W-2*R_OUT) + 2*math.pi*(R_OUT-T/2),
        "band_flat": BAND_FLAT,
        "relief_per_side": (2*(W-2*R_OUT)+2*math.pi*R_OUT-BAND_FLAT)/2,
    }
    r["stack"] = {
        "face": [0.0, T_FACE], "cyd": [Z_CYD, CYD_BACK], "spacer": [Z_MID, Z_BOARD],
        "board": [Z_BOARD, Z_BOARD_B], "mid": [Z_BOARD_B, Z_BACK],
        "back": [Z_BACK, D_TOTAL],
        "sum": T_FACE + (CYD_BACK-Z_CYD) + T_SPACER + T_BOARD + T_MID + T_BACK,
        "D": D_TOTAL,
    }
    r["snes"] = {"F2PCB": F2PCB, "membrane_foot": Z_MEM_FOOT,
                 "sheet": T_SHEET, "dome": T_DOME, "carbon": T_CARBON,
                 "deck": [Z_DECK, Z_DECK_B], "button_body_under_plate": BUTTON_BODY,
                 "deck_pocket_in_spacer": DECK_POCKET}
    r["battery"] = {
        "cell": [BAT_W, BAT_H, BAT_T], "z": [BAT_Z0, BAT_Z1],
        "to_board_back": CELL_TO_BOARD, "to_panel": Z_BACK - BAT_Z1,
        "mid_frame": T_MID, "pocket": list(BAT_POCKET),
        "cell_to_pogo": (BAT_C[1] - BAT_H/2) - POGO_TOP,
    }
    r["cart"] = {"w": CART_W, "l": CART_L, "t": CART_T, "edge": "bottom",
                 "board": [53.5, 44.2, 2.0], "pads": [12, POGO_PITCH, 2.0, 2.2],
                 "slot": [CART_SLOT_W, CART_SLOT_H], "x": CART_X,
                 "z": [Z_CART0, Z_CART1], "insert": CART_INSERT,
                 "stop": CART_STOP, "protrude": CART_PROTRUDE,
                 "clear_of_board_z": Z_CART0 - Z_BOARD_B,
                 "to_panel": Z_BACK - Z_CART1,
                 "pogo": {"ways": POGO_WAYS, "pitch": POGO_PITCH, "depth": POGO_D,
                          "span": (POGO_WAYS-1)*POGO_PITCH + 2.2, "y": [CART_STOP, POGO_TOP]},
                 "cell_to_pogo": (BAT_C[1] - BAT_H/2) - POGO_TOP,
                 "slot_to_end_radius": 57.25 - CART_SLOT_W/2,
                 "d3_z": list(D3_Z)}
    r["cyd"] = {"module": [CYD_W, CYD_H], "glass": list(CYD_GLASS),
                "x": list(CYD_X), "y": list(CYD_Y),
                "holes": CYD_HOLES, "hole_d": CYD_HOLE_D, "seat": SEAT_CLEAR,
                "to_wall": H/2 - T - CYD_Y[1]}
    r["face"] = {"dpad": [2*DPARM, DLEN],
                 "knob": [KNOB_D, KNOB_H, KNOB_REC_D, SHAFT_D],
                 "encoder": {"body": [BODY_W, BODY_H, BODY_D], "bush": [BUSH_D, BUSH_L],
                             "washer": [WASHER_D, WASHER_T], "nut": [NUT_AX, NUT_T]},
                 "speakers": SPK, "spk": [SPK_W, SPK_H, SPK_T],
                 "slots": [SLOT_W, SLOT_L, SLOT_A, SLOT_OFF],
                 "start_select": SS_TOP, "ss_cap": SS_CAP}
    fails = []
    if CELL_TO_BOARD < 0.15:
        fails.append("cell fouls the motherboard")
    if Z_BACK - BAT_Z1 < 0.20:
        fails.append("cell fouls the back panel")
    if DECK_POCKET > T_SPACER - 1.0:
        fails.append("button deck pocket too deep for the spacer")
    for e in ENC:
        if abs(e[0]) - ENC_WIN/2 < BAT_W/2 + 0.5:
            fails.append(f"encoder window {e} fouls the cell")
    if (BAT_C[1] - BAT_H/2) - POGO_TOP < 1.5:
        fails.append("cell meets the pogo block")
    if Z_CART0 - Z_BOARD_B < 0.20:
        fails.append("cart fouls the motherboard")
    if Z_BACK - Z_CART1 < 0.30:
        fails.append("cart fouls the back panel")
    if CART_SLOT_W/2 > 57.25:
        fails.append("cart slot runs into the end radius")
    # ---- plan clearances, measured not asserted.  Every face feature is a real
    # shape at a real place; nothing here is a z-band assumption.
    def d_poly(px, py, pts):
        best = 1e9
        for i in range(len(pts)):
            ax, ay = pts[i]; bx, by = pts[(i + 1) % len(pts)]
            dx, dy = bx - ax, by - ay; L = dx * dx + dy * dy
            t = 0.0 if L == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L))
            best = min(best, math.hypot(px - (ax + t * dx), py - (ay + t * dy)))
        return best

    def wall_clear(x, y, rho):
        hw, hh, rr = W/2 - T, H/2 - T, R_OUT - T
        if abs(x) <= hw - rr:
            return min(hw - abs(x), hh - abs(y)) - rho
        return rr - math.hypot(abs(x) - (hw - rr), y) - rho

    def rect_dist(px, py, x0, y0, x1, y1):
        return math.hypot(max(x0 - px, 0.0, px - x1), max(y0 - py, 0.0, py - y1))

    def pill_dist(px, py, cx, cy):
        hx, hy = SPK_W/2 - SPK_R, SPK_H/2 - SPK_R
        qx = min(max(px, cx - hx), cx + hx); qy = min(max(py, cy - hy), cy + hy)
        return math.hypot(px - qx, py - qy) - SPK_R

    buttons = [(ABXY[0] + dx, ABXY[1] + dy) for dx, dy in
               ((0, AB_XY[1]), (AB_XY[0], 0), (-AB_XY[0], 0), (0, -AB_XY[1]))]
    checks = []

    def chk(what, val, need):
        checks.append({"what": what, "mm": round(val, 2), "need": need,
                       "ok": val >= need})

    knob_r, body_r = KNOB_D/2, math.hypot(BODY_W, BODY_H)/2
    for ex, ey in ENC:
        t = "R" if ex > 0 else "L"
        chk(f"knob {t} to inner wall", wall_clear(ex, ey, knob_r), 1.5)
        chk(f"knob {t} to module edge", abs(ex) - knob_r - CYD_X[1], 1.5)
        chk(f"body {t} to module edge", abs(ex) - body_r - CYD_X[1], 1.5)
        chk(f"body {t} to inner wall", wall_clear(ex, ey, body_r), 1.5)
        chk(f"knob {t} to nearest ABXY button",
            min(math.hypot(ex - bx, ey - by) for bx, by in buttons) - knob_r - BOD/2, 1.5)
        chk(f"knob {t} to d-pad",
            d_poly(ex, ey, plus(DPARM, DLEN, *DPAD)) - knob_r, 1.5)
        hx, hy = min(CYD_HOLES, key=lambda h: math.hypot(ex - h[0], ey - h[1]))
        chk(f"knob {t} to nearest hole ({hx:+.1f},{hy:+.1f})",
            math.hypot(ex - hx, ey - hy) - knob_r - CYD_HOLE_D/2, SEAT_CLEAR)

    gx0, gy0, gx1, gy1 = (-CYD_GLASS[0]/2, WIN_CY - CYD_GLASS[1]/2,
                          CYD_GLASS[0]/2, WIN_CY + CYD_GLASS[1]/2)
    for sx, sy in SPK:
        t = "R" if sx > 0 else "L"
        ring = rrect(SPK_W, SPK_H, SPK_R, sx, sy)
        chk(f"speaker {t} to inner wall", min(wall_clear(x, y, 0.0) for x, y in ring), 1.5)
        chk(f"speaker {t} to module edge",
            min(rect_dist(x, y, *CYD_X, *CYD_Y) for x, y in ring), 2.0)
        chk(f"speaker {t} to glass",
            min(rect_dist(x, y, gx0, gy0, gx1, gy1) for x, y in ring), 1.5)
        chk(f"speaker {t} to nearest ABXY button",
            min(pill_dist(bx, by, sx, sy) for bx, by in buttons) - BOD/2, 1.5)
        chk(f"speaker {t} to encoder knob",
            min(pill_dist(ex, ey, sx, sy) - knob_r for ex, ey in ENC), 2.0)
        hx, hy = min(CYD_HOLES, key=lambda h: abs(pill_dist(h[0], h[1], sx, sy)))
        chk(f"speaker {t} to nearest hole ({hx:+.1f},{hy:+.1f})",
            pill_dist(hx, hy, sx, sy) - CYD_HOLE_D/2, SEAT_CLEAR)

    # D3 is out of scope by instruction and is not scored here.
    r["fit_checks"] = checks
    for c in checks:
        if not c["ok"]:
            fails.append(f"{c['what']}: {c['mm']} < {c['need']}")
    r["fit_failures"] = fails
    return r


# ---------------------------------------------------------------- DXF
def dxf(name, layers):
    doc = ezdxf.new("R2010", setup=True); doc.units = ezdxf.units.MM
    for ln, col in (("OUTLINE", 7), ("CUTOUT", 1), ("BEND", 5), ("SCREW", 3)):
        doc.layers.add(ln, color=col)
    msp = doc.modelspace()
    for ln, polys in layers.items():
        for p in polys:
            msp.add_lwpolyline(p, close=True, dxfattribs={"layer": ln})
    doc.saveas(f"{OUT}/{name}.dxf")


def write_dxf():
    os.makedirs(OUT, exist_ok=True)
    # face_plate.dxf is emitted by face.py, which owns the face and its grille.

    v = lambda z: z - D_TOTAL/2
    caps = [circle(SS_CAP/2 + 0.2, u, v(19.5)) for u, _ in SS_TOP]
    caps.append(circle(3.2, PWR[0], v(19.5)))
    port = rrect(USB_C[2] + 0.4, 3.8, 1.6, USB_C[0], v(19.0))
    # Flat origin is the BOTTOM-edge midpoint, so the cart slot sits at u = 0 and
    # the press bend is at the far end of the blank.
    slot = rrect(CART_SLOT_W, CART_SLOT_H, 2.0, CART_X, v((Z_CART0+Z_CART1)/2))
    dxf("band_flat", {"OUTLINE": [rrect(BAND_FLAT, D_TOTAL, 0.0)],
                      "CUTOUT": caps + [port, slot],
                      "BEND": [[(BAND_FLAT/2, -D_TOTAL/2), (BAND_FLAT/2, D_TOTAL/2)]]})

    mcut = [rrect(ENC_WIN, ENC_WIN, 0.6, *e) for e in ENC]
    mcut += [circle(1.5, 45, 0), circle(1.5, -45, 0), rrect(6.0, 2.6, 1.2, 0, -27.2)]
    dxf("M_motherboard", {"OUTLINE": [MB], "CUTOUT": mcut})
    dxf("D3_top_io", {"OUTLINE": [D3]})

    dxf("mid_frame", {"OUTLINE": [station()],
                      "CUTOUT": [rrect(CART_SLOT_W + 2.0, CART_INSERT + 2.0, 2.0, CART_X,
                                       -H/2 + (CART_INSERT + 2.0)/2),
                                 rrect(BAT_POCKET[0], BAT_POCKET[1], 2.0, *BAT_C),
                                 rrect(14.6, 14.6, 0.6, *ENC[0]),
                                 rrect(14.6, 14.6, 0.6, *ENC[1])]})
    dxf("back_panel", {"OUTLINE": [station()],
                       "CUTOUT": [rrect(52.0, 7.0, 2.0, 0, -18.0)]
                       + [circle(1.1, x, y) for x, y in
                          ((-70, 0), (70, 0), (-30, 24), (30, 24), (-30, -24), (30, -24))]})


def main():
    write_dxf()
    print(json.dumps(build_report(), indent=1))


if __name__ == "__main__":
    main()
