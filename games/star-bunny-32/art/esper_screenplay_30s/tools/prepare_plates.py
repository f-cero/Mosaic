"""Copy selected canon/storyboard masters and make QFA MVID source plates.

This script only scales and palette-reduces individual stills; Mosaic's `.mvj`
composer produces all motion and the final movie.
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
REPO = ROOT.parents[3]
SRC_DIR = ROOT / "sources"
SRC_DIR.mkdir(parents=True, exist_ok=True)

SOURCES = {
    "01_seven_arms": REPO / "games/star-bunny-32/art/esper_demo_generated/01_seven_arms.png",
    "02_burning_world": REPO / "games/star-bunny-32/art/esper_demo_generated/02_burning_world.png",
    "03_black": REPO / "games/star-bunny-32/art/bgs/bg_black.png",
    "04_dove_flock": REPO / "games/star-bunny-32/art/esper_screenplay_30s/05_dove_flock.png",
    "05_colony_vista": REPO / "games/star-bunny-32/storyboard/calliopea/sb4_colony_vista.png",
    "06_wedding": REPO / "games/star-bunny-32/art/esper_screenplay_30s/04_wedding.png",
    "07_emelia_smile": REPO / "games/star-bunny-32/storyboard/intro/shot10_emelia_smile.png",
    "08_wrong_colors": REPO / "games/star-bunny-32/storyboard/intro/shot11_wrong_colors.png",
    "09_hamilton_dog": REPO / "games/star-bunny-32/storyboard/intro/shot12_hamilton_dog.png",
    "10_run_dog": REPO / "games/star-bunny-32/storyboard/intro/shot13_run_dog.png",
    "11_goodbye_kiss": REPO / "games/star-bunny-32/art/esper_screenplay_30s/11_goodbye_kiss_dog.png",
    "12_pod_outside": REPO / "games/star-bunny-32/storyboard/intro/shot15B_pod_outside.png",
    "13_fighter_bay": REPO / "games/star-bunny-32/storyboard/intro/shot15C_fighter_bay.png",
    "14_sob_inside": REPO / "games/star-bunny-32/storyboard/intro/shot16A_sob_inside_pod.png",
    "15_unwrap": REPO / "games/star-bunny-32/storyboard/intro/shot16_the_unwrap.png",
    "16_lone_fighter": REPO / "games/star-bunny-32/storyboard/intro/shot17_lone_fighter.png",
    "17_title": REPO / "games/star-bunny-32/demo/assets/title.png",
}

for name, source in SOURCES.items():
    if not source.is_file():
        raise FileNotFoundError(source)
    image = Image.open(source).convert("RGB")
    size = (160, 120) if name == "17_title" else (256, 192)
    image = image.resize(size, Image.Resampling.LANCZOS)
    image = image.quantize(colors=64, method=Image.Quantize.MEDIANCUT,
                           dither=Image.Dither.NONE).convert("RGB")
    output = SRC_DIR / f"{name}.png"
    image.save(output)
    print(f"{output.name}: {size[0]}x{size[1]} (64-color source plate)")
