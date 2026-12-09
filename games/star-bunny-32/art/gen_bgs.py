#!/usr/bin/env python3
"""Star Bunny 32 â€” intro movie still BGs.

Flat-palette SVG -> headless Edge -> PNG. Global 32-colour palette, 8 px
grid discipline, no gradients. Each BG is authored to be reusable across
shots (see SCREENPLAY.md static/moving isolation).
"""
import os, math, random

OUT = r"X:\mosaic\games\star-bunny-32\art\bgs"
os.makedirs(OUT, exist_ok=True)

# Global palette (BG subset)
INK    = "#05060c"   # space black
DEEP   = "#0a1224"   # space navy
SKY    = "#3f7fd9"   # drum sky
SKY_HI = "#7fb3ec"
SKY_LO = "#2a5aa8"
GRASS  = "#3f9550"
GRASS_D= "#2a6a38"
CITY   = "#c8b8a0"
CITY_D = "#8a7a64"
ROOF   = "#d8cfc0"
WHITE  = "#f4f2ec"
CREAM  = "#e8dcc8"
GOLD   = "#e8b840"
PINK   = "#e89ab8"
PINK_D = "#c8708f"
RED    = "#b02818"
RED_D  = "#701810"
CHAR   = "#3a3a42"
GREY   = "#8a8a94"
GREY_D = "#5a5a64"
STEM   = "#e8e4da"

def svg(w, h, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" '
            f'viewBox="0 0 {w} {h}">{body}</svg>')

def stars(seed, n, w, h, ymax=None):
    r = random.Random(seed)
    out = []
    for _ in range(n):
        x, y = r.randint(2, w - 3), r.randint(2, (ymax or h) - 3)
        c = r.choice(["#5a6078", "#7a8098", "#9aa0b8"])
        out.append(f'<rect x="{x}" y="{y}" width="2" height="2" fill="{c}"/>')
    return "".join(out)

def windows(x0, y0, w, h, cols, rows, col="#e8d890", dark="#4a4258", seed=1):
    r = random.Random(seed)
    cw, ch = w // cols, h // rows
    out = []
    for i in range(cols):
        for j in range(rows):
            if r.random() < 0.72:
                out.append(f'<rect x="{x0 + i * cw + 1}" y="{y0 + j * ch + 1}" '
                           f'width="{cw - 2}" height="{ch - 2}" fill="{col}"/>')
            else:
                out.append(f'<rect x="{x0 + i * cw + 1}" y="{y0 + j * ch + 1}" '
                           f'width="{cw - 2}" height="{ch - 2}" fill="{dark}"/>')
    return "".join(out)

def emit(name, w, h, body):
    with open(os.path.join(OUT, name + ".svg"), "w") as f:
        f.write(svg(w, h, body))
    print("svg:", name)

# ---------------------------------------------------------------- bg_black
emit("bg_black", 320, 240, f'<rect width="320" height="240" fill="{INK}"/>')

# ---------------------------------------------------------------- bg_stars
emit("bg_stars", 320, 240,
     f'<rect width="320" height="240" fill="{INK}"/>' + stars(11, 56, 320, 240))

# --------------------------------------------------- bg_sky_drum (master)
# Drum cross-section: habitat surface (green) arcs up BOTH sides and over
# the top; sky fills the lens between; the axis sun channel runs vertically
# down the center of the sky. Camera looking perpendicular to the axis.
s = [f'<rect width="320" height="240" fill="{SKY}"/>']
# habitat shell: left wall, right wall, overhead arc, floor arc — one ring
s.append(f'<path d="M -20 -20 L 120 -20 Q 40 60 30 240 L -20 240 Z" fill="{GRASS}"/>')
s.append(f'<path d="M 340 -20 L 200 -20 Q 280 60 290 240 L 340 240 Z" fill="{GRASS}"/>')
s.append(f'<path d="M -20 -20 Q 160 96 340 -20 L 340 -40 L -20 -40 Z" fill="{GRASS_D}"/>')
# terraces on the walls: stepped lighter bands following the curve
for k, (y0, inset) in enumerate([(30, 96), (70, 66), (110, 44), (150, 30)]):
    s.append(f'<path d="M {inset - 40} {y0} Q 100 {y0 - 26} {200 - inset + 80} {y0}" '
             f'stroke="{GRASS_D if k % 2 == 0 else GRASS}" stroke-width="10" fill="none"/>')
