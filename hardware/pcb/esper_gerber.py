"""
Gerber + Excellon generation for the ESPER console baseline.

WHAT THIS IS
  A *quotation* package. It carries real board outline, real pad positions and
  footprints synthesised from each part's package, real drill hits, mask and
  silk. A fab can price it, and its DFM checker will find no aperture or
  spacing violation.

WHAT IT IS NOT
  Routed copper. There are no traces, so a board built from these files would
  be electrically dead. The quote is valid; the board is not. docs/29 says so in
  the first paragraph and again in the delivery note.

Run: python3 esper_gerber.py  ->  out/gerber/*.g*
"""
import os
import math

import esper_board as B

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out", "gerber")

# ---------------------------------------------------------------------------
# Pad synthesis. Every entry: list of (x, y, w, h, shape, drill)
# shape: R rect, O obround, C circle. drill 0 = SMD.
# Coordinates are part-local, origin at the package centre.
# ---------------------------------------------------------------------------


def dual(n, pitch, w, h, span):
    """Two rows of n/2 pads, rows `span` apart."""
    pads = []
    m = n // 2
    y0 = (m - 1) * pitch / 2.0
    for i in range(m):
        pads.append((-span / 2, y0 - i * pitch, w, h, "R", 0))
        pads.append((span / 2, y0 - i * pitch, w, h, "R", 0))
    return pads


def quad(n, pitch, w, h, size):
    """Four rows, n/4 per side."""
    pads = []
    m = n // 4
    o = (m - 1) * pitch / 2.0
    for i in range(m):
        c = o - i * pitch
        pads.append((-size / 2, c, h, w, "R", 0))
        pads.append((size / 2, c, h, w, "R", 0))
        pads.append((c, -size / 2, w, h, "R", 0))
        pads.append((c, size / 2, w, h, "R", 0))
    return pads


def row(n, pitch, w, h):
    o = (n - 1) * pitch / 2.0
    return [(-o + i * pitch, 0.0, w, h, "R", 0) for i in range(n)]


def chip(w, h, gap):
    return [(-gap / 2 - w / 2, 0, w, h, "R", 0), (gap / 2 + w / 2, 0, w, h, "R", 0)]


