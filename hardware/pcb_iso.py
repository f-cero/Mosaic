#!/usr/bin/env python3
"""pcb_iso.py — exploded isometric layer drawings for the handheld PCB set.

No side-wall section. Every layer is drawn on its own, top to bottom, and the
stack is shown exploded in isometric. All geometry comes from the constants in
this file; the clearance table at the end is computed, not typed.

    python3 pcb_iso.py            -> out/iso_layers.pdf, out/iso_p1.png, ...
"""
import math
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.path import Path
from matplotlib.patches import PathPatch, Polygon as MPoly
from matplotlib.backends.backend_pdf import PdfPages

# ---------------------------------------------------------------- constants
D = 21.550
T_FACE, T_MEM, T_GLASS, T_CYDPCB, T_CYDCOMP = 1.905, 0.500, 1.100, 1.200, 3.200
T_SPACER, T_BOARD, T_MID, T_BACK = 3.500, 1.600, 6.640, 1.905
Z_FACE = 0.0
Z_MEM = Z_FACE + T_FACE
Z_CYD = Z_MEM + T_MEM
Z_SPACER = Z_CYD + T_GLASS + T_CYDPCB + T_CYDCOMP
Z_BOARD = Z_SPACER + T_SPACER
Z_MID = Z_BOARD + T_BOARD
Z_BACK = Z_MID + T_MID
assert abs(Z_BACK + T_BACK - D) < 1e-9

POGO = 2.000
CART_T = D - (T_FACE + T_MEM + T_BOARD + POGO + T_BACK)     # 13.640 as specified
Z_CART = Z_BACK - CART_T                                    # rear face on the panel
assert abs(Z_CART - 6.005) < 1e-9
# the cart, so placed, reaches 1.90 mm into the CYD component band
CYD_COMP_BACK = Z_CYD + T_GLASS + T_CYDPCB + T_CYDCOMP      # 7.905
CART_CLASH = CYD_COMP_BACK - Z_CART
CART_FIT_T = (Z_BACK - CYD_COMP_BACK) - POGO                # what actually fits

W, H, R = 175.5, 61.0, 30.5
BW, BH = 170.59, 56.09
NOTCH_W, NOTCH_D = 62.0, 22.0

WIN_W, WIN_H = 59.2, 44.8
WIN_C = (0.0, 1.5)
DPAD = (-62.0, 2.0); DARM, DLEN = 7.35, 23.25
ABXY = (62.0, 2.0); BOD = 10.36; DIAG_XB, DIAG_YA = 22.0, 28.0
PILL = (41.5, 3.0); PILL_WH, PILL_GAP, PILL_ROT = (9.5, 4.0), 10.5, 20.0
ENC = (38.5, 18.0)          # knob centres, +/-
ENC_WIN = 13.6              # board/spacer window for a 12x12 EC11 body
KNOB_R = 6.0
SD = (47.0, -26.0); SD_BODY = (14.5, 15.5); SD_WIN = (13.0, 2.4); SD_Z = 10.0
CART_W, CART_H = 60.0, 22.0
CART_Z = (-19.5)
BAT = (65.0, 35.0, 10.0); BAT_C = (0.0, 9.5); BAT_WELL = (64.0, 34.0)

INK = "#141414"
F_FACE, S_FACE = "#eeede7", "#c8c5b8"
F_MEM, S_MEM = "#ded7c2", "#b9b19a"
F_CYD, S_CYD = "#c9d5d2", "#a2b2ae"
F_SPC, S_SPC = "#e4dfd0", "#bcb6a4"
F_PCB, S_PCB = "#4e7358", "#37543f"
F_MID, S_MID = "#d5cfbd", "#aca593"
F_BACK, S_BACK = "#e9e7e0", "#c2bfb2"
F_CART, S_CART = "#c39a3d", "#96742a"
ACC = "#b5872f"; NOTE = "#8f1f1f"; GREY = "#6b6860"

C30, S30 = math.cos(math.pi / 6), 0.5
GAP = 38.0                  # exploded gap, mm


# ---------------------------------------------------------------- geometry
def pr(x, y, z, off=(0.0, 0.0)):
    return ((x - y) * C30 + off[0], (x + y) * S30 + z + off[1])


