#!/usr/bin/env python3
"""Device PCB architecture — parametric model, rev 0.

Everything here is derived from named constants so a single number can be
changed and every drawing regenerated.   Units: millimetres, origin at the
centre of the device outline, X right, Y up, Z out of the face toward the user.
"""
import json, math, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon as MPoly, Rectangle
import ezdxf

# ---------------------------------------------------------------- constants
W, H, T   = 175.5, 61.0, 1.905      # outer envelope, 14 ga 304
R_OUT     = 30.5
BAND_FLAT = 416.80                  # rev J/K generator, developed length
VALLEY    = 1.92                    # per side: face overhang = weld V land

# Z stack (front face at Z=0, grows rearward)
D_TOTAL   = 21.55
Z_FACE    = T                        # 1.905
Z_MEMB    = 0.50                     # membrane / pill clearance
Z_CYD_G   = 1.10                     # glass + touch
Z_CYD_PCB = 1.20
Z_CYD_CMP = 3.20                     # ESP32 module + USB-C + FPC
Z_SPACER  = 3.50                     # = Z_CYD_CMP + 0.30
Z_MB      = 1.60
Z_POCKET  = 6.64                     # mid-frame pocket behind motherboard
Z_BACK    = T
POGO      = 2.00                     # compressed working height
CART_Z0   = D_TOTAL - Z_BACK - CART_T          # 11.645, rear face on the panel
CART_T    = 8.00   # rev 2: user-directed. rear face on the panel, front face 11.645
CYD_BACK  = Z_FACE + Z_MEMB + Z_CYD_G + Z_CYD_PCB + Z_CYD_CMP      # 7.905
CART_FIT  = D_TOTAL - CYD_BACK - POGO - Z_BACK                     # 9.740 if it must clear the CYD

# cart bay (plan)
CART_W, CART_D = 60.0, 18.0
CART_Y0  = -H/2                        # -30.5 outer, bay starts at -27.0

# board insets
MB_IN    = 0.55
MB_W, MB_H, MB_R = W-2*T-2*MB_IN, H-2*T-2*MB_IN, R_OUT-T-MB_IN

# placement (centres, plan)
DPAD   = (-62.0,  2.0)
ABXY   = ( 62.0,  2.0)
SHL    = (-57.5,  21.0)   # L shoulder slot centre (from rev J flat: 30.245)
SHR    = ( 57.5,  21.0)
USB    = (  0.0,  25.0)
PWR    = ( 22.0,  25.0)
SS     = ( 41.5,   3.0)   # start/select column, right of the glass
ENC    = [(-38.5, 18.0), (38.5, 18.0)]   # EC11 body 12x12; knob d12 clears ABXY/screen
SD     = ( 47.0,-26.0)   # bottom edge, right of the cart bay
PAD    = [("L",(-52.0,-6.0)), ("R",(52.0,-6.0))]

# ---------------------------------------------------------------- geometry
def station(w, h, r, cx=0.0, cy=0.0, n=48):
    """CCW stadium outline, flat flanks horizontal."""
    hw, hh = w/2-r, h/2
    pts = [(cx+hw, cy-hh)]
    for i in range(n+1):                      # right cap, -90 -> +90
        a = -math.pi/2 + math.pi*i/n
        pts.append((cx+hw+r*math.cos(a), cy+r*math.sin(a)))
    pts.append((cx-hw, cy+hh))
    for i in range(n+1):                      # left cap, +90 -> +270
        a = math.pi/2 + math.pi*i/n
        pts.append((cx-hw+r*math.cos(a), cy+r*math.sin(a)))
    pts.append((cx+hw, cy-hh))
    return pts

def with_notch(pts, x0, x1, ytop, ybot):
    """Cut a rectangular bay out of the bottom edge of a stadium outline."""
    keep = [p for p in pts if not (x0-1e-6 <= p[0] <= x1+1e-6 and p[1] <= ytop+1e-6)]
    keep = [p for p in keep if not (ybot-1e-6 <= p[1] <= ytop+1e-6 and x0 <= p[0] <= x1)]
    # stitch the notch: find bottom run and insert the three corners
    out, inserted = [], False
    for i, p in enumerate(keep):
        out.append(p)
        q = keep[(i+1) % len(keep)]
        near_bottom = p[1] < ybot+1e-3 and q[1] < ybot+1e-3
        if near_bottom and not inserted and p[0] < x1 and q[0] > x1:
            out += [(x1, ybot), (x1, ytop), (x0, ytop), (x0, ybot)]
            inserted = True
    return out if inserted else keep

