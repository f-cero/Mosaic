#!/usr/bin/env python3
"""Star Bunny 32 â€” intro movie compositor. 320x240 @ 60 fps.

Builds every shot's frames in narrative order into one numbered PNG
sequence, then the caller encodes with `mosaic video encode`.

Discipline:
- sprites live on black plates -> composited with lighter() (black matte)
- camera moves = scaled/panned copies of the BG masters, stepped to the
  8 px grid where possible
- holds are cheap (identical frames)
"""
import os, math, random
from PIL import Image, ImageChops, ImageDraw, ImageFont

W, H = 320, 240
FPS = 60
OUT = r"X:\tmp\intro_frames"
ART = r"X:\mosaic\games\star-bunny-32\art\bgs"
SPR = r"X:\mosaic\games\star-bunny-32\art\sprites"
os.makedirs(OUT, exist_ok=True)
for f in os.listdir(OUT):
    os.remove(os.path.join(OUT, f))

frame_no = 0
random.seed(32)

def load(p): return Image.open(p).convert("RGB")

# ---- masters -------------------------------------------------------------
BG = {n: load(os.path.join(ART, f"bg_{n}.png")) for n in
      ["black", "stars", "sky_drum", "vista", "crowd", "crowd_bokeh",
       "colonnade", "pod_int", "calliopea_ext", "pod_rear", "bay", "broken"]}

def sheet(prefix, n):
    return [load(os.path.join(SPR, f"{prefix}_{i}.png")) for i in range(n)]

dove      = sheet("dove_phase", 6)
jet       = sheet("jet_phase", 6)
jetw      = sheet("jetw_phase", 6)
em_face   = sheet("emelia_face", 6)
ha_face   = sheet("hamilton_face", 6)
em_run    = sheet("emelia_run", 6)
ha_run    = sheet("hamilton_run", 6)
ha_walk   = sheet("hamilton_walk", 4)
em_sob    = sheet("emelia_sob", 4)
em_win    = sheet("emelia_window", 3)
pod_ext   = sheet("pod_ext", 7)      # 0-2 burn, 3-6 tumble
bouquet   = sheet("bouquet", 4)
crowd_h   = sheet("crowd_head", 2)
tears     = sheet("tears", 2)
title_r   = sheet("title_rabbit", 2)
jets_bay  = sheet("jets_bay", 5)

def emit(img):
    global frame_no
    img.save(os.path.join(OUT, f"f{frame_no:05d}.png"))
    frame_no += 1

def hold(base, n):
    for _ in range(n):
        emit(base)

def lighter(base, sprite, size, pos):
    """Composite a black-matte sprite over base via lighter blend."""
    sp = sprite.resize(size, Image.NEAREST) if size else sprite
    tmp = Image.new("RGB", (W, H), (0, 0, 0))
    tmp.paste(sp, pos)
    return ImageChops.lighter(base, tmp)

def scaled_cover(img, scale, panx=0, pany=0):
    """Scale img by `scale` around its center, then crop WxH at (panx, pany)."""
    w, h = img.size
    nw, nh = int(w * scale), int(h * scale)
    im = img.resize((nw, nh), Image.NEAREST)
    cx = (nw - W) // 2 + panx
    cy = (nh - H) // 2 + pany
    cx = max(0, min(nw - W, cx)); cy = max(0, min(nh - H, cy))
    return im.crop((cx, cy, cx + W, cy + H))

