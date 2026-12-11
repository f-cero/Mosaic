from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "output_30s_rgbfix"
frames_dir = OUT / "frames"
starts = [0, 120, 240, 270, 300, 390, 480, 600, 690, 780, 870, 960, 1050, 1140, 1230, 1590, 1680]
lengths = [120, 120, 30, 30, 90, 90, 120, 90, 90, 90, 90, 90, 90, 90, 360, 90, 120]
names = ["Seven Arms", "Burning World", "Black reset", "Dove wipe", "Colony vista", "Wedding", "Emelia smile", "Strike", "Hamilton", "Run/pod", "Goodbye kiss", "Pod separation", "Fighter bay", "Emelia sob", "Unwrap", "Lone fighter", "Title"]
for group in range(3):
    batch = list(range(group * 6, min(group * 6 + 6, len(names))))
    sheet = Image.new("RGB", (960, ((len(batch) + 2) // 3) * 260), (14, 16, 22))
    draw = ImageDraw.Draw(sheet)
    for pos, index in enumerate(batch):
        frame = starts[index] + lengths[index] // 2
        image = Image.open(frames_dir / f"frame{frame:03}.png").convert("RGB")
        image = image.resize((320, 240), Image.Resampling.NEAREST)
        x, y = (pos % 3) * 320, (pos // 3) * 260
        sheet.paste(image, (x, y + 20))
        draw.text((x + 6, y + 3), f"{names[index]} / f{frame}", fill="white")
    path = OUT / f"contact_{group + 1}.png"
    sheet.save(path)
    print(path)
