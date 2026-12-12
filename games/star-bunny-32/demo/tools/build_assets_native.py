from pathlib import Path
import random
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"

# NATIVE (320x240) asset build — no QFA, no pixel doubling. All UI is authored
# 1:1 at display resolution so it stays crisp on the CYD panel.
W, H = 320, 240


def font(name: str, size: int):
    return ImageFont.truetype(rf"C:\Windows\Fonts\{name}", size)


def make_title():
    # Emelia title portrait master is high-res; fit to full frame.
    source = ROOT.parent / "art" / "esper_demo_generated" / "04_emelia_title.png"
    image = Image.open(source).convert("RGB")
    sw, sh = image.size
    sc = max(W / sw, H / sh)
    nw, nh = round(sw * sc), round(sh * sc)
    image = image.resize((nw, nh), Image.Resampling.LANCZOS)
    image = image.crop(((nw - W) // 2, (nh - H) // 2,
                        (nw - W) // 2 + W, (nh - H) // 2 + H))
    draw = ImageDraw.Draw(image)
    large, small = font("consolab.ttf", 22), font("consola.ttf", 14)
    draw.rectangle((6, 4, 210, 34), fill=(8, 12, 31))
    draw.text((12, 8), "STAR BUNNY 32", font=large, fill=(255, 238, 155),
              stroke_width=1, stroke_fill=(11, 19, 48))
    draw.text((230, 60), "CREW", font=small, fill=(90, 231, 239))
    for y in (84, 128, 172):
        draw.rectangle((216, y, 314, y + 32), fill=(6, 14, 32),
                       outline=(85, 174, 201), width=1)
        draw.rectangle((222, y + 6, 244, y + 26), outline=(112, 163, 179), width=1)
        draw.text((250, y + 8), "EMPTY", font=small, fill=(189, 211, 215))
    draw.rectangle((6, 210, 314, 236), fill=(7, 11, 27),
                   outline=(246, 187, 83), width=1)
    draw.text((18, 216), "PRESS START / A: FLY", font=small, fill=(242, 230, 185))
    # Palette budget stays modest; no dither (flat pixel look, native res).
    image.quantize(colors=64, method=Image.Quantize.MEDIANCUT,
                   dither=Image.Dither.NONE).convert("RGB").save(ASSETS / "title.png")


def make_flight():
    image = Image.new("RGB", (W, H), (4, 7, 20))
    pixels = image.load()
    random.seed(32)
    for y in range(H):
        for x in range(W):
            if y > 156:
                curve = int(164 + 0.0025 * (x - 160) * (x - 160))
                if y >= curve:
                    t = (y - curve) / max(1, H - curve)
                    pixels[x, y] = (int(12 + 14 * t), int(22 + 25 * t),
                                    int(48 + 42 * t))
    for _ in range(260):
        x, y = random.randrange(W), random.randrange(4, 184)
        pixels[x, y] = random.choice(((101, 153, 205), (184, 217, 255),
                                      (68, 111, 167), (250, 204, 143)))
    draw = ImageDraw.Draw(image)
    for x in range(-40, 361, 40):
        draw.line((160, 140, x, 230), fill=(22, 62, 91), width=1)
    for y in (176, 194, 214):
        draw.line((0, y, 319, y), fill=(18, 49, 76), width=1)
    draw.arc((-72, 104, 392, 300), 180, 360, fill=(64, 176, 207), width=2)
    draw.arc((-40, 120, 360, 284), 180, 360, fill=(23, 87, 139), width=1)
    tiny = font("consola.ttf", 12)
    draw.rectangle((0, 0, 319, 20), fill=(5, 9, 20))
    draw.text((6, 2), "CALLIOPEA L2 / VECTOR RANGE", font=tiny, fill=(145, 222, 228))
    draw.rectangle((4, 210, 92, 236), fill=(5, 9, 20), outline=(58, 147, 166))
    draw.text((10, 216), "HULL 03", font=tiny, fill=(142, 238, 219))
    draw.rectangle((226, 210, 314, 236), fill=(5, 9, 20), outline=(178, 110, 115))
    draw.text((234, 216), "LOCK --", font=tiny, fill=(241, 171, 132))
    image.quantize(colors=64, method=Image.Quantize.MEDIANCUT,
                   dither=Image.Dither.NONE).convert("RGB").save(ASSETS / "flight.png")


def key_vector_atlas():
    # 2x nearest-neighbor: same pixel art, native-res frames (32x32).
    image = Image.open(ASSETS / "ships.png").convert("RGBA")
    image = image.resize((image.width * 2, image.height * 2),
                         Image.Resampling.NEAREST)
    pixels = image.load()
    for y in range(image.height):
        for x in range(image.width):
            r, g, b, _ = pixels[x, y]
            if r < 5 and g < 5 and b < 5:
                pixels[x, y] = (0, 0, 0, 0)
    image.save(ASSETS / "ships_rgba.png")


if __name__ == "__main__":
    make_title()
    make_flight()
    key_vector_atlas()
    print("built NATIVE 320x240 title, flight corridor, 2x sprite sheet")
