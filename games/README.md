# Games

Five projects, scaffolded 2026-12-22. Each folder holds a design draft
(`GDD.md`), the engine features it needs (`FEATURE-REQUESTS.md`), an atomic
task ledger (`TODO.md`), and a `demo/` cart that mounts.

**Read `QUALITY.md` first**, then `docs/39-building-a-game.md` — the recipe, in the order you would actually do it. Rule 0 is "don't degrade quality on purpose", and
it exists because this batch's first pass broke it.

| Folder | Working title | What it is | Camera | Online | Hardest gate |
|---|---|---|---|---|---|
| `current-conflict/` | Current Conflict | Tactical squad shooter, single-player campaign + 4v4 | **1st + 3rd person** | Yes (Wi-Fi) | Software 3D at 320×240 |
| `lambda-of-doom-tournament/` | Lambda of Doom: Tournament | Low-poly arena shooter, tongue-in-cheek GoldenEye-64 lineage; each planet is a rule set | **1st + 3rd person** | Yes (Wi-Fi) | Software 3D at 320×240 |
| `full-send/` | Full Send *(placeholder)* | Arcade racing: karts → formula-class → boats → planes → space | Chase cam, **QFA** | Yes (Wi-Fi) | Affine ground plane at 60 fps |
| `unbalanced/` | Unbalanced | 2D platformer where the build matters more than execution | Side-on 2D | No | Sprite animation tracks |
| `open-house/` | Open House *(placeholder)* | Isometric social space, dress-up, party minigames, no shops | Isometric 2.5D | Yes (Wi-Fi) | Room hosting, OAM compositing |

## Standing facts

- Console chip is **ESP32-S3-WROOM-1-N16R8**: dual-core 240 MHz, 8 MB PSRAM,
  **Wi-Fi + BLE 5** (`docs/24` §3). Wi-Fi is why online is a target.
- The **P4 PPU carries no radio** by design; it has no OS to host a stack.
- **320×240 is the only shipping resolution.** No cart sets `qfa=1`; the build
  refuses it without `--allow-qfa`, which exists for measuring a cart on weaker
  hardware (`QUALITY.md` Rule 1). Half-res is a *player* option in the options
  menu (PLAT-043), default off. Full Send's chunky look is art direction, not a
  downscale.
- **LoRa (SX1262/E22) is on the board and assigned to no game.** It is a niche,
  long-range, low-rate transport — orders and beacons, not a 60 Hz tick. It is
  not shoehorned into any project here (`TODO.md` PLAT-040).
- **Networking is unstarted** (`docs/23`). It blocks the online half of three
  games and is a platform project, not a game one.
- **Aiming** is encoder = fast turn, gyro = fine aim, with hip and aimed modes
  (`docs/33`). Nothing is implemented yet.
- **Content rating** is a self-applied three-tier label, red/yellow/green, names
  TBD (`docs/32`). No ESRB submission. `rating=` defaults to **red** when absent,
  the build never fails over it, and nothing is enforced — it is advisory data
  for a parent glancing at a device.

## Superseded

`current-conflict/demo/` still contains the M1 top-down movement seed from the
first pass. It is **superseded** by the 1st/3rd-person direction: the art is
reusable as ground texture, the camera is not. See `CC-000` in that folder's
`TODO.md`.

## Build a stub

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -G Ninja   # CLI-only if SDL2 is absent
cmake --build build --target mosaic -j
./build/mosaic build games/current-conflict/demo/current-conflict.mpj -o /tmp/cc.mcart
./build/mosaic validate /tmp/cc.mcart
./build/mosaic run /tmp/cc.mcart --frames 60 --right --screenshot /tmp/cc.png
```
