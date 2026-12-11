from pathlib import Path
import random
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"


def font(name: str, size: int):
    return ImageFont.truetype(rf"C:\Windows\Fonts\{name}", size)


def make_title():
    source = ROOT.parent / "art" / "esper_demo_generated" / "04_emelia_title.png"
    image = Image.open(source).convert("RGB").resize((160, 120), Image.Resampling.LANCZOS)
    draw = ImageDraw.Draw(image)
    large, small = font("consolab.ttf", 11), font("consola.ttf", 8)
    draw.rectangle((3, 2, 104, 17), fill=(8, 12, 31))
    draw.text((6, 4), "STAR BUNNY 32", font=large, fill=(255, 238, 155),
              stroke_width=1, stroke_fill=(11, 19, 48))
    draw.text((111, 30), "CREW", font=small, fill=(90, 231, 239))
    for y in (42, 64, 86):
        draw.rectangle((108, y, 157, y + 16), fill=(6, 14, 32), outline=(85, 174, 201), width=1)
        draw.rectangle((111, y + 3, 122, y + 13), outline=(112, 163, 179), width=1)
        draw.text((125, y + 4), "EMPTY", font=small, fill=(189, 211, 215))
    draw.rectangle((3, 105, 157, 118), fill=(7, 11, 27), outline=(246, 187, 83), width=1)
    draw.text((9, 108), "PRESS START / A: FLY", font=small, fill=(242, 230, 185))
    image.quantize(colors=16, method=Image.Quantize.MEDIANCUT,
                   dither=Image.Dither.NONE).convert("RGB").save(ASSETS / "title.png")


def make_flight():
    width, height = 160, 120
    image = Image.new("RGB", (width, height), (4, 7, 20))
    pixels = image.load()
    random.seed(32)
    for y in range(height):
        for x in range(width):
            if y > 78:
                curve = int(82 + 0.0025 * (x - 80) * (x - 80))
                if y >= curve:
                    t = (y - curve) / max(1, height - curve)
                    pixels[x, y] = (int(12 + 14 * t), int(22 + 25 * t), int(48 + 42 * t))
    for _ in range(130):
        x, y = random.randrange(width), random.randrange(2, 92)
        pixels[x, y] = random.choice(((101, 153, 205), (184, 217, 255),
                                      (68, 111, 167), (250, 204, 143)))
    draw = ImageDraw.Draw(image)
    for x in range(-20, 181, 20):
        draw.line((80, 70, x, 115), fill=(22, 62, 91), width=1)
    for y in (88, 97, 107):
        draw.line((0, y, 159, y), fill=(18, 49, 76), width=1)
    draw.arc((-36, 52, 196, 150), 180, 360, fill=(64, 176, 207), width=2)
    draw.arc((-20, 60, 180, 142), 180, 360, fill=(23, 87, 139), width=1)
    tiny = font("consola.ttf", 7)
    draw.rectangle((0, 0, 159, 10), fill=(5, 9, 20))
    draw.text((3, 1), "CALLIOPEA L2 / VECTOR RANGE", font=tiny, fill=(145, 222, 228))
    draw.rectangle((2, 105, 46, 118), fill=(5, 9, 20), outline=(58, 147, 166))
    draw.text((5, 108), "HULL 03", font=tiny, fill=(142, 238, 219))
    draw.rectangle((113, 105, 157, 118), fill=(5, 9, 20), outline=(178, 110, 115))
    draw.text((117, 108), "LOCK --", font=tiny, fill=(241, 171, 132))
    image.quantize(colors=16, method=Image.Quantize.MEDIANCUT,
                   dither=Image.Dither.NONE).convert("RGB").save(ASSETS / "flight.png")


def key_vector_atlas():
    image = Image.open(ASSETS / "ships.png").convert("RGBA")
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
    print("built QFA title, flight corridor, transparent SVG-derived sprite sheet")