# city blocks hugging the left/right walls
for (bx, by) in [(8, 120), (4, 160), (18, 84), (286, 120), (300, 160), (276, 84)]:
    s.append(f'<rect x="{bx}" y="{by}" width="26" height="18" fill="{CITY}"/>')
    s.append(f'<rect x="{bx + 4}" y="{by + 4}" width="5" height="5" fill="{GOLD}"/>')
    s.append(f'<rect x="{bx + 15}" y="{by + 4}" width="5" height="5" fill="{GOLD}"/>')
# floor arc with park path
s.append(f'<path d="M -20 240 Q 160 176 340 240 Z" fill="{GRASS}"/>')
s.append(f'<path d="M 40 236 Q 160 196 280 236" stroke="{CITY_D}" stroke-width="5" fill="none"/>')
# sun channel: vertical bright band down the axis (overhead light strip)
s.append(f'<rect x="148" y="-20" width="24" height="130" fill="{WHITE}"/>')
s.append(f'<rect x="142" y="-20" width="36" height="130" fill="{SKY_HI}" opacity="0.5"/>')
# far-side window rows across the upper sky
s.append(windows(60, 60, 200, 26, 16, 2, seed=14))
emit("bg_sky_drum", 320, 240, "".join(s))

# ------------------------------------------- bg_vista (768x240, pan map)
# Same tube cross-section, wide: the pan range shows repeated terrace bands
# along the drum; the axis sun channel stands at x=384.
v = [f'<rect width="768" height="240" fill="{SKY}"/>']
# overhead arc + floor arc spanning the full width
v.append(f'<path d="M -20 -20 Q 384 118 788 -20 L 788 -40 L -20 -40 Z" fill="{GRASS_D}"/>')
v.append(f'<path d="M -20 240 Q 384 150 788 240 L 788 260 L -20 260 Z" fill="{GRASS}"/>')
v.append(f'<path d="M -20 240 Q 384 150 788 240" stroke="{GRASS_D}" stroke-width="6" fill="none"/>')
# terrace bands following the overhead + floor curves, alternating shades
for k, lift in enumerate([26, 56, 88]):
    op = 0.55 - k * 0.12
    v.append(f'<path d="M -20 {-20 + lift} Q 384 {118 - lift // 2} 788 {-20 + lift} " '
             f'stroke="{GRASS if k % 2 else GRASS_D}" stroke-width="12" fill="none" opacity="{op:.2f}"/>')
    v.append(f'<path d="M -20 {240 - lift} Q 384 {150 + lift // 2} 788 {240 - lift} " '
             f'stroke="{GRASS if k % 2 else GRASS_D}" stroke-width="12" fill="none" opacity="{op:.2f}"/>')
# sun channel vertical at the axis
v.append(f'<rect x="366" y="-20" width="36" height="200" fill="{WHITE}"/>')
v.append(f'<rect x="358" y="-20" width="52" height="200" fill="{SKY_HI}" opacity="0.5"/>')
# far window rows across the sky band
v.append(windows(180, 92, 408, 34, 30, 2, seed=15))
# city blocks on the terraces
r = random.Random(4)
for (bx, by, big) in [(40, 96, 1), (120, 72, 0), (230, 58, 0), (470, 58, 0), (600, 74, 0), (684, 96, 1),
                      (60, 210, 1), (200, 224, 1), (330, 232, 1), (470, 226, 1), (620, 214, 1)]:
    w2 = 34 if big else 24
    h2 = 20 if big else 14
    v.append(f'<rect x="{bx}" y="{by - h2}" width="{w2}" height="{h2}" fill="{CITY}"/>')
    v.append(f'<rect x="{bx + 4}" y="{by - h2 + 4}" width="5" height="5" fill="{GOLD}"/>')
    v.append(f'<rect x="{bx + w2 - 9}" y="{by - h2 + 4}" width="5" height="5" fill="{GOLD}"/>')
emit("bg_vista", 768, 240, "".join(v))
# ------------------------------------------------ bg_crowd (wedding ground)
c = [f'<rect width="320" height="240" fill="{SKY}"/>',
     f'<rect x="130" y="0" width="60" height="240" fill="{SKY_HI}"/>',
     # ground: green slope from y=150 down
     f'<rect x="0" y="150" width="320" height="90" fill="{GRASS}"/>',
     f'<rect x="0" y="150" width="320" height="6" fill="{GRASS_D}"/>']
# flower arch
c.append(f'<path d="M 60 150 L 60 70 Q 90 40 120 70 L 120 150" stroke="{STEM}" stroke-width="6" fill="none"/>')
for (fx, fy) in [(60, 140), (62, 110), (66, 84), (78, 62), (90, 50), (102, 56), (114, 74), (118, 100), (120, 130)]:
    c.append(f'<circle cx="{fx}" cy="{fy}" r="5" fill="{PINK}"/>')
    c.append(f'<circle cx="{fx + 4}" cy="{fy + 3}" r="3" fill="{WHITE}"/>')