def rect(cx, cy, w, h, r=0.0, n=8):
    if r <= 0:
        return [(cx-w/2,cy-h/2),(cx+w/2,cy-h/2),(cx+w/2,cy+h/2),(cx-w/2,cy+h/2)]
    pts = []
    for (sx, sy, a0) in ((1,-1,-90),(1,1,0),(-1,1,90),(-1,-1,180)):
        ox, oy = cx+sx*(w/2-r), cy+sy*(h/2-r)
        for i in range(n+1):
            a = math.radians(a0 + 90*i/n)
            pts.append((ox+r*math.cos(a), oy+r*math.sin(a)))
    return pts

def bbox(pts):
    xs=[p[0] for p in pts]; ys=[p[1] for p in pts]
    return min(xs),min(ys),max(xs),max(ys)

def area(pts):
    a=0.0
    for i,p in enumerate(pts):
        q=pts[(i+1)%len(pts)]; a+=p[0]*q[1]-q[0]*p[1]
    return abs(a)/2

# ---------------------------------------------------------------- boards
outer   = station(W, H, R_OUT)
inner   = station(W-2*T, H-2*T, R_OUT-T)

mb_pts  = with_notch(station(MB_W, MB_H, MB_R), -CART_W/2-1, CART_W/2+1, -6.0, -MB_H/2)

def arc_band(cx, a0, a1, r0, r1, n=24):
    """Annular sector — a board that hugs the R30.5 cap instead of cutting it."""
    pts=[]
    for i in range(n+1):
        a=math.radians(a0+(a1-a0)*i/n); pts.append((cx+r1*math.cos(a), r1*math.sin(a)))
    for i in range(n+1):
        a=math.radians(a1+(a0-a1)*i/n); pts.append((cx+r0*math.cos(a), r0*math.sin(a)))
    return pts

CAPL, CAPR = -57.75, 57.75
d1 = arc_band(CAPL, 52, 128, 18.6, 27.60)                    # L shoulder, follows cap
d2_bar = arc_band(CAPR, 52, 128, 18.6, 27.60)
d2_tab = rect(41.5, 8.0, 12.0, 22.0)
d2 = d2_bar + d2_tab                                         # R + start/select
d3 = rect(0.0, 22.0, 44.0, 11.0)                             # top I/O: USB-C, toggle
d4a = rect(-52.0, -5.0, 22.0, 8.0); d4b = rect(52.0, -5.0, 22.0, 8.0)
d5 = rect(0.0, -25.0, 58.0, 6.0)                             # pogo carrier

boards = {
 "M_motherboard": (mb_pts, "pad side front / all components rear"),
 "D1_left_shoulder": (d1, "pads up (+Y), debounce + JST underneath"),
 "D2_right_shoulder_start_select": (d2, "R pad up, START/SELECT pads down tab"),
 "D3_top_io": (d3, "USB-C + state toggle, shell access through band"),
 "D4a_rear_paddle_L": (d4a, "paddle pad, rear; L4/R4 region"),
 "D4b_rear_paddle_R": (d4b, "paddle pad, rear"),
 "D5_pogo_carrier": (d5, "16 pogo pins facing rear onto cart pads"),
}

# ---------------------------------------------------------------- checks
def inside(p, poly):
    x,y=p; c=False
    for i in range(len(poly)):
        x1,y1=poly[i]; x2,y2=poly[(i+1)%len(poly)]
        if ((y1>y)!=(y2>y)) and (x < (x2-x1)*(y-y1)/(y2-y1)+x1): c=not c
    return c

report = {}
report["envelope"] = {"w":W,"h":H,"r":R_OUT,"perimeter_outer":2*(W-2*R_OUT)+2*math.pi*R_OUT,
                      "perimeter_neutral":2*(W-2*R_OUT)+2*math.pi*(R_OUT-T/2),
                      "band_flat":BAND_FLAT,"relief_per_side":(2*(W-2*R_OUT)+2*math.pi*R_OUT-BAND_FLAT)/2}