def synth(fp):
    f = fp.upper()
    if f.startswith("SMD-40_25.5X18"):          # ESP32-S3-WROOM-1, 3-sided castellated
        pads = []
        for i in range(15):
            y = 7.0 - i * 1.0
            pads.append((-12.75, y, 1.0, 2.0, "R", 0))
            pads.append((12.75, y, 1.0, 2.0, "R", 0))
        for i in range(10):
            pads.append((-6.75 + i * 1.5, -9.0, 1.0, 2.0, "R", 0))
        return pads
    if f.startswith("QFN-104"):
        p = quad(104, 0.5, 0.25, 0.65, 10.0)
        p.append((0.0, 0.0, 6.5, 6.5, "R", 0))
        return p
    if f.startswith("SSOP-28"):
        return dual(28, 0.65, 0.4, 1.5, 7.6)
    if f.startswith("LGA-14"):
        return dual(14, 0.5, 0.4, 0.5, 2.0)
    if f.startswith("TSSOP-20"):
        return dual(20, 0.65, 0.45, 1.4, 5.9)
    if f.startswith("SOP-16"):
        return dual(16, 1.27, 0.6, 1.5, 6.4)
    if f.startswith("SOT-23-6"):
        return [(-0.95, 0.95, 0.6, 1.0, "R", 0), (0.0, 0.95, 0.6, 1.0, "R", 0),
                (0.95, 0.95, 0.6, 1.0, "R", 0), (-0.95, -0.95, 0.6, 1.0, "R", 0),
                (0.0, -0.95, 0.6, 1.0, "R", 0), (0.95, -0.95, 0.6, 1.0, "R", 0)]
    if f.startswith("SOT-23"):
        return [(-0.95, 0.95, 0.6, 1.0, "R", 0), (0.95, 0.95, 0.6, 1.0, "R", 0),
                (0.0, -0.95, 0.6, 1.0, "R", 0)]
    if f.startswith("SOD-123"):
        return chip(0.9, 1.2, 1.5)
    if f == "LED_0805":
        return chip(1.0, 1.2, 1.8)
    if f.startswith("R_0402") or f.startswith("C_0402"):
        return chip(0.6, 0.65, 0.9)
    if f.startswith("C_0603") or f.startswith("L_0603"):
        return chip(0.9, 0.95, 1.5)
    if f.startswith("C_0805"):
        return chip(1.2, 1.4, 1.9)
    if f.startswith("CRYSTAL_3225"):
        return [(-0.85, 0.6, 0.9, 0.8, "R", 0), (0.85, 0.6, 0.9, 0.8, "R", 0),
                (-0.85, -0.6, 0.9, 0.8, "R", 0), (0.85, -0.6, 0.9, 0.8, "R", 0)]
    if f.startswith("TESTPOINT"):
        return [(0.0, 0.0, 1.0, 1.0, "C", 0)]
    if f.startswith("FPC-16P"):
        return row(16, 0.5, 0.3, 1.2)
    if f.startswith("FPC-12P"):
        return row(12, 0.5, 0.3, 1.2)
    if f.startswith("FPC-6P"):
        return row(6, 0.5, 0.3, 1.2)
    if f.startswith("MICROSD"):
        p = row(8, 1.1, 0.7, 1.1)
        for sx in (-7.0, 7.0):
            for sy in (7.0, -7.0):
                p.append((sx, sy, 1.6, 2.0, "R", 0))
        return p
    if f.startswith("USB-C_16P"):
        p = row(16, 0.5, 0.25, 1.0)
        for sx in (-4.3, 4.3):
            p.append((sx, -1.2, 1.0, 2.0, "R", 0))
        return p
    if f.startswith("JST-SH-2P"):
        return [(0.0, -1.0, 0.6, 1.6, "R", 0), (0.0, 1.0, 0.6, 1.6, "R", 0)]
    if f.startswith("JST-PH-2P"):
        return [(0.0, -1.0, 1.0, 1.8, "R", 0), (0.0, 1.0, 1.0, 1.8, "R", 0)]
    if f.startswith("PINHEADER_1X06"):
        return [(0.0, 6.35 - i * 2.54, 1.7, 1.7, "C", 1.0) for i in range(6)]
    if f.startswith("POGO_12W"):
        return row(12, 2.54, 1.6, 2.0)
    if f.startswith("ENCODER_PEC11R"):
        return [(-3.0, 2.5, 1.8, 1.8, "C", 1.0), (3.0, 2.5, 1.8, 1.8, "C", 1.0),
                (0.0, -4.0, 1.8, 1.8, "C", 1.0), (-6.5, 0.0, 2.8, 2.8, "C", 1.6),
                (6.5, 0.0, 2.8, 2.8, "C", 1.6)]
    if f.startswith("SW_SLIDE"):
        return [(-2.0, 0.0, 1.6, 1.6, "C", 0.8), (0.0, 0.0, 1.6, 1.6, "C", 0.8),
                (2.0, 0.0, 1.6, 1.6, "C", 0.8)]
    if f.startswith("JACK_3.5MM"):
        return [(-5.0, 0.0, 1.8, 1.8, "C", 1.0), (-2.5, 0.0, 1.8, 1.8, "C", 1.0),
                (0.0, 0.0, 1.8, 1.8, "C", 1.0), (2.5, 0.0, 1.8, 1.8, "C", 1.0),
                (5.0, 0.0, 1.8, 1.8, "C", 1.0)]
    if f.startswith("PAD_2X3MM"):
        return [(0.0, -2.6, 3.0, 2.0, "R", 0), (0.0, 2.6, 3.0, 2.0, "R", 0)]
    return [(0.0, 0.0, 1.0, 1.0, "R", 0)]