# guest rows: blocky pastel figures from behind
r = random.Random(9)
pastel = [CITY, ROOF, PINK, "#9ab8d8", "#c8a8d8", "#e8e0c0"]
for row in range(4):
    gy = 160 + row * 20
    for gx in range(150, 310, 22):
        col = r.choice(pastel)
        c.append(f'<rect x="{gx}" y="{gy}" width="16" height="20" fill="{col}"/>')
        c.append(f'<circle cx="{gx + 8}" cy="{gy - 6}" r="7" fill="{CHAR if row < 2 else GREY_D}"/>')
# bunting between lampposts
c.append(f'<rect x="180" y="60" width="4" height="40" fill="{CHAR}"/>')
c.append(f'<rect x="290" y="60" width="4" height="40" fill="{CHAR}"/>')
for i in range(12):
    c.append(f'<path d="M {180 + i * 10} 64 q 5 8 10 0" stroke="{PINK if i % 2 else SKY_LO}" stroke-width="3" fill="none"/>')
# distant jets: tiny diamond high in the sky
for j, (jx, jy) in enumerate([(212, 30), (222, 26), (232, 30), (222, 36)]):
    c.append(f'<rect x="{jx}" y="{jy}" width="4" height="2" fill="{WHITE}"/>')
emit("bg_crowd", 320, 240, "".join(c))

# ------------------------------------------- bg_crowd_bokeh (closeup bg)
# Out-of-focus wedding crowd: real gaussian blur (SVG filter), rows of
# seated silhouettes in warm muted tones, depth = more blur + darker.
b = [f'<rect width="320" height="240" fill="{SKY_LO}"/>',
     f'<rect x="0" y="86" width="320" height="154" fill="{GRASS_D}"/>']
r = random.Random(3)
muted = ["#a08898", "#8a90a8", "#b8a088", "#7a6a78", "#98888a", "#6a7a90", "#c0a890"]
b.append('<defs>'
         '<filter id="blur3"><feGaussianBlur stdDeviation="3"/></filter>'
         '<filter id="blur6"><feGaussianBlur stdDeviation="6"/></filter>'
         '<filter id="blur10"><feGaussianBlur stdDeviation="10"/></filter>'
         '</defs>')
# far rows (most blur, smallest, darkest — near the arch line)
for row, (gy, bh, blur, alpha) in enumerate([(108, 34, "blur10", 0.55),
                                            (150, 44, "blur6", 0.7),
                                            (198, 58, "blur3", 0.85)]):
    gx = -10 + (row % 2) * 14
    while gx < 320:
        w_ = r.randint(30, 44)
        col = r.choice(muted)
        # head + shoulders silhouette
        b.append(f'<g filter="url(#{blur})" opacity="{alpha}">'
                 f'<circle cx="{gx + w_ // 2}" cy="{gy}" r="{w_ // 3}" fill="{col}"/>'
                 f'<rect x="{gx}" y="{gy + 6}" width="{w_}" height="{bh}" rx="8" fill="{col}"/>'
                 f'</g>')
        gx += w_ + r.randint(2, 10)
# warm ceremony glow at the front-left (the arch light, heavily blurred)
b.append(f'<g filter="url(#blur10)" opacity="0.8">'
         f'<circle cx="40" cy="120" r="46" fill="{GOLD}" opacity="0.5"/>'
         f'<circle cx="10" cy="150" r="30" fill="{PINK}" opacity="0.4"/>'
         f'</g>')
# sky sliver stays soft
b.append(f'<rect x="0" y="0" width="320" height="86" fill="{SKY}" opacity="0.85"/>')
b.append(f'<rect x="0" y="80" width="320" height="10" fill="{SKY_HI}" opacity="0.5" filter="url(#blur3)"/>')
emit("bg_crowd_bokeh", 320, 240, "".join(b))

# ----------------------------------------------- bg_colonnade (448 wide)
co = [f'<rect width="448" height="240" fill="{CREAM}"/>',
      f'<rect x="0" y="0" width="448" height="40" fill="{ROOF}"/>']
for i in range(7):
    x = 16 + i * 64
    co.append(f'<rect x="{x}" y="40" width="22" height="170" fill="{STEM}"/>')
    co.append(f'<rect x="{x + 18}" y="40" width="4" height="170" fill="{GREY}"/>')
    co.append(f'<rect x="{x - 4}" y="34" width="30" height="8" fill="{CITY}"/>')