report["stack"] = {
  "face":Z_FACE,"membrane":Z_MEMB,"cyd_glass":Z_CYD_G,"cyd_pcb":Z_CYD_PCB,
  "cyd_comp":Z_CYD_CMP,"spacer":Z_SPACER,"motherboard":Z_MB,"pocket":Z_POCKET,
  "back":Z_BACK,"pogo":POGO,"cart":CART_T,
  "sum":Z_FACE+Z_MEMB+Z_CYD_G+Z_CYD_PCB+Z_CYD_CMP+Z_SPACER+Z_MB+Z_POCKET+Z_BACK,
  "cart_front":D_TOTAL-Z_BACK-CART_T,"cart_gap_to_cyd":(D_TOTAL-Z_BACK-CART_T)-CYD_BACK,
  "cart_fit_if_clear_of_cyd":CART_FIT,"cart_into_cyd":CYD_BACK-CART_Z0,
}
for name,(pts,_) in boards.items():
    x0,y0,x1,y1=bbox(pts)
    report.setdefault("boards",{})[name]={"w":round(x1-x0,2),"h":round(y1-y0,2),"area_mm2":round(area(pts),1)}

# interference: every board vertex must be inside the cavity inset
fails=[]
for name,(pts,_) in boards.items():
    for p in pts:
        if not inside(p, station(W-2*T-0.3, H-2*T-0.3, R_OUT-T-0.3)):
            fails.append(f"{name} vertex {p[0]:.1f},{p[1]:.1f} outside cavity")
            break
report["fit_failures"]=fails

os.makedirs("out",exist_ok=True)
# ---------------------------------------------------------------- DXF
def dxf(name, layers):
    doc=ezdxf.new("R2010", setup=True); doc.units=ezdxf.units.MM
    for ln,col in (("OUTLINE",7),("CUTOUT",1),("BEND",5),("SCREW",3),("ETCH",8)):
        doc.layers.add(ln, color=col)
    msp=doc.modelspace()
    for ln,polys in layers.items():
        for pts in polys:
            msp.add_lwpolyline(pts, close=True, dxfattribs={"layer":ln})
    doc.saveas(f"out/{name}.dxf")

dxf("band_flat", {"OUTLINE":[rect(BAND_FLAT/2, 0, BAND_FLAT, D_TOTAL)],
                  "BEND":[[(0,-D_TOTAL/2),(0,D_TOTAL/2)]]})
for n,(pts,_) in boards.items():
    polys = [d2_bar, d2_tab] if n.startswith("D2") else [pts]
    cut = []
    if n.startswith("M"):
        cut = [rect(e[0], e[1], 13.6, 13.6, 0.6) for e in ENC]
        cut += [rect(45, 0, 3.0, 3.0, 1.5), rect(-45, 0, 3.0, 3.0, 1.5)]
        cut += [rect(0, -24, 6.0, 3.0, 1.4)]
    dxf(n, {"OUTLINE": polys, "CUTOUT": cut} if cut else {"OUTLINE": polys})
dxf("back_panel", {"OUTLINE":[outer],
                  "CUTOUT":[rect(0, CART_Y0+CART_D/2+1.5, 70.0, 22.0, 1.5)] +
                           [rect(x, y, 2.2, 2.2, 1.1) for x, y in
                            ((-70,0),(70,0),(-30,24),(30,24),(-30,-24),(30,-24))]})
dxf("face_plate", {"OUTLINE":[outer],
   "CUTOUT":[rect(0,2,59.2,44.8,2.0),
             rect(DPAD[0],DPAD[1],23.25,23.25,1.0)] +
            [rect(ABXY[0]+dx,ABXY[1]+dy,10.36,10.36,5.18) for dx,dy in ((0,13),(-11,0),(11,0),(0,-13))] +
            [rect(SS[0],SS[1]+7,9.5,4.0,2.0), rect(SS[0],SS[1]-7,9.5,4.0,2.0)] +
            [rect(ENC[0][0],ENC[0][1],7.0,7.0,3.5), rect(ENC[1][0],ENC[1][1],7.0,7.0,3.5)]})

print(json.dumps(report, indent=1))
print(f"cart {CART_T:.3f} z {CART_Z0:.3f}..{D_TOTAL-Z_BACK:.3f} gap-to-cyd {CART_Z0-CYD_BACK:.3f} plan {CART_W}x{CART_D}")
      f"penetration {CYD_BACK-CART_Z0:+.3f}  fits-if-clear {CART_FIT:.3f}")