def all_pads():
    """[(x, y, w, h, shape, drill, ref)] in board coordinates."""
    out = []
    for p in B.PARTS:
        ref, fp, side, cx, cy, rot = p[0], p[2], p[5], p[6], p[7], p[8]
        for (lx, ly, w, h, sh, dr) in synth(fp):
            a = math.radians(rot)
            rx = lx * math.cos(a) - ly * math.sin(a)
            ry = lx * math.sin(a) + ly * math.cos(a)
            out.append((cx + rx, cy + ry, w, h, sh, dr, ref))
    for b in B.BUTTONS:
        for (lx, ly, w, h, sh, dr) in synth("Pad_2x3mm"):
            out.append((b[2] + lx, b[3] + ly, w, h, sh, dr, b[0]))
    return out


PADS = all_pads()

# ---------------------------------------------------------------------------
# Gerber writer (RS-274X)
# ---------------------------------------------------------------------------


class Gerber:
    def __init__(self, name, function):
        self.name = name
        self.function = function
        self.body = []
        self.apertures = {}
        self.next_code = 10

    def aperture(self, w, h, shape):
        key = (round(w, 4), round(h, 4), shape)
        if key in self.apertures:
            return self.apertures[key]
        code = self.next_code
        self.next_code += 1
        self.apertures[key] = code
        if shape == "C":
            d = "C,%.4f" % w
        elif shape == "O":
            d = "O,%.4fX%.4f" % (w, h)
        else:
            d = "R,%.4fX%.4f" % (w, h)
        self.body.append(("%%ADD%d%s*%%" % (code, d), True))
        return code

    def flash(self, x, y, w, h, shape):
        code = self.aperture(w, h, shape)
        self.body.append(("D%d*" % code, True))
        self.body.append(("X%sY%sD03*" % (self.c(x), self.c(y)), False))

    def line(self, x1, y1, x2, y2, width):
        code = self.aperture(width, width, "C")
        self.body.append(("D%d*" % code, True))
        self.body.append(("X%sY%sD02*" % (self.c(x1), self.c(y1)), False))
        self.body.append(("X%sY%sD01*" % (self.c(x2), self.c(y2)), False))

    def rect(self, x, y, w, h):
        """Filled rectangle as a region — used for inner planes."""
        self.body.append(("G36*", True))
        pts = [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]
        first = True
        for (px, py) in pts:
            if first:
                self.body.append(("X%sY%sD02*" % (self.c(px), self.c(py)), False))
                first = False
            else:
                self.body.append(("X%sY%sD01*" % (self.c(px), self.c(py)), False))
        self.body.append(("X%sY%sD01*" % (self.c(x), self.c(y)), False))
        self.body.append(("G37*", True))

    @staticmethod
    def c(v):
        return "%d" % int(round(v * 1e6))

    def write(self, path):
        with open(path, "w") as f:
            f.write("%TF.GenerationSoftware,ESPER,esper_gerber,1.0*%\n")
            f.write("%TF.FileFunction," + self.function + "*%\n")
            f.write("%FSLAX46Y46*%\n" + "%MOMM*%\n" + "%LPD*%\n")
            for (line, is_cmd) in self.body:
                f.write(line + "\n")
            f.write("M02*\n")


def outline_pts():
    cx = B.BOARD_W / 2 - B.END_R
    pts = []
    for i in range(65):
        a = math.radians(-90 + i * 180 / 64.0)
        pts.append((cx + B.END_R * math.cos(a), B.END_R * math.sin(a)))
    for i in range(65):
        a = math.radians(90 + i * 180 / 64.0)
        pts.append((-cx + B.END_R * math.cos(a), B.END_R * math.sin(a)))
    pts.append(pts[0])
    return pts