def stadium(w=W, h=H, n=48):
    r = h / 2.0; L = (w - h) / 2.0; pts = []
    for i in range(n + 1):
        a = -math.pi / 2 + math.pi * i / n
        pts.append((L + r * math.cos(a), r * math.sin(a)))
    for i in range(n + 1):
        a = math.pi / 2 + math.pi * i / n
        pts.append((-L + r * math.cos(a), r * math.sin(a)))
    return pts


def board():
    w, h = BW, BH; r = h / 2.0; L = (w - h) / 2.0
    yb, yt = -h / 2.0, h / 2.0; n = 40
    nx = NOTCH_W / 2.0; ny = yb + NOTCH_D
    pts = [(-L, yb), (-nx, yb), (-nx, ny), (nx, ny), (nx, yb), (L, yb)]
    for i in range(n + 1):
        a = -math.pi / 2 + math.pi * i / n
        pts.append((L + r * math.cos(a), r * math.sin(a)))
    pts += [(-L, yt)]
    for i in range(n + 1):
        a = math.pi / 2 + math.pi * i / n
        pts.append((-L + r * math.cos(a), r * math.sin(a)))
    return dedupe(pts)


def dedupe(p, e=1e-9):
    out = [p[0]]
    for q in p[1:]:
        if abs(q[0] - out[-1][0]) > e or abs(q[1] - out[-1][1]) > e:
            out.append(q)
    return out


def rrect(w, h, r, cx=0.0, cy=0.0, n=8):
    r = min(r, w / 2, h / 2)
    x0, x1 = cx - w / 2 + r, cx + w / 2 - r
    y0, y1 = cy - h / 2 + r, cy + h / 2 - r
    pts = []
    for (ccx, ccy, a0) in [(x1, y0, -math.pi / 2), (x1, y1, 0.0),
                           (x0, y1, math.pi / 2), (x0, y0, math.pi)]:
        for i in range(n + 1):
            a = a0 + (math.pi / 2) * i / n
            pts.append((ccx + r * math.cos(a), ccy + r * math.sin(a)))
    return dedupe(pts)


