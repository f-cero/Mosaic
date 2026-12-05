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
CART_Z0   = Z_FACE + Z_MEMB + Z_MB + POGO      # cart front face 6.005
CART_T    = D_TOTAL - CART_Z0                  # 15.545 -> back skin

# cart bay (plan)
CART_W, CART_D = 60.0, 22.0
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
SS     = ( 42.0,   4.0)   # start/select column, right of the glass
ENC    = [(-62.0,-18.0), (62.0,-18.0)]
SD     = ( 55.0,-24.0)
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
d2_tab = rect(41.5, 11.0, 12.0, 16.0)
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
  "cart_closure":Z_FACE+Z_MEMB+Z_MB+POGO+CART_T,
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
    dxf(n, {"OUTLINE":polys})
dxf("back_panel", {"OUTLINE":[outer],"CUTOUT":[[(-CART_W/2-0.6,-H/2),(CART_W/2+0.6,-H/2),(CART_W/2+0.6,-7.9),(-CART_W/2-0.6,-7.9)]]})
dxf("face_plate", {"OUTLINE":[outer],
   "CUTOUT":[rect(0,2,59.2,44.8,2.0),
             rect(DPAD[0],DPAD[1],23.25,23.25,1.0)] +
            [rect(ABXY[0]+dx,ABXY[1]+dy,10.36,10.36,5.18) for dx,dy in ((0,13),(-11,0),(11,0),(0,-13))] +
            [rect(SS[0],SS[1]+7,9.5,4.0,2.0), rect(SS[0],SS[1]-7,9.5,4.0,2.0)] +
            [rect(ENC[0][0],ENC[0][1],7.0,7.0,3.5), rect(ENC[1][0],ENC[1][1],7.0,7.0,3.5)]})

# ---------------------------------------------------------------- drawing
fig=plt.figure(figsize=(16.5,11.7))
# plan
ax=fig.add_subplot(2,1,1); ax.set_aspect("equal"); ax.set_title("plan — board placement (mm)")
ax.add_patch(MPoly(outer,closed=True,fill=False,ec="k",lw=2))
ax.add_patch(MPoly(inner,closed=True,fill=False,ec="0.6",lw=0.6,ls="--"))
ax.add_patch(MPoly(mb_pts,closed=True,fill=True,fc="#cfe3f7",ec="#1f5fa8",lw=1.2,alpha=.85))
for n in ("D1_left_shoulder","D2_right_shoulder_start_select","D3_top_io","D4a_rear_paddle_L","D4b_rear_paddle_R","D5_pogo_carrier"):
    ax.add_patch(MPoly(boards[n][0],closed=True,fill=True,fc="#f7dccf",ec="#a85b1f",lw=1.0,alpha=.9))
ax.add_patch(Rectangle((-CART_W/2,-30.5),CART_W,24.5,fill=False,ec="#7a1fa8",lw=1.6,ls="-.") )
ax.text(0,-29.6,"CART BAY 60 x 22 (back skin)",ha="center",fontsize=7,color="#7a1fa8")
ax.plot(*DPAD,"k+",ms=10); ax.plot(*ABXY,"k+",ms=10)
ax.text(DPAD[0],DPAD[1]-9,"D-PAD",ha="center",fontsize=7)
ax.text(ABXY[0],ABXY[1]+16,"ABXY",ha="center",fontsize=7)
ax.text(*SHL,"L",ha="center",va="center",fontsize=8,weight="bold")
ax.text(*SHR,"R",ha="center",va="center",fontsize=8,weight="bold")
ax.text(SS[0],SS[1]+7,"START",ha="center",fontsize=6); ax.text(SS[0],SS[1]-7,"SELECT",ha="center",fontsize=6)
ax.text(0,25,"USB-C",ha="center",fontsize=6,weight="bold")
ax.text(PWR[0],PWR[1],"TOGGLE",ha="center",fontsize=5)
for e in ENC: ax.plot(*e,"o",mfc="none",ms=13,mew=1.0)
ax.text(ENC[0][0],ENC[0][1]-6,"ENC",ha="center",fontsize=6)
ax.text(SD[0],SD[1],"microSD",ha="center",fontsize=6,color="#0a6")
ax.set_xlim(-95,95); ax.set_ylim(-35,35); ax.grid(alpha=.25,lw=.4)
# section
az=fig.add_subplot(2,2,3); az.set_title("section at X=0 — Z stack (mm)")
z=0; seq=[("face 304",Z_FACE,"#888"),("membrane",Z_MEMB,"#f2c"),
          ("CYD glass",Z_CYD_G,"#3af"),("CYD pcb",Z_CYD_PCB,"#28a"),
          ("CYD comps",Z_CYD_CMP,"#6b6"),("spacer",Z_SPACER,"#ddd"),
          ("motherboard",Z_MB,"#28a"),("mid-frame pocket",Z_POCKET,"#bbb"),("back 304",Z_BACK,"#888")]
for label,t,c in seq:
    az.add_patch(Rectangle((z,-6),t,12,fc=c,ec="k",lw=.6)); az.text(z+t/2,0,label,rotation=90,ha="center",va="center",fontsize=5.5)
    z+=t
az.axvline(CART_Z0,color="r",ls=":"); az.axvline(D_TOTAL,color="r",ls=":")
az.annotate(f"cart {CART_T:.2f} thick (to back skin)",xy=(CART_Z0+7,4),fontsize=6,color="r")
az.set_xlim(-1,23); az.set_ylim(-8,8); az.set_aspect("equal"); az.grid(alpha=.2)
# table
at=fig.add_subplot(2,2,4); at.axis("off")
rows=[("outer envelope",f"{W} x {H}, R{R_OUT}"),
      ("perimeter, outer",f"{report['envelope']['perimeter_outer']:.2f}"),
      ("perimeter, neutral axis",f"{report['envelope']['perimeter_neutral']:.2f}"),
      ("band flat (rev J/K)",f"{BAND_FLAT:.2f}"),
      ("relief per side (weld V)",f"{report['envelope']['relief_per_side']:.2f}"),
      ("Z stack total",f"{report['stack']['sum']:.2f} / {D_TOTAL}"),
      ("cart thickness",f"{CART_T:.2f}"),
      ("pogo field",f"16 @ 2.54 = 38.1"),
      ("SD window (band)",f"12.0 x 2.2")]
at.table(cellText=rows,colLabels=["","mm"],loc="center",cellLoc="left").scale(1,1.5)
fig.tight_layout(); fig.savefig("out/pcb_architecture.pdf"); fig.savefig("out/pcb_architecture.png",dpi=130)
json.dump(report,open("out/pcb_dims.json","w"),indent=1)
print(json.dumps(report,indent=1)[:4000])