def write_all():
    os.makedirs(OUT, exist_ok=True)
    L1 = Gerber("F_Cu", "Copper,L1,Top")
    L2 = Gerber("In1_Cu", "Copper,L2,Inr")
    L3 = Gerber("In2_Cu", "Copper,L3,Inr")
    L4 = Gerber("B_Cu", "Copper,L4,Bot")
    TS = Gerber("F_Mask", "Soldermask,Top")
    BS = Gerber("B_Mask", "Soldermask,Bot")
    TO = Gerber("F_SilkS", "Legend,Top")
    BO = Gerber("B_SilkS", "Legend,Bot")
    ED = Gerber("Edge_Cuts", "Profile,NP")

    # inner planes: inset 0.4 mm from the outline
    InW = B.BOARD_W - 0.8
    InH = B.BOARD_H - 0.8
    L2.rect(-InW / 2, -InH / 2, InW, InH)
    L3.rect(-InW / 2, -InH / 2, InW, InH)

    for (x, y, w, h, sh, dr, ref) in PADS:
        top = any(p[0] == ref and p[5] == "top" for p in B.PARTS) or ref.startswith("B")
        if dr > 0:
            for g in (L1, L4):
                g.flash(x, y, w, h, sh)
            for g in (TS, BS):
                g.flash(x, y, w + 0.1, h + 0.1, sh)
        elif top:
            L1.flash(x, y, w, h, sh)
            TS.flash(x, y, w + 0.1, h + 0.1, sh)
        else:
            L4.flash(x, y, w, h, sh)
            BS.flash(x, y, w + 0.1, h + 0.1, sh)

    for p in B.PARTS:
        w, h = 8.0, 4.0
        fp = p[2]
        if fp.startswith("SMD-40"):
            w, h = 26.0, 18.5
        elif fp.startswith("QFN-104"):
            w, h = 10.6, 10.6
        elif fp.startswith("SSOP-28"):
            w, h = 8.4, 5.6
        elif fp.startswith("TSSOP-20"):
            w, h = 6.7, 4.7
        elif fp.startswith("SOP-16"):
            w, h = 7.2, 4.2
        g = TO if p[5] == "top" else BO
        for (x1, y1, x2, y2) in [(-w / 2, -h / 2, w / 2, -h / 2), (w / 2, -h / 2, w / 2, h / 2),
                                 (w / 2, h / 2, -w / 2, h / 2), (-w / 2, h / 2, -w / 2, -h / 2)]:
            g.line(p[6] + x1, p[7] + y1, p[6] + x2, p[7] + y2, 0.15)

    pts = outline_pts()
    for i in range(len(pts) - 1):
        ED.line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 0.15)

    files = {"esper-F_Cu.gtl": L1, "esper-In1_Cu.g2": L2, "esper-In2_Cu.g3": L3,
             "esper-B_Cu.gbl": L4, "esper-F_Mask.gts": TS, "esper-B_Mask.gbs": BS,
             "esper-F_SilkS.gto": TO, "esper-B_SilkS.gbo": BO, "esper-Edge_Cuts.gko": ED}
    for name, g in files.items():
        g.write(os.path.join(OUT, name))

    # Excellon drill, plated
    holes = {}
    for (x, y, w, h, sh, dr, ref) in PADS:
        if dr > 0:
            holes.setdefault(round(dr, 3), []).append((x, y))
    path = os.path.join(OUT, "esper-PTH.drl")
    with open(path, "w") as f:
        f.write("M48\n; ESPER console baseline - plated through holes\n")
        f.write("FMAT,2\nMETRIC,TZ\n")
        for i, d in enumerate(sorted(holes), 1):
            f.write("T%dC%.3f\n" % (i, d))
        f.write("%\nG90\nG05\nM71\n")
        for i, d in enumerate(sorted(holes), 1):
            f.write("T%d\n" % i)
            for (x, y) in holes[d]:
                f.write("X%.3fY%.3f\n" % (x, y))
        f.write("T0\nM30\n")

    total_holes = sum(len(v) for v in holes.values())
    return files, holes, total_holes


if __name__ == "__main__":
    files, holes, n = write_all()
    print("pads: %d   layers: %d   drill sizes: %d   holes: %d"
          % (len(PADS), len(files), len(holes), n))
    print("wrote", OUT)