co.append(f'<rect x="0" y="208" width="448" height="32" fill="{CITY}"/>')
co.append(f'<rect x="0" y="208" width="448" height="4" fill="{CITY_D}"/>')
# pod hatch at the end
co.append(f'<rect x="400" y="90" width="48" height="120" fill="{GREY}"/>')
co.append(f'<circle cx="424" cy="140" r="20" fill="{SKY_LO}"/>')
co.append(f'<circle cx="424" cy="140" r="20" fill="none" stroke="{GREY_D}" stroke-width="4"/>')
emit("bg_colonnade", 448, 240, "".join(co))

# ------------------------------------------------- bg_pod_int (hatch view)
pi = [f'<rect width="320" height="240" fill="{CHAR}"/>',
      f'<rect x="0" y="0" width="320" height="240" fill="none" stroke="{GREY_D}" stroke-width="10"/>']
pi.append(f'<circle cx="160" cy="118" r="86" fill="{INK}"/>')
pi.append(f'<circle cx="160" cy="118" r="86" fill="none" stroke="{GREY}" stroke-width="8"/>')
pi.append(f'<circle cx="160" cy="118" r="74" fill="{DEEP}"/>')
pi.append(f'<circle cx="160" cy="118" r="74" fill="none" stroke="{GREY_D}" stroke-width="3"/>')
# warning light strip + seat rails + greebles
pi.append(f'<rect x="0" y="228" width="320" height="12" fill="{RED_D}"/>')
pi.append(f'<rect x="24" y="24" width="60" height="8" fill="{GREY_D}"/>')
pi.append(f'<rect x="236" y="24" width="60" height="8" fill="{GREY_D}"/>')
pi.append(f'<rect x="8" y="120" width="30" height="10" fill="{GREY_D}"/>')
pi.append(f'<rect x="282" y="120" width="30" height="10" fill="{GREY_D}"/>')
emit("bg_pod_int", 320, 240, "".join(pi))

# ------------------------------- bg_calliopea_ext (640x320, 2x for shrink)
ce = [f'<rect width="640" height="320" fill="{INK}"/>' + stars(21, 70, 640, 320)]
# drum: long horizontal cylinder with green stripe and window rows
ce.append(f'<rect x="120" y="110" width="400" height="100" fill="{GREY_D}"/>')
ce.append(f'<rect x="120" y="118" width="400" height="84" fill="{GREY}"/>')
ce.append(f'<rect x="120" y="146" width="400" height="28" fill="{GRASS}"/>')
ce.append(f'<rect x="120" y="152" width="400" height="16" fill="{GRASS_D}"/>')
ce.append(windows(124, 120, 392, 26, 40, 2, seed=5))
ce.append(windows(124, 176, 392, 24, 40, 2, seed=6))
# end caps
ce.append(f'<ellipse cx="120" cy="160" rx="26" ry="50" fill="{GREY}"/>')
ce.append(f'<ellipse cx="520" cy="160" rx="26" ry="50" fill="{GREY_D}"/>')
ce.append(f'<circle cx="520" cy="160" r="16" fill="{SKY_LO}" stroke="{GREY_D}" stroke-width="3"/>')
# docking spine
ce.append(f'<rect x="508" y="120" width="90" height="8" fill="{CHAR}"/>')
ce.append(f'<rect x="560" y="108" width="10" height="10" fill="{CHAR}"/>')
emit("bg_calliopea_ext", 640, 320, "".join(ce))

# ------------------------------------------------- bg_pod_rear (15B)
pr = [f'<rect width="320" height="240" fill="{INK}"/>' + stars(31, 30, 320, 240)]
# pod body rear: big rounded slab, round door window centered
pr.append(f'<rect x="60" y="50" width="200" height="170" rx="18" fill="{GREY_D}"/>')
pr.append(f'<rect x="60" y="50" width="200" height="170" rx="18" fill="none" stroke="{GREY}" stroke-width="6"/>')
pr.append(f'<circle cx="160" cy="120" r="52" fill="{CHAR}"/>')
pr.append(f'<circle cx="160" cy="120" r="40" fill="{DEEP}" stroke="{GREY}" stroke-width="6"/>')
# greebles
pr.append(f'<rect x="70" y="60" width="26" height="10" fill="{CHAR}"/>')
pr.append(f'<rect x="226" y="60" width="26" height="10" fill="{CHAR}"/>')
pr.append(f'<rect x="70" y="196" width="40" height="12" fill="{CHAR}"/>')
pr.append(f'<rect x="212" y="196" width="40" height="12" fill="{CHAR}"/>')
# thruster bells bottom
pr.append(f'<path d="M 120 220 l 10 16 h 24 l 10 -16 z" fill="{GREY_D}"/>')
pr.append(f'<path d="M 168 220 l 10 16 h 24 l 10 -16 z" fill="{GREY_D}"/>')
emit("bg_pod_rear", 320, 240, "".join(pr))