def circle(r, cx=0.0, cy=0.0, n=36):
    return [(cx + r * math.cos(2 * math.pi * i / n),
             cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def cross(arm, length, cx=0.0, cy=0.0):
    a = arm; L = length / 2.0
    return [(cx - a, cy - L), (cx + a, cy - L), (cx + a, cy - a), (cx + L, cy - a),
            (cx + L, cy + a), (cx + a, cy + a), (cx + a, cy + L), (cx - a, cy + L),
            (cx - a, cy + a), (cx - L, cy + a), (cx - L, cy - a), (cx - a, cy - a)]


def rot(pts, deg, cx=0.0, cy=0.0):
    a = math.radians(deg); c, s = math.cos(a), math.sin(a); out = []
    for x, y in pts:
        x -= cx; y -= cy
        out.append((cx + x * c - y * s, cy + x * s + y * c))
    return out


def gaps(polys):
    """polys[0] outer CCW, holes CW so nonzero fill cuts them out."""
    return [polys[0]] + [list(reversed(p)) for p in polys[1:]]


# ---------------------------------------------------------------- drawing
def visible_edges(poly):
    n = len(poly); q = []
    for i in range(n):
        x1, y1 = poly[i]; x2, y2 = poly[(i + 1) % n]
        if (y2 - y1) - (x2 - x1) > 1e-9:
            q.append((x1, y1, x2, y2))
    return q


def plate(ax, polys, z0, z1, off=(0, 0), fc=F_FACE, sc=S_FACE, lw=0.45,
          zo=1.0, hatch=None, alpha=1.0, edge=INK):
    for (x1, y1, x2, y2) in visible_edges(polys[0]):
        q = [pr(x1, y1, z1, off), pr(x2, y2, z1, off),
             pr(x2, y2, z0, off), pr(x1, y1, z0, off)]
        ax.add_patch(MPoly(q, closed=True, facecolor=sc, edgecolor=edge,
                           lw=lw, zorder=zo, alpha=alpha))
    verts, codes = [], []
    for p in gaps(polys):
        pts = [pr(x, y, z0, off) for x, y in p]
        verts.append(pts[0]); codes.append(Path.MOVETO)
        for q in pts[1:]:
            verts.append(q); codes.append(Path.LINETO)
        verts.append(pts[0]); codes.append(Path.CLOSEPOLY)
    ax.add_patch(PathPatch(Path(verts, codes), facecolor=fc, edgecolor=edge,
                           lw=lw, zorder=zo + 0.01, hatch=hatch, alpha=alpha))


def leader(ax, p, text, dx=10, dy=6, fs=6.2, ha="left", color=INK, weight="normal"):
    ax.annotate(text, xy=p, xytext=(p[0] + dx, p[1] + dy), fontsize=fs,
                ha=ha, va="bottom", color=color, weight=weight,
                arrowprops=dict(arrowstyle="-", lw=0.35, color=GREY,
                                shrinkA=0, shrinkB=2),
                zorder=60, fontfamily="DejaVu Sans")


def newpage(w=594.0, h=420.0):
    fig = plt.figure(figsize=(w / 25.4, h / 25.4))
    fig.patch.set_facecolor("white")
    return fig


def frame(ax, title, sub=""):
    ax.set_aspect("equal"); ax.axis("off")
    ax.text(0.0, 1.045, title, transform=ax.transAxes, fontsize=11.5,
            weight="bold", va="bottom", fontfamily="DejaVu Sans", color=INK)
    if sub:
        ax.text(0.0, 1.012, sub, transform=ax.transAxes, fontsize=6.4,
                va="bottom", fontfamily="DejaVu Sans", color=GREY)


# ---------------------------------------------------------------- layers
def p_face():
    return gaps([stadium(),
                 rrect(WIN_W, WIN_H, 2.0, *WIN_C),
                 cross(DARM, DLEN, *DPAD),
                 *[circle(BOD / 2, ABXY[0] + dx, ABXY[1] + dy)
                   for dx, dy in [(-DIAG_XB / 2, 0), (DIAG_XB / 2, 0),
                                  (0, DIAG_YA / 2), (0, -DIAG_YA / 2)]],
                 rot(rrect(PILL_WH[0], PILL_WH[1], 2.0, PILL[0],
                           PILL[1] + PILL_GAP / 2), PILL_ROT, PILL[0], PILL[1]),
                 rot(rrect(PILL_WH[0], PILL_WH[1], 2.0, PILL[0],
                           PILL[1] - PILL_GAP / 2), PILL_ROT, PILL[0], PILL[1]),
                 circle(3.6, ENC[0], ENC[1]), circle(3.6, -ENC[0], ENC[1])])


def p_mem():
    return gaps([stadium(), rrect(WIN_W, WIN_H, 2.0, *WIN_C)])


def p_cyd():
    return gaps([rrect(85.91, 56.0, 2.0), rrect(68.58, 51.44, 1.5)])


def p_cart_m():
    """CYD module face: glass + active window, drawn on its own plate."""
    return gaps([rrect(85.91, 56.0, 2.0), rrect(58.22, 43.76, 0.5)])


def p_spacer():
    return gaps([rrect(170.0, 54.0, 6.0), rrect(87.0, 57.5, 2.0),
                 rrect(ENC_WIN, ENC_WIN, 0.6, ENC[0], ENC[1]),
                 rrect(ENC_WIN, ENC_WIN, 0.6, -ENC[0], ENC[1]),
                 rrect(15.5, 16.5, 0.5, SD[0], SD[1] + 1.0)])


def p_board():
    return gaps([board(),
                 rrect(ENC_WIN, ENC_WIN, 0.6, ENC[0], ENC[1]),
                 rrect(ENC_WIN, ENC_WIN, 0.6, -ENC[0], ENC[1]),
                 circle(1.5, 45.0, 0.0), circle(1.5, -45.0, 0.0),
                 rrect(6.0, 3.0, 1.4, 0.0, -24.0)])


def p_mid():
    return gaps([board(),
                 rrect(CART_W + 2, CART_H + 2, 1.5, 0.0, CART_Z),
                 rrect(BAT_WELL[0], BAT_WELL[1], 3.0, *BAT_C),
                 rrect(14.6, 14.6, 0.6, ENC[0], ENC[1]),
                 rrect(14.6, 14.6, 0.6, -ENC[0], ENC[1]),
                 rrect(22.0, 8.0, 1.0, 52.0, -5.0),
                 rrect(22.0, 8.0, 1.0, -52.0, -5.0)])


def p_back():
    return gaps([stadium(),
                 rrect(70.0, 30.0, 2.0, 0.0, CART_Z),
                 *[circle(1.1, x, y) for x, y in
                   [(-70, 0), (70, 0), (-30, 24), (30, 24), (-30, -24), (30, -24)]]])


LAYERS = [
    ("1", "face plate", "304 #4", Z_FACE, T_FACE, p_face, F_FACE, S_FACE,
     "window 59.2 x 44.8 | d-pad | 4 x 10.36 | 2 pills | 2 x 7.2 bores"),
    ("2", "membrane", "PET/carbon", Z_MEM, T_MEM, p_mem, F_MEM, S_MEM,
     "domes under the 9 switch sites, 0.50 travel"),
    ("3", "CYD assembly", "ESP32-2432S028", Z_CYD, T_GLASS + T_CYDPCB + T_CYDCOMP, p_cyd, F_CYD, S_CYD,
     "85.91 x 56 | glass 68.58 | comps 3.20 (WROOM, USB-C, FPC)"),
    ("4", "spacer", "POM", Z_SPACER, T_SPACER, p_spacer, F_SPC, S_SPC,
     "CYD pocket 3.2 deep | SD relief | encoder relief"),
    ("5", "motherboard", "FR4 1.6", Z_BOARD, T_BOARD, p_board, F_PCB, S_PCB,
     "pads up | notch 62 x 22 | 2 x 13.6 encoder windows"),
    ("6", "mid-frame", "POM", Z_MID, T_MID, p_mid, F_MID, S_MID,
     "cart bay 60 x 22 | battery well 64 x 34 | paddle wells 22 x 8"),
    ("7", "back panel", "304 #4", Z_BACK, T_BACK, p_back, F_BACK, S_BACK,
     "cart door 70 x 30 | 6 x M2 | SD exits through the band, not here"),
]


# ---------------------------------------------------------------- page 1
def page1(pdf):
    fig = newpage()
    ax = fig.add_axes([0.03, 0.05, 0.94, 0.86])
    frame(ax, "EXPLODED STACK  ·  top to bottom  ·  isometric, 1:1 on A2",
          "thicknesses are the modelled values; vertical scale equals plan scale "
          "(true isometric).  gap 38 mm is graphic only.")

    ez = []
    z = 0.0
    for L in LAYERS:
        ez.append(z); z += L[4] + GAP

    for i in range(len(LAYERS) - 1, -1, -1):
        num, name, mat, z0, t, fn, fc, sc, _ = LAYERS[i]
        plate(ax, fn(), ez[i], ez[i] + t, (0, 0), fc, sc, 0.5, zo=10 + i,
              alpha=0.93)
        ax.annotate(f"{num}  {name}", xy=pr(86.0, 0.0, ez[i] + t * 0.5),
                    xytext=(112, ez[i] + t * 0.5), fontsize=7.0, va="center",
                    fontfamily="DejaVu Sans", color=INK, weight="bold",
                    arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
        ax.text(178, ez[i] + t * 0.5, mat, fontsize=6.2, va="center",
                fontfamily="DejaVu Sans", color=GREY)
        ax.text(222, ez[i] + t * 0.5, f"{z0:6.3f} – {z0 + t:6.3f}",
                fontsize=6.2, va="center", fontfamily="DejaVu Sans", color=INK)
        ax.text(262, ez[i] + t * 0.5, f"{t:5.3f}", fontsize=6.2, va="center",
                fontfamily="DejaVu Sans", color=INK)

    # header for the table
    yh = ez[-1] + LAYERS[-1][4] + 26
    for x, s, ha in [(112, "layer", "left"), (178, "material", "left"),
                     (222, "Z  mm", "left"), (262, "t", "left")]:
        ax.text(x, yh, s, fontsize=6.4, weight="bold", ha=ha,
                fontfamily="DejaVu Sans", color=GREY)
    ax.text(112, yh + 8, "Σ = 21.550  →  band width, closure exact",
            fontsize=7.2, weight="bold", fontfamily="DejaVu Sans", color=INK)
    ax.plot([112, 300], [yh - 3, yh - 3], lw=0.4, color=GREY, zorder=5)

    # datum axis through the two H7 bores
    for xb in (45.0, -45.0):
        p0 = pr(xb, 0.0, 0.0); p1 = pr(xb, 0.0, ez[-1] + LAYERS[-1][4])
        ax.plot([p0[0], p1[0]], [p0[1], p1[1]], lw=0.35, ls=(0, (4, 3)),
                color=ACC, zorder=4, alpha=0.85)
    px, py = pr(-45, 0, ez[-1] + 30)
    ax.text(px - 6, py, "datum B/C  ⌀3.00 H7  at x = ±45", fontsize=6.0,
            color=ACC, ha="right", fontfamily="DejaVu Sans", weight="bold",
            bbox=dict(fc="white", ec="none", pad=1.2))

    ax.set_xlim(-118, 306); ax.set_ylim(-78, ez[-1] + 52)
    pdf.savefig(fig); fig.savefig("/home/user/workspace/src/Mosaic/hardware/out/iso_p1.png", dpi=110)
    plt.close(fig)


# ---------------------------------------------------------------- page 2
def page2(pdf):
    fig = newpage()
    fig.text(0.03, 0.955, "LAYER DETAIL  ·  each plate drawn alone, same isometric, same scale",
             fontsize=11.5, weight="bold", fontfamily="DejaVu Sans", color=INK)
    fig.text(0.03, 0.935,
             "no hidden lines, no invented dimensions — every outline is generated from hardware/pcb_iso.py",
             fontsize=6.4, fontfamily="DejaVu Sans", color=GREY)

    cells = [(0.030, 0.655, 0.30, 0.25), (0.355, 0.655, 0.30, 0.25),
             (0.680, 0.655, 0.30, 0.25),
             (0.030, 0.350, 0.30, 0.25), (0.355, 0.350, 0.30, 0.25),
             (0.680, 0.350, 0.30, 0.25),
             (0.030, 0.045, 0.45, 0.25), (0.510, 0.045, 0.45, 0.25)]

    for k, (num, name, mat, z0, t, fn, fc, sc, note) in enumerate(LAYERS):
        ax = fig.add_axes(cells[k]); ax.set_aspect("equal"); ax.axis("off")
        polys = fn()
        plate(ax, polys, 0.0, max(t, 0.9), (0, 0), fc, sc, 0.55, zo=2)
        if k == 0:
            for lbl, p in [("window", pr(0, WIN_C[1], 0)), ("X", pr(73, 2, 0)),
                           ("B", pr(51, 2, 0)), ("Y", pr(62, 16, 0)),
                           ("A", pr(62, -12, 0))]:
                ax.text(p[0], p[1] - 3, lbl, fontsize=5.4, ha="center",
                        color="white", fontfamily="DejaVu Sans")
        if num == "5":
            for p in [pr(ENC[0], ENC[1], 0), pr(-ENC[0], ENC[1], 0)]:
                ax.text(p[0], p[1], "enc", fontsize=4.8, ha="center",
                        va="center", color="white", fontfamily="DejaVu Sans")
            ax.annotate("SD socket\n14.5 x 15.5", xy=pr(SD[0], SD[1], 0),
                        xytext=(pr(SD[0], SD[1], 0)[0] + 12, pr(SD[0], SD[1], 0)[1] - 22),
                        fontsize=5.0, color="white",
                        arrowprops=dict(arrowstyle="-", lw=0.3, color="white"))
        if num == "6":
            ax.text(*pr(0, CART_Z, 0), "cart bay", fontsize=5.0, ha="center",
                    color=INK, fontfamily="DejaVu Sans")
            ax.text(*pr(0, BAT_C[1], 0), "battery well", fontsize=5.0, ha="center",
                    color=INK, fontfamily="DejaVu Sans")
        if num == "7":
            ax.text(*pr(0, CART_Z, 0), "cart door", fontsize=5.0, ha="center",
                    color=INK, fontfamily="DejaVu Sans")
        ax.set_xlim(-108, 108); ax.set_ylim(-64, 66)
        ax.set_title(f"{num}  {name}   {t:.3f} mm   [{mat}]", fontsize=7.4,
                     weight="bold", color=INK, pad=3, fontfamily="DejaVu Sans")
        ax.text(0.5, -0.10, note, transform=ax.transAxes, fontsize=5.2,
                ha="center", color=GREY, fontfamily="DejaVu Sans")

    # clearance table (computed)
    def dist(a, b): return math.hypot(a[0] - b[0], a[1] - b[1])
    rows = [
        ("knob 12 (r6) -> Y button", dist(ENC, (ABXY[0], ABXY[1] + DIAG_YA / 2)) - (KNOB_R + BOD / 2)),
        ("knob 12 (r6) -> B button", dist(ENC, (ABXY[0] - DIAG_XB / 2, ABXY[1])) - (KNOB_R + BOD / 2)),
        ("knob 12 (r6) -> window edge", ENC[0] - KNOB_R - (WIN_C[0] + WIN_W / 2)),
        ("knob 12 (r6) -> pill edge", (ENC[1] - KNOB_R) - (PILL[1] + PILL_GAP / 2 + PILL_WH[1] / 2)),
        ("enc window -> board top", (BH / 2) - (ENC[1] + ENC_WIN / 2)),
        ("SD body -> cart bay", (SD[0] - SD_BODY[0] / 2) - (CART_W / 2)),
        ("SD card plane clears mid-frame", Z_MID - (SD_Z + SD_WIN[1] / 2)),
        ("cart rear -> panel inner face", abs(Z_BACK - (Z_CART + CART_T))),
    ]
    ax = fig.add_axes([0.510, 0.045, 0.46, 0.25]); ax.axis("off")
    ax.set_title("CLEARANCE CHECK  (computed, mm)", fontsize=7.4, weight="bold",
                 pad=3, fontfamily="DejaVu Sans", color=INK)
    y = 0.90
    for name, v in rows:
        ok = v >= 0
        ax.text(0.02, y, name, fontsize=5.6, fontfamily="DejaVu Sans", color=INK)
        ax.text(0.70, y, f"{v:+6.2f}", fontsize=5.6, fontfamily="DejaVu Sans",
                color="#1c5c2c" if ok else NOTE, weight="bold")
        ax.text(0.82, y, "ok" if ok else "FAIL", fontsize=5.6, family="DejaVu Sans",
                color="#1c5c2c" if ok else NOTE)
        y -= 0.105

    pdf.savefig(fig); fig.savefig("/home/user/workspace/src/Mosaic/hardware/out/iso_p2.png", dpi=110)
    plt.close(fig)


# ---------------------------------------------------------------- page 3
def page3(pdf):
    fig = newpage()
    fig.text(0.03, 0.955, "CARTRIDGE  ·  BOTTOM EDGE  ·  battery envelope",
             fontsize=11.5, weight="bold", fontfamily="DejaVu Sans", color=INK)
    fig.text(0.03, 0.935,
             f"cart {CART_W} x {CART_H} x {CART_T:.3f} — sits wholly inside the back panel; "
             "the panel's 70 x 30 door is the cart cover",
             fontsize=6.4, fontfamily="DejaVu Sans", color=GREY)

    # --- cart module
    ax = fig.add_axes([0.03, 0.52, 0.34, 0.38]); ax.set_aspect("equal"); ax.axis("off")
    cart = gaps([rrect(CART_W, CART_H, 3.0)])
    plate(ax, cart, 0.0, CART_T, (0, 0), F_CART, S_CART, 0.6, zo=3)
    # pogo field on the front (top) face: 16 pads, 2 rows of 8
    for r in range(2):
        for c in range(8):
            x = -17.78 + c * 5.08; y = -2.5 + r * 3.2
            ax.add_patch(MPoly([pr(x - 0.8, y - 0.6, 0), pr(x + 0.8, y - 0.6, 0),
                                pr(x + 0.8, y + 0.6, 0), pr(x - 0.8, y + 0.6, 0)],
                               closed=True, facecolor=ACC, edgecolor="none", zorder=6))
    ax.set_title(f"cartridge  {CART_W} x {CART_H} x {CART_T:.3f}", fontsize=7.4,
                 weight="bold", pad=4, fontfamily="DejaVu Sans", color=INK)
    ax.text(0.5, -0.02, "16 pads on 2.54 (38.10 span), 5.0 row gap",
            transform=ax.transAxes, fontsize=5.4, ha="center", color=GREY,
            fontfamily="DejaVu Sans")
    ax.text(0.5, -0.09,
            f"front face lands at z = {Z_CART:.3f}; the CYD component band ends at "
            f"{CYD_COMP_BACK:.3f}\n→ {CART_CLASH:.2f} mm of the cart sits inside the CYD. "
            f"what fits in front of the CYD: {CART_FIT_T:.2f}",
            transform=ax.transAxes, fontsize=5.2, ha="center", color=NOTE,
            family="DejaVu Sans")
    ax.set_xlim(-70, 70); ax.set_ylim(-60, 46)

    # --- bottom edge elevation (outside view)
    ax = fig.add_axes([0.40, 0.50, 0.56, 0.40]); ax.set_aspect("equal"); ax.axis("off")
    L = W - H  # straight run
    ax.add_patch(plt.Rectangle((-L / 2, 0), L, D, facecolor="#f6f5f1",
                               edgecolor=INK, lw=0.8))
    # SD window at x = SD[0], centred on SD_Z from the face side
    ax.add_patch(plt.Rectangle((SD[0] - SD_WIN[0] / 2, D - SD_Z - SD_WIN[1] / 2),
                               SD_WIN[0], SD_WIN[1], facecolor="white",
                               edgecolor=INK, lw=0.7, hatch="////"))
    # cart bay opening (door)
    ax.add_patch(plt.Rectangle((-35, 0), 70, D, facecolor="none",
                               edgecolor=NOTE, lw=0.6, ls=(0, (5, 3))))
    ax.annotate(f"SD  {SD_WIN[0]} x {SD_WIN[1]}\ncentre {SD_Z:.1f} below face",
                xy=(SD[0], D - SD_Z), xytext=(SD[0] + 6, D + 22), fontsize=5.6,
                color=INK, arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY),
                fontfamily="DejaVu Sans")
    ax.annotate("cart door 70 x 30\n(back panel, 4 x M2)",
                xy=(-30, D / 2), xytext=(-95, D + 30), fontsize=5.6, color=NOTE,
                arrowprops=dict(arrowstyle="-", lw=0.4, color=NOTE),
                fontfamily="DejaVu Sans")
    ax.text(-L / 2, -8, "face side  z = 0", fontsize=5.4, color=GREY,
            fontfamily="DejaVu Sans")
    ax.text(-L / 2, D + 4, "back side  z = 21.55", fontsize=5.4, color=GREY,
            fontfamily="DejaVu Sans")
    ax.set_title("bottom wall, outside view  (straight run 114.5)",
                 fontsize=7.4, weight="bold", pad=4, fontfamily="DejaVu Sans", color=INK)
    ax.set_xlim(-112, 112); ax.set_ylim(-14, D + 46)

    # --- battery conflict panel
    ax = fig.add_axes([0.03, 0.06, 0.90, 0.34]); ax.set_aspect("equal"); ax.axis("off")
    # mid-frame pocket depth vs cell
    ax.add_patch(plt.Rectangle((0, 0), 90, T_MID, facecolor="#efece2",
                               edgecolor=INK, lw=0.6))
    ax.add_patch(plt.Rectangle((0, 0), 66, BAT[2], facecolor="none",
                               edgecolor=NOTE, lw=0.9, ls=(0, (4, 2))))
    ax.text(93, T_MID / 2, "6.64 available", fontsize=6, va="center",
            fontfamily="DejaVu Sans")
    ax.text(67, BAT[2] + 1.5, "10.0 cell", fontsize=6, color=NOTE,
            fontfamily="DejaVu Sans")
    ax.annotate("", xy=(0, BAT[2]), xytext=(0, T_MID),
                arrowprops=dict(arrowstyle="<->", lw=0.7, color=NOTE))
    ax.text(-2, (BAT[2] + T_MID) / 2, f"{BAT[2] - T_MID:.2f} over", fontsize=6.2,
            ha="right", va="center", color=NOTE, weight="bold",
            fontfamily="DejaVu Sans")
    ax.set_title("battery 65 x 35 x 10 behind the board: does not fit the 6.64 pocket",
                 fontsize=7.4, weight="bold", pad=4, fontfamily="DejaVu Sans",
                 color=NOTE, loc="left")
    ax.text(0, -9,
            "options:  (a) 65 x 35 x 6 cell  -> fits with 0.64 to spare, board stays whole\n"
            "          (b) form a 3.4 mm pocket into the back panel over 66 x 36  -> keeps this cell\n"
            "          (c) grow D to 25.0  -> every shell number changes",
            fontsize=5.8, va="top", fontfamily="DejaVu Sans", color=INK)
    ax.set_xlim(-40, 150); ax.set_ylim(-30, 20)

    pdf.savefig(fig); fig.savefig("/home/user/workspace/src/Mosaic/hardware/out/iso_p3.png", dpi=110)
    plt.close(fig)


def main():
    import os
    os.makedirs("/home/user/workspace/src/Mosaic/hardware/out", exist_ok=True)
    with PdfPages("/home/user/workspace/src/Mosaic/hardware/out/iso_layers.pdf") as pdf:
        page1(pdf); page2(pdf); page3(pdf)
    print(f"cart {CART_T:.3f}  z {Z_CART:.3f}..{Z_CART+CART_T:.3f}")
    print("wrote out/iso_layers.pdf")


if __name__ == "__main__":
    main()
