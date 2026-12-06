#!/usr/bin/env python3
"""pcb_iso.py — exploded isometric layer set, rev 3.

All geometry is imported from pcb_arch.py; nothing is typed twice.
Pages: 1 exploded stack + table, 2 layer detail + clearance check,
3 cart and the two open edges, 4 face layout 1:1 and the button stack section.
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.path import Path
from matplotlib.patches import PathPatch, Polygon as MPoly
from matplotlib.backends.backend_pdf import PdfPages

import pcb_arch as A

OUT = A.OUT
INK = "#141414"
F_FACE, S_FACE = "#eeede7", "#c8c5b8"
F_MEM,  S_MEM  = "#ded7c2", "#b9b19a"
F_CYD,  S_CYD  = "#c9d5d2", "#a2b2ae"
F_SPC,  S_SPC  = "#e4dfd0", "#bcb6a4"
F_PCB,  S_PCB  = "#4e7358", "#37543f"
F_MID,  S_MID  = "#d5cfbd", "#aca593"
F_BACK, S_BACK = "#e9e7e0", "#c2bfb2"
F_CART, S_CART = "#c39a3d", "#96742a"
F_BAT,  S_BAT  = "#8d99a6", "#6d7885"
ACC, NOTE, GREY = "#b5872f", "#8f1f1f", "#6b6860"

C30, S30 = math.cos(math.pi/6), 0.5
GAP = 34.0


def pr(x, y, z, off=(0.0, 0.0)):
    return ((x - y)*C30 + off[0], (x + y)*S30 + z + off[1])


def gaps(polys):
    return [polys[0]] + [list(reversed(p)) for p in polys[1:]]


def visible_edges(poly):
    n = len(poly); q = []
    for i in range(n):
        x1, y1 = poly[i]; x2, y2 = poly[(i+1) % n]
        if (y2 - y1) - (x2 - x1) > 1e-9:
            q.append((x1, y1, x2, y2))
    return q


def plate(ax, polys, z0, z1, off=(0, 0), fc=F_FACE, sc=S_FACE, lw=0.45,
          zo=1.0, alpha=1.0, edge=INK):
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
                           lw=lw, zorder=zo + 0.01, alpha=alpha))


def newpage(w=594.0, h=420.0):
    fig = plt.figure(figsize=(w/25.4, h/25.4))
    fig.patch.set_facecolor("white")
    return fig


# ---------------------------------------------------------------- layer defs
def face_polys():
    cut = [A.rrect(59.2, 44.8, 2.0, 0.0, 1.5), A.plus(A.DPARM, A.DLEN, *A.DPAD)]
    cut += [A.circle(A.BOD/2, A.ABXY[0]+dx, A.ABXY[1]+dy) for dx, dy in
            ((0, A.AB_XY[1]), (A.AB_XY[0], 0), (-A.AB_XY[0], 0), (0, -A.AB_XY[1]))]
    for s in A.SPK:
        pill, sl = A.slots(*s)
        cut += [pill] + sl
    for e in A.ENC:
        cut += [A.circle(A.KNOB_REC_D/2, *e), A.circle(A.SHAFT_D/2, *e)]
    return gaps([A.station()] + cut)


def mem_polys():
    return [A.rrect(*A.MEMB_DPAD, 3.0, *A.DPAD),
            A.rrect(*A.MEMB_ABXY, 3.0, *A.ABXY)]


def deck_polys():
    return [A.rrect(*A.MEMB_DPAD, 3.0, *A.DPAD),
            A.rrect(*A.MEMB_ABXY, 3.0, *A.ABXY)]


def cyd_polys():
    return gaps([A.rrect(85.91, 56.0, 2.0), A.rrect(58.22, 43.76, 0.5)])


def mid_polys():
    return gaps([A.MB,
                 A.rrect(A.CART_W+2, A.CART_D+2, 1.5, 0, -A.H/2 + A.CART_D/2),
                 A.rrect(A.BAT_POCKET[0], A.BAT_POCKET[1], 2.0, *A.BAT_C),
                 A.rrect(14.6, 14.6, 0.6, *A.ENC[0]),
                 A.rrect(14.6, 14.6, 0.6, *A.ENC[1])])


def board_polys():
    return gaps([A.MB,
                 A.rrect(A.ENC_WIN, A.ENC_WIN, 0.6, *A.ENC[0]),
                 A.rrect(A.ENC_WIN, A.ENC_WIN, 0.6, *A.ENC[1])])


def back_polys():
    return gaps([A.station(),
                 A.rrect(A.CART_DOOR[0], A.CART_DOOR[1], 1.5, 0,
                         -A.H/2 + A.CART_DOOR[1]/2 + 1.5)])


LAYERS = [
    ("1", "face plate", "304 #4", 0.0, A.T_FACE, face_polys, F_FACE, S_FACE,
     "window | plus d-pad | 4 x 10.36 | 2 speaker pills + slots | 2 knob counterbores"),
    ("2", "button deck", "FR4 1.6", A.Z_DECK, A.T_DECK, deck_polys, F_PCB, S_PCB,
     f"contact face at {A.F2PCB:.2f} from the front — the SNES number"),
    ("3", "CYD assembly", "ESP32-2432S028", A.Z_CYD, A.CYD_BACK - A.Z_CYD, cyd_polys,
     F_CYD, S_CYD, "85.91 x 56 | comps 3.20 (WROOM, USB-C, FPC)"),
    ("4", "mid-frame", "POM", A.Z_MID, A.T_SPACER, mid_polys, F_MID, S_MID,
     f"cart bay | cell pocket {A.BAT_POCKET[0]:.0f} x {A.BAT_POCKET[1]:.0f} through, {A.T_MID:.2f} deep"),
    ("5", "motherboard", "FR4 1.6", A.Z_BOARD, A.T_BOARD, board_polys, F_PCB, S_PCB,
     "no cell window, board is whole | 2 x 13.6 encoder windows | notch 62 x 22"),
    ("6", "battery", "3000 mAh LiPo", A.BAT_Z0, A.BAT_T, None, F_BAT, S_BAT,
     f"{A.BAT_W:.0f} x {A.BAT_H:.0f} x {A.BAT_T:.0f} — fixed, the shell follows it"),
    ("7", "back panel", "304 #4", A.Z_BACK, A.T_BACK, back_polys, F_BACK, S_BACK,
     "cart door 70 x 22 | 6 x M2"),
]


def bat_polys():
    return gaps([A.rrect(A.BAT_W, A.BAT_H, 3.0, *A.BAT_C)])


def polys_of(L):
    return bat_polys() if L[5] is None else L[5]()


# ---------------------------------------------------------------- page 1
def page1(pdf):
    fig = newpage()
    ax = fig.add_axes([0.02, 0.04, 0.60, 0.86])
    ax.set_aspect("equal"); ax.axis("off")
    ax.text(0.0, 1.045, "EXPLODED STACK  ·  front at the bottom left, back at the top right",
            transform=ax.transAxes, fontsize=11.5, weight="bold",
            fontfamily="DejaVu Sans", color=INK)
    ax.text(0.0, 1.012, "1:1 on A2.  the 34 mm gap between layers is graphic; the Z column is the truth.",
            transform=ax.transAxes, fontsize=6.4, fontfamily="DejaVu Sans", color=GREY)

    ez, z = [], 0.0
    for L in LAYERS:
        ez.append(z); z += L[4] + GAP

    for i in range(len(LAYERS) - 1, -1, -1):
        num, name, mat, z0, t, fn, fc, sc, _ = LAYERS[i]
        plate(ax, polys_of(LAYERS[i]), ez[i], ez[i] + max(t, 0.35), (0, 0), fc, sc,
              0.5, zo=10 + i, alpha=0.95)

    ax.set_xlim(-104, 118); ax.set_ylim(-62, ez[-1] + 46)

    # table, right side
    ax2 = fig.add_axes([0.655, 0.10, 0.325, 0.80]); ax2.axis("off")
    ax2.set_xlim(0, 1); ax2.set_ylim(0, 1)
    ax2.text(0.0, 0.985, "STACK  (mm, from the front outer surface)", fontsize=7.6,
             weight="bold", fontfamily="DejaVu Sans", color=INK)
    ax2.plot([0, 1], [0.962, 0.962], lw=0.5, color=GREY)
    y = 0.935
    for num, name, mat, z0, t, fn, fc, sc, note in LAYERS:
        ax2.text(0.00, y, num, fontsize=6.6, weight="bold", color=INK, fontfamily="DejaVu Sans")
        ax2.text(0.05, y, name, fontsize=6.6, color=INK, fontfamily="DejaVu Sans")
        ax2.text(0.40, y, f"{z0:6.3f}-{z0+t:6.3f}", fontsize=6.4, color=INK, fontfamily="DejaVu Sans")
        ax2.text(0.66, y, f"{t:5.3f}", fontsize=6.4, color=INK, fontfamily="DejaVu Sans")
        ax2.text(0.82, y, mat, fontsize=5.8, color=GREY, fontfamily="DejaVu Sans")
        ax2.text(0.05, y - 0.019, note, fontsize=5.2, color=GREY, fontfamily="DejaVu Sans")
        y -= 0.062
    ax2.text(0.0, y - 0.01, f"D = {A.D_TOTAL:.3f}  →  band developed width, closure exact",
             fontsize=7.0, weight="bold", color=INK, fontfamily="DejaVu Sans")
    y -= 0.055
    for line in [
        f"button contact  F2PCB = {A.F2PCB:.2f} from the front face (SNES donor)",
        f"membrane foot at {A.Z_MEM_FOOT:.3f}; button body {A.BUTTON_BODY:.3f} under the plate",
        f"cell {A.BAT_W:.0f} x {A.BAT_H:.0f} x {A.BAT_T:.0f} at z {A.BAT_Z0:.3f}-{A.BAT_Z1:.3f}",
        f"  the mid-frame is the pocket: {A.T_MID:.2f} deep, {A.BAT_POCKET[0]:.0f} x {A.BAT_POCKET[1]:.0f} through",
        f"  {A.CELL_TO_BOARD:.2f} behind the board, {A.Z_BACK-A.BAT_Z1:.2f} off the panel — D = {A.D_TOTAL:.2f}",
        f"cart {A.CART_T:.2f} at z {A.Z_CART:.3f}-{A.Z_CART+A.CART_T:.3f}",
    ]:
        ax2.text(0.0, y, line, fontsize=5.6, color=INK, fontfamily="DejaVu Sans")
        y -= 0.028
    pdf.savefig(fig); fig.savefig(f"{OUT}/iso_p1.png", dpi=110); plt.close(fig)


# ---------------------------------------------------------------- page 2
def page2(pdf):
    fig = newpage()
    fig.text(0.03, 0.955, "LAYER DETAIL  ·  each plate alone, same isometric, same scale",
             fontsize=11.5, weight="bold", fontfamily="DejaVu Sans", color=INK)
    fig.text(0.03, 0.935, "no side-wall section, no hidden lines; every outline is generated by pcb_arch.py",
             fontsize=6.4, fontfamily="DejaVu Sans", color=GREY)
    cells = [(0.025, 0.640, 0.225, 0.27), (0.255, 0.640, 0.225, 0.27),
             (0.485, 0.640, 0.225, 0.27), (0.715, 0.640, 0.255, 0.27),
             (0.025, 0.345, 0.225, 0.27), (0.255, 0.345, 0.225, 0.27),
             (0.485, 0.345, 0.225, 0.27)]
    for k, L in enumerate(LAYERS):
        num, name, mat, z0, t, fn, fc, sc, note = L
        ax = fig.add_axes(cells[k]); ax.set_aspect("equal"); ax.axis("off")
        plate(ax, polys_of(L), 0.0, max(t, 0.9), (0, 0), fc, sc, 0.55)
        ax.set_xlim(-108, 108); ax.set_ylim(-64, 66)
        ax.set_title(f"{num}  {name}   {t:.3f}   [{mat}]", fontsize=7.2,
                     weight="bold", color=INK, pad=3, fontfamily="DejaVu Sans")
        ax.text(0.5, -0.06, note, transform=ax.transAxes, fontsize=4.9, ha="center",
                color=GREY, fontfamily="DejaVu Sans")

    def dist(a, b): return math.hypot(a[0]-b[0], a[1]-b[1])
    rows = [
        ("knob 18 -> Y button edge", dist(A.ENC[1], (A.ABXY[0], A.ABXY[1]+A.AB_XY[1])) - (A.KNOB_D/2 + A.BOD/2)),
        ("knob 18 -> window edge", abs(A.ENC[1][0]) - A.KNOB_D/2 - 29.6),
        ("knob 18 -> cell pocket", abs(A.ENC[1][0]) - A.KNOB_D/2 - A.BAT_W/2),
        ("speaker -> window edge", abs(A.SPK[1][0]) - A.SPK_W/2 - 29.6),
        ("speaker -> plate land", (A.H/2 - A.T_FACE) - (A.SPK[0][1] + A.SPK_H/2)),
        ("encoder window -> cell pocket", (abs(A.ENC[1][0]) - A.ENC_WIN/2) - A.BAT_W/2),
        ("cell -> cart bay land", (A.BAT_C[1]-A.BAT_H/2) - (-A.H/2 + A.CART_D)),
        ("cell -> board back", A.BAT_Z0 - A.Z_BOARD_B),
        ("cell rear -> panel", A.Z_BACK - A.BAT_Z1),
        ("deck rear -> spacer pocket", A.Z_DECK_B - A.Z_MID),
        ("START-SELECT centres", A.SS_TOP[1][0] - A.SS_TOP[0][0] - A.SS_CAP),
        ("cart front -> board front", A.Z_BOARD - A.Z_CART),
    ]
    ax = fig.add_axes([0.715, 0.055, 0.265, 0.255]); ax.axis("off")
    ax.set_xlim(0, 1); ax.set_ylim(0, 1)
    ax.text(0.0, 0.98, "CLEARANCE CHECK  (computed)", fontsize=7.0, weight="bold",
            color=INK, fontfamily="DejaVu Sans")
    y = 0.88
    for nm, v in rows:
        ok = v >= 0
        ax.text(0.0, y, nm, fontsize=5.3, color=INK, fontfamily="DejaVu Sans")
        ax.text(0.855, y, f"{v:+6.2f}", fontsize=5.3, weight="bold",
                color="#1c5c2c" if ok else NOTE, fontfamily="DejaVu Sans")
        ax.text(0.945, y, "ok" if ok else "FAIL", fontsize=5.0,
                color="#1c5c2c" if ok else NOTE, fontfamily="DejaVu Sans")
        y -= 0.072
    pdf.savefig(fig); fig.savefig(f"{OUT}/iso_p2.png", dpi=110); plt.close(fig)


# ---------------------------------------------------------------- page 3
def page3(pdf):
    fig = newpage()
    fig.text(0.03, 0.955, "CARTRIDGE and the two open edges", fontsize=11.5,
             weight="bold", fontfamily="DejaVu Sans", color=INK)
    fig.text(0.03, 0.935,
             f"cart {A.CART_W:.0f} x {A.CART_D:.0f} x {A.CART_T:.2f}; door {A.CART_DOOR[0]:.0f} x {A.CART_DOOR[1]:.0f} in the back panel",
             fontsize=6.4, fontfamily="DejaVu Sans", color=GREY)

    ax = fig.add_axes([0.03, 0.46, 0.30, 0.44]); ax.set_aspect("equal"); ax.axis("off")
    plate(ax, gaps([A.rrect(A.CART_W, A.CART_D, 3.0)]), 0.0, A.CART_T, (0, 0),
          F_CART, S_CART, 0.6)
    for r in range(2):
        for c in range(8):
            x = -17.78 + c*5.08; y = -2.5 + r*3.2
            ax.add_patch(MPoly([pr(x-0.8, y-0.6, 0), pr(x+0.8, y-0.6, 0),
                                pr(x+0.8, y+0.6, 0), pr(x-0.8, y+0.6, 0)],
                               closed=True, facecolor=ACC, edgecolor="none", zorder=6))
    ax.set_title(f"cartridge  {A.CART_W:.0f} x {A.CART_D:.0f} x {A.CART_T:.2f}",
                 fontsize=7.4, weight="bold", pad=4, fontfamily="DejaVu Sans", color=INK)
    ax.text(0.5, -0.03, "16 pads on 2.54 (38.10), 5.0 row gap, pogo-side up",
            transform=ax.transAxes, fontsize=5.4, ha="center", color=GREY,
            fontfamily="DejaVu Sans")
    ax.set_xlim(-68, 68); ax.set_ylim(-58, 44)

    # bottom edge, outside view
    L = A.W - A.H
    ax = fig.add_axes([0.36, 0.56, 0.60, 0.34]); ax.set_aspect("equal"); ax.axis("off")
    ax.add_patch(plt.Rectangle((-L/2, 0), L, A.D_TOTAL, facecolor="#f6f5f1",
                               edgecolor=INK, lw=0.8))
    ax.add_patch(plt.Rectangle((A.SD[0]-A.SD_WIN[0]/2, A.D_TOTAL-A.SD_Z-A.SD_WIN[1]/2),
                               A.SD_WIN[0], A.SD_WIN[1], facecolor="white",
                               edgecolor=INK, lw=0.7, hatch="////"))
    ax.add_patch(plt.Rectangle((-A.CART_DOOR[0]/2 + 0, 0), A.CART_DOOR[0], A.D_TOTAL,
                               facecolor="none", edgecolor=NOTE, lw=0.6, ls=(0, (5, 3))))
    ax.annotate(f"SD {A.SD_WIN[0]:.0f} x {A.SD_WIN[1]:.1f}, centre {A.SD_Z:.1f} below the face",
                xy=(A.SD[0], A.D_TOTAL-A.SD_Z), xytext=(A.SD[0]+8, A.D_TOTAL+20),
                fontsize=5.4, color=INK, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
    ax.annotate(f"cart door {A.CART_DOOR[0]:.0f} x {A.CART_DOOR[1]:.0f}",
                xy=(-20, A.D_TOTAL/2), xytext=(-104, A.D_TOTAL+30), fontsize=5.4,
                color=NOTE, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=NOTE))
    ax.text(-L/2, -7, "face  z = 0", fontsize=5.2, color=GREY, fontfamily="DejaVu Sans")
    ax.text(-L/2, A.D_TOTAL+3, f"back  z = {A.D_TOTAL:.2f}", fontsize=5.2, color=GREY,
            fontfamily="DejaVu Sans")
    ax.set_title("bottom wall, outside  (straight run 114.5)", fontsize=7.4, weight="bold",
                 pad=4, fontfamily="DejaVu Sans", color=INK)
    ax.set_xlim(-112, 112); ax.set_ylim(-13, A.D_TOTAL+42)

    # top edge, outside view
    ax = fig.add_axes([0.36, 0.10, 0.60, 0.34]); ax.set_aspect("equal"); ax.axis("off")
    ax.add_patch(plt.Rectangle((-L/2, 0), L, A.D_TOTAL, facecolor="#f6f5f1",
                               edgecolor=INK, lw=0.8))
    ax.add_patch(plt.Rectangle((A.USB_C[0]-A.USB_C[2]/2, A.D_TOTAL-13-1.8), A.USB_C[2], 3.6,
                               facecolor="white", edgecolor=INK, lw=0.7, hatch="////"))
    for u, _ in A.SS_TOP:
        ax.add_patch(plt.Circle((u, A.D_TOTAL-13), A.SS_CAP/2 + 0.2, facecolor="white",
                                edgecolor=INK, lw=0.7))
    ax.add_patch(plt.Circle((A.PWR[0], A.D_TOTAL-13), 3.2, facecolor="white",
                            edgecolor=INK, lw=0.7))
    ax.annotate("USB-C", xy=(A.USB_C[0], A.D_TOTAL-13), xytext=(A.USB_C[0]-22, A.D_TOTAL+16),
                fontsize=5.4, color=INK, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
    ax.annotate("START  SELECT", xy=(47.5, A.D_TOTAL-13), xytext=(63, A.D_TOTAL+22),
                fontsize=5.4, color=NOTE, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=NOTE))
    ax.annotate("power", xy=(A.PWR[0], A.D_TOTAL-13), xytext=(A.PWR[0]-4, A.D_TOTAL+7),
                fontsize=5.4, color=INK, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
    ax.set_title("top wall, outside  — START/SELECT are here, on D3, not on the face",
                 fontsize=7.4, weight="bold", pad=4, fontfamily="DejaVu Sans", color=INK)
    ax.text(-L/2, -7, "face  z = 0", fontsize=5.2, color=GREY, fontfamily="DejaVu Sans")
    ax.set_xlim(-112, 112); ax.set_ylim(-13, A.D_TOTAL+44)
    pdf.savefig(fig); fig.savefig(f"{OUT}/iso_p3.png", dpi=110); plt.close(fig)


# ---------------------------------------------------------------- page 4
def page4(pdf):
    fig = newpage()
    fig.text(0.03, 0.955, "FACE  ·  plan 1:1, all cutouts  ·  and the button stack",
             fontsize=11.5, weight="bold", fontfamily="DejaVu Sans", color=INK)
    fig.text(0.03, 0.935,
             "plus-shaped d-pad, counterbored knobs, two speaker pills with +-40 deg slot pairs, "
             "START/SELECT on the top edge (shown dashed)",
             fontsize=6.2, fontfamily="DejaVu Sans", color=GREY)

    ax = fig.add_axes([0.03, 0.30, 0.62, 0.60]); ax.set_aspect("equal"); ax.axis("off")
    for p in [A.station()] + face_cutouts():
        ax.add_patch(MPoly(p, closed=True, fill=False, edgecolor=INK, lw=0.6))
    # window hatch
    ax.add_patch(MPoly(A.rrect(59.2, 44.8, 2.0, 0.0, 1.5), closed=True,
                       facecolor="#dfe7e5", edgecolor=INK, lw=0.6))
    ax.text(0, 1.5, "CYD window\n59.2 x 44.8", fontsize=6, ha="center", va="center",
            color=GREY, fontfamily="DejaVu Sans")
    ax.text(*A.DPAD, "D+\n7.80 arms\n24.20 span", fontsize=5.2, ha="center", va="center",
            color=INK, fontfamily="DejaVu Sans")
    for s in A.SPK:
        ax.text(s[0], s[1], "spk\n10 x 15", fontsize=4.8, ha="center", va="center",
                color=INK, fontfamily="DejaVu Sans")
    for e in A.ENC:
        ax.text(e[0], e[1]-13, "knob 18\ncbore 19 x 1.2", fontsize=4.8, ha="center",
                va="top", color=INK, fontfamily="DejaVu Sans")
    for (u, v) in A.SS_TOP:
        ax.plot([u - A.SS_CAP/2, u + A.SS_CAP/2], [A.H/2, A.H/2], color=NOTE, lw=1.6)
        ax.plot([u, u], [A.H/2, A.H/2 - 2.2], color=NOTE, lw=0.5)
    ax.text(47.5, A.H/2 - 2.6, "START / SELECT cut in the top edge", fontsize=5.0,
            ha="center", va="top", color=NOTE, fontfamily="DejaVu Sans")
    ax.text(0, -28.5, "B/C bores  3.00 H7 at x = +-45   ·   rotation slot 6 x 3 at y = -24",
            fontsize=5.2, ha="center", color=GREY, fontfamily="DejaVu Sans")
    ax.set_xlim(-92, 92); ax.set_ylim(-34, 34)

    # section through the d-pad
    ax = fig.add_axes([0.69, 0.42, 0.28, 0.42]); ax.axis("off")
    ax.set_xlim(0, 12); ax.set_ylim(-1.2, 10.4)
    bands = [
        (0.0, A.T_FACE, "#eeede7", "face plate 1.905"),
        (A.Z_MEM_FOOT, A.Z_MEM_FOOT + A.T_SHEET, "#ded7c2", "membrane sheet 0.50"),
        (A.Z_MEM_FOOT + A.T_SHEET, A.Z_MEM_FOOT + A.T_SHEET + A.T_DOME, "#cfc5a8", "dome 1.60"),
        (A.Z_DECK, A.Z_DECK + A.T_DECK, "#4e7358", "deck 1.60"),
        (A.Z_MID, A.Z_BOARD, "#d5cfbd", "mid-frame 3.50"),
        (A.Z_BOARD, A.Z_BOARD_B, "#37543f", "board 1.60"),
    ]
    for z0, z1, c, lab in bands:
        ax.add_patch(plt.Rectangle((1.0, z0), 6.0, z1-z0, facecolor=c, edgecolor=INK, lw=0.5))
    ax.annotate("", xy=(9.4, 0.0), xytext=(9.4, A.Z_DECK),
                arrowprops=dict(arrowstyle="<->", lw=0.8, color=NOTE))
    ax.text(9.6, A.Z_DECK/2, f"F2PCB\n{A.F2PCB:.2f}", fontsize=6.4, color=NOTE,
            va="center", weight="bold", fontfamily="DejaVu Sans")
    ax.annotate("", xy=(8.0, A.T_FACE), xytext=(8.0, A.Z_MEM_FOOT),
                arrowprops=dict(arrowstyle="<->", lw=0.6, color=GREY))
    ax.text(8.1, (A.T_FACE+A.Z_MEM_FOOT)/2, f"button\n{A.BUTTON_BODY:.2f}", fontsize=5.2,
            color=GREY, va="center", fontfamily="DejaVu Sans")
    ax.text(4.0, A.Z_MEM_FOOT + 0.05, "carbon pad on the deck", fontsize=4.6, ha="center",
            color=INK, fontfamily="DejaVu Sans")
    ax.set_title("SNES button stack, section", fontsize=7.4, weight="bold", pad=4,
                 fontfamily="DejaVu Sans", color=INK)
    ax.text(0.02, -0.06, "the donor membrane sits on a deck held at 7.00 by the mid-frame;\n"
                         "the plate-to-membrane gap is the donor's own button body",
            transform=ax.transAxes, fontsize=5.0, color=GREY, fontfamily="DejaVu Sans")

    # battery section
    ax = fig.add_axes([0.30, 0.05, 0.62, 0.22]); ax.axis("off")
    ax.set_xlim(-6, 98); ax.set_ylim(11.5, 26.0)
    ax.add_patch(plt.Rectangle((0, A.Z_BOARD), 44, A.T_BOARD, facecolor="#37543f", edgecolor=INK, lw=0.5))
    ax.add_patch(plt.Rectangle((0, A.Z_BOARD_B), 44, A.T_MID, facecolor="#d5cfbd", edgecolor=INK, lw=0.5))
    ax.add_patch(plt.Rectangle((8, A.Z_BOARD_B), 30, A.T_MID, facecolor="white", edgecolor=GREY, lw=0.4, hatch="///"))
    ax.add_patch(plt.Rectangle((8, A.BAT_Z0), 30, A.BAT_T, facecolor="#8d99a6", edgecolor=INK, lw=0.6))
    ax.add_patch(plt.Rectangle((0, A.Z_BACK), 44, A.T_BACK, facecolor="#e9e7e0", edgecolor=INK, lw=0.5))
    ax.annotate(f"mid-frame {A.T_MID:.2f}: the pocket and the stiff member",
                xy=(33, A.Z_BOARD_B + 1.0), xytext=(47, A.Z_BOARD_B + 4.2), fontsize=5.2,
                color=INK, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
    ax.annotate(f"cell {A.BAT_T:.0f}", xy=(10, A.BAT_Z0 + 6.5), xytext=(0.0, A.BAT_Z0 + 1.2),
                fontsize=5.2, color=INK, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.4, color=GREY))
    ax.annotate(f"{A.Z_BACK-A.BAT_Z1:.2f} off the panel inner face", xy=(26, A.BAT_Z1),
                xytext=(47, A.BAT_Z1 - 1.6), fontsize=5.0, color=NOTE, fontfamily="DejaVu Sans",
                arrowprops=dict(arrowstyle="-", lw=0.35, color=NOTE))
    ax.set_title("battery section — the mid-frame is the pocket", fontsize=7.4, weight="bold",
                 pad=3, fontfamily="DejaVu Sans", color=INK, loc="left")
    pdf.savefig(fig); fig.savefig(f"{OUT}/iso_p4.png", dpi=110); plt.close(fig)


def face_cutouts():
    out = [A.rrect(59.2, 44.8, 2.0, 0.0, 1.5), A.plus(A.DPARM, A.DLEN, *A.DPAD)]
    out += [A.circle(A.BOD/2, A.ABXY[0]+dx, A.ABXY[1]+dy) for dx, dy in
            ((0, A.AB_XY[1]), (A.AB_XY[0], 0), (-A.AB_XY[0], 0), (0, -A.AB_XY[1]))]
    for s in A.SPK:
        pill, sl = A.slots(*s)
        out += [pill] + sl
    for e in A.ENC:
        out += [A.circle(A.KNOB_REC_D/2, *e), A.circle(A.SHAFT_D/2, *e)]
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    rep = A.build_report()
    with PdfPages(f"{OUT}/iso_layers.pdf") as pdf:
        page1(pdf); page2(pdf); page3(pdf); page4(pdf)
    print("fit_failures:", rep["fit_failures"])
    print(f"cell {rep['battery']['cell']} z {rep['battery']['z']} mid {rep['battery']['mid_frame']:.2f}")
    print("wrote out/iso_layers.pdf")


if __name__ == "__main__":
    main()