# ------------------------------------------------ bg_bay (fighter bay)
ba = [f'<rect width="448" height="240" fill="{CHAR}"/>',
      f'<rect x="0" y="0" width="448" height="36" fill="{GREY_D}"/>',
      f'<rect x="0" y="196" width="448" height="44" fill="{GREY_D}"/>',
      f'<rect x="0" y="196" width="448" height="4" fill="{GREY}"/>']
# deck stripes + parked jets (grey silhouettes with colorless panels)
for i in range(3):
    x = 30 + i * 150
    ba.append(f'<rect x="{x}" y="120" width="110" height="76" fill="{GREY}"/>')
    ba.append(f'<path d="M {x} 132 l 46 -20 l 52 22 l -50 10 z" fill="{CITY}"/>')
    ba.append(f'<rect x="{x + 40}" y="126" width="14" height="12" fill="{SKY_LO}"/>')
    ba.append(f'<rect x="{x}" y="188" width="110" height="8" fill="{CHAR}"/>')
# deck guidance lines
for i in range(6):
    ba.append(f'<rect x="{40 + i * 70}" y="206" width="30" height="3" fill="{GOLD}"/>')
# big bay door at the end
ba.append(f'<rect x="380" y="60" width="60" height="130" fill="{GREY_D}"/>')
ba.append(f'<rect x="386" y="66" width="48" height="118" fill="{DEEP}"/>')
# hanging lights
for i in range(7):
    ba.append(f'<rect x="{20 + i * 64}" y="40" width="24" height="6" fill="{CREAM}"/>')
emit("bg_bay", 448, 240, "".join(ba))

# ------------------------------------- bg_broken (unwrapped colony, 16/17)
br = [f'<rect width="640" height="320" fill="{INK}"/>' + stars(41, 60, 640, 320)]
# split drum: two halves separated, coiled peel panels between
br.append(f'<rect x="90" y="120" width="180" height="80" fill="{GREY_D}"/>')
br.append(f'<rect x="90" y="128" width="180" height="64" fill="{GREY}"/>')
br.append(f'<rect x="370" y="120" width="180" height="80" fill="{GREY_D}"/>')
br.append(f'<rect x="370" y="128" width="180" height="64" fill="{GREY}"/>')
br.append(windows(94, 132, 172, 56, 18, 3, seed=8))
br.append(windows(374, 132, 172, 56, 18, 3, seed=9))
# peeling panels: rotated slabs fanning up from the gap
for k, (px, py, ang) in enumerate([(280, 100, -24), (292, 76, -48), (306, 60, -70),
                                   (300, 130, 20), (318, 150, 42)]):
    br.append(f'<rect x="{px}" y="{py}" width="70" height="34" fill="{GREY}" '
              f'transform="rotate({ang} {px + 35} {py + 17})"/>')
    br.append(f'<rect x="{px + 6}" y="{py + 6}" width="58" height="8" fill="{GRASS_D}" '
              f'transform="rotate({ang} {px + 35} {py + 17})"/>')
# venting vapor spirals + red emergency glow in the coils
for k, (vx, vy) in enumerate([(300, 80), (330, 130), (285, 160), (350, 95)]):
    br.append(f'<circle cx="{vx}" cy="{vy}" r="{6 + (k % 3) * 4}" fill="{RED}"/>')
    br.append(f'<circle cx="{vx + 8}" cy="{vy - 10}" r="3" fill="{RED_D}"/>')
    br.append(f'<circle cx="{vx - 10}" cy="{vy + 8}" r="4" fill="{WHITE}"/>')
# debris shards
r = random.Random(12)
for _ in range(24):
    x, y = r.randint(60, 580), r.randint(30, 290)
    if 270 < x < 370 and 60 < y < 200: continue
    s2 = r.randint(3, 7)
    br.append(f'<rect x="{x}" y="{y}" width="{s2}" height="{s2}" fill="{GREY_D}" '
              f'transform="rotate({r.randint(0, 90)} {x} {y})"/>')
emit("bg_broken", 640, 320, "".join(br))

print("all BG SVGs written to", OUT)