def text_center(img, s, size, fill, y, font="georgia"):
    d = ImageDraw.Draw(img)
    try:
        f = ImageFont.truetype("georgia.ttf", size)
    except Exception:
        f = ImageFont.load_default()
    bb = d.textbbox((0, 0), s, font=f)
    d.text(((W - bb[2] + bb[0]) // 2, y), s, fill=fill, font=f)
    return img

# =================================================================
# SHOT 01 â€” Seven Arms ident (24 master frames, hold x5 -> 120f)
for i in range(24):
    fr = load(rf"X:\tmp\arms\frames\frame_{i:02d}.png").resize((W, H), Image.NEAREST)
    hold(fr, 5)

# SHOT 02 â€” Burning World (48 x5 -> 240f)
for i in range(48):
    fr = load(rf"X:\tmp\burn\frames\frame_{i:02d}.png").resize((W, H), Image.NEAREST)
    hold(fr, 5)

# SHOT 03 â€” fade to black
hold(BG["black"], 12)

# SHOT 04 â€” dove wipe start: one dove enters bottom-left -> top-right, 30f
for i in range(30):
    base = BG["black"].copy()
    t = i / 29
    x = int(-140 + t * (W + 100)); y = int(200 - t * 120)
    base = lighter(base, dove[(i * 1) % 6], (200, 224), (x, y))
    emit(base)

# SHOT 05 â€” dove wall: instances added front(Z)-to-back, random phases, 30f
# rows fill from closest (largest, bottom-left origin) outward; wipe <=0.5s
instances = []  # (scale, x, y, phase0)
rr = random.Random(5)
for k in range(14):
    depth = k / 13.0
    scale = 1.0 - 0.45 * depth
    size = (int(200 * scale), int(224 * scale))
    x = int(-30 + depth * 90 + rr.randint(-24, 24))
    y = int(-40 + depth * 60 + rr.randint(-30, 30))
    instances.append((size, x, y, rr.randint(0, 5)))
for i in range(30):
    base = BG["black"].copy()
    n_visible = 1 + int(i / 29 * 13)   # front to back reveal
    for k in range(n_visible):
        size, x, y, p0 = instances[k]
        # doves fly bottom-left -> top-right away from camera
        drift = int(i * (2.4 - k * 0.12))
        base = lighter(base, dove[(i + p0) % 6], size, (x + drift, y - drift // 2))
    if i >= 24:  # sky sliver appears bottom-right at the very end
        sliver = Image.new("RGB", (90, 50), (63, 127, 217))
        mask = Image.new("L", sliver.size, 255)
        base.paste(sliver, (W - 86, H - 46), mask)
    emit(base)

# SHOT 06 â€” sky reveal: doves exit outward, 36f
for i in range(36):
    base = BG["sky_drum"].copy()
    t = i / 35
    for k in range(6):
        side = -1 if k % 2 == 0 else 1
        ph = (i + k) % 6
        x = int(W / 2 + side * (t * (W / 2 + 120) - 20) - 60)
        y = int(30 + (k % 3) * 34)
        base = lighter(base, dove[ph], (110, 124), (x, y))
    emit(base)

# SHOT 07 â€” vista: slow zoom out + slight pan down, 72f
for i in range(72):
    t = i / 71
    scale = 2.6 - 1.1 * t          # zoom out
    panx = int(-40 * t)
    pany = int(10 + 18 * t)
    emit(scaled_cover(BG["vista"], scale, panx, pany))

# SHOT 08 â€” flyover: jets cross low and close, 60f
for i in range(60):
    base = scaled_cover(BG["vista"], 2.0, int(60 - i * 2), 20)
    t = i / 59
    for k, (dx, dy, ph0) in enumerate([(-90, 30, 0), (-30, 12, 2), (30, 30, 4), (90, 12, 1)]):
        x = int(-60 + t * (W + 160) + dx * 0.6)
        y = 40 + dy - int(20 * math.sin(t * math.pi))
        base = lighter(base, jet[(i + ph0) % 6], (96, 72), (x, y))
        # contrail: fading dashes behind
        for c in range(3):
            cx = x - 70 - c * 26
            if cx > -20:
                base = lighter(base, jet[3], (40, 30), (cx, y + 22))
    emit(base)

# SHOT 09 â€” wedding crowd: mostly hold, distant jets crawl, banner cycle, 60f
for i in range(60):
    base = BG["crowd"].copy()
    jx = 200 + (i % 60) * 2
    for k, (jx2, jy2) in enumerate([(jx, 28), (jx + 12, 24), (jx + 24, 28), (jx + 12, 34)]):
        base = lighter(base, jet[0], (18, 12), (jx2, jy2))
    emit(base)

# SHOT 10 â€” Emelia face: track L, track R, twinge, forced smile, blink, 90f
seq = [(0, 20), (1, 20), (0, 12), (2, 18), (3, 30), (4, 12), (3, 38)]
for idx, n in seq:
    fr = lighter(BG["crowd_bokeh"].copy(), em_face[idx], (240, 240),
                 (40, 10))
    hold(fr, n // 1)  # ~1.5s total at these counts

# SHOT 11 â€” wrong colors: crimson jets cross fast + low, 30f
for i in range(30):
    base = BG["crowd"].copy()
    t = i / 29
    x = int(-80 + t * (W + 200))
    for k, dy in enumerate([26, 10, 30, 14]):
        base = lighter(base, jetw[(i + k) % 6], (72, 54), (x + k * 34, 30 + dy))
    # heads turn (swap crowd bg variant every 10 frames)
    if i >= 10:
        base = lighter(base, crowd_h[1], (60, 60), (150, 150))
        base = lighter(base, crowd_h[1], (60, 60), (40, 160))
    emit(base)

# SHOT 12 â€” Hamilton cracks: dart L, dart R wide, jaw set, 60f
for idx, n in [(0, 12), (1, 14), (2, 14), (3, 20)]:
    fr = lighter(BG["crowd_bokeh"].copy(), ha_face[idx], (240, 240), (40, 10))
    hold(fr, n)

# SHOT 13 â€” the run: both run cycles cross the colonnade, camera pans, 72f
for i in range(72):
    t = i / 71
    panx = int(t * 128)
    base = scaled_cover(BG["colonnade"], 1.25, panx, 0)
    ph = i % 6
    ex = int(-40 + t * (W * 0.7)); hx = ex - 70
    base = lighter(base, em_run[ph], (84, 112), (ex, 108))
    base = lighter(base, ha_run[ph], (84, 112), (hx, 104))
    # bouquet falls in the last third
    if i > 44:
        ft = (i - 44) / 27.0
        base = lighter(base, bouquet[min(3, int(ft * 4))], (22, 22),
                       (int(ex + 90), int(140 + ft * 90)))
    emit(base)

# SHOT 14 â€” the goodbye kiss closeup: Emelia window plate, hold w/ red pulse
for i in range(60):
    base = lighter(BG["pod_int"].copy(), em_win[0], (200, 200), (60, 30))
    if i >= 30:  # red warning wash intensifies
        wash = Image.new("RGB", (W, H), (0, 0, 0))
        d = ImageDraw.Draw(wash)
        a = int(60 + 40 * math.sin(i * 0.5))
        d.rectangle([0, 200, W, 240], fill=(a, 0, 0))
        base = ImageChops.lighter(base, wash)
    emit(base)

# SHOT 15 â€” separation: his smile, then zoom out: colony shrinks, 90f
for i in range(45):
    base = lighter(BG["pod_int"].copy(), ha_face[5], (230, 230), (45, 5))
    emit(base)
for i in range(45):
    t = i / 44
    scale = 1.6 - 1.0 * t
    fr = scaled_cover(BG["calliopea_ext"], scale, int(-60 * t), 0)
    fr = lighter(fr, tears[i % 2], (60, 60), (250, 170))
    emit(fr)

# SHOT 15B â€” pod rear: thrusters + her hand slides down, 60f
for i in range(60):
    base = BG["pod_rear"].copy()
    burn = pod_ext[0 if i < 20 else (1 if i < 40 else 2)]
    base = lighter(base, burn, (220, 220), (50, 10))
    wi = 0 if i < 20 else (1 if i < 40 else 2)
    base = lighter(base, em_win[wi], (150, 150), (85, 45))
    emit(base)

# SHOT 15C â€” whiplash: the fighter bay, jets pull out, John walks, 90f
for i in range(90):
    base = scaled_cover(BG["bay"], 1.2, int(-30 + (i / 89) * 60), 0)
    t = i / 89
    # a jet taxis and lifts (frames 0-3 of the bay sheet over time)
    ji = 0 if i < 30 else (1 if i < 45 else (2 if i < 60 else 3))
    jx = int(40 + max(0, i - 30) * 2.2)
    base = lighter(base, jets_bay[ji], (140, 96), (jx, 90))
    # John walks to a jet (walk cycle, unhurried)
    ph = (i // 6) % 4
    wx = int(30 + t * 120)
    base = lighter(base, ha_walk[ph], (72, 96), (wx, 130))
    emit(base)

# SHOT 16a â€” inside pod: sobs, hero music distant; shockwave shake at end, 60f
for i in range(60):
    if i < 44:
        base = lighter(BG["pod_int"].copy(), em_sob[(i // 8) % 4], (220, 220), (50, 20))
    else:
        sx = rr.randint(-6, 6); sy = rr.randint(-4, 4)
        base = Image.new("RGB", (W, H), (0, 0, 0))
        shaken = BG["pod_int"].copy()
        base.paste(shaken, (sx, sy))
        base = lighter(base, em_sob[2], (220, 220), (50 + sx, 20 + sy))
    emit(base)

# SHOT 16b â€” the unwrap through the window: broken colony + red sparkles, 90f
for i in range(90):
    t = i / 89
    base = scaled_cover(BG["broken"], 1.7 - 0.55 * t, int(-20 * t), int(-10 * t))
    # red sparkles (people-sized, shapeless) blooming in the coils
    rr2 = random.Random(i)
    for _ in range(int(2 + t * 8)):
        sx, sy = rr2.randint(90, 240), rr2.randint(60, 190)
        base = lighter(base, tears[1], (rr2.randint(8, 16), rr2.randint(8, 16)), (sx, sy))
    # her hand slides down the glass (tears overlay cycles)
    if i < 30:
        base = lighter(base, tears[i % 2], (70, 70), (240, 120))
    # the featured fighter wipes across at the end
    if i >= 72:
        wt = (i - 72) / 17.0
        base = lighter(base, jetw[3], (150, 100), (int(-140 + wt * (W + 200)), int(60 + wt * 40)))
    emit(base)

# SHOT 17 â€” the lone fighter: one sprite recedes, 48f
for i in range(48):
    t = i / 47
    base = scaled_cover(BG["broken"], 1.2, 0, 0)
    sc = int(70 * (1 - t * 0.7))
    base = lighter(base, jetw[3], (max(8, sc), max(6, sc * 2 // 3)),
                   (int(100 + t * 140), int(90 - t * 30)))
    emit(base)

# SHOT 18 â€” title: rabbit silhouette + STAR BUNNY 32 fade in, 150f
for i in range(150):
    base = scaled_cover(BG["stars"], 1.0, -((i // 3) % 80), 0)
    base = lighter(base, title_r[(i // 15) % 2], (90, 68), (120, 70))
    a = min(1.0, i / 40)
    if a > 0:
        base = text_center(base, "STAR BUNNY 32", 44, (232, 220, 200), 150)
    emit(base)

print(f"composed {frame_no} frames @ {FPS} fps = {frame_no / FPS:.1f}s")

