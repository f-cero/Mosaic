# Games

Five new projects, scaffolded 2026-12-22. Each folder holds a design draft
(`GDD.md`), the engine features it needs (`FEATURE-REQUESTS.md`), and a
`demo/` cart that mounts and runs.

**None of these are in production.** Every cart in `demo/` is a placeholder
baseline — the proven Starfall graph, renamed — so that each project has a
mountable target from day one. Gameplay is design-stage.

| Folder | Working title | What it is | Ships online? | Hardest gate |
|---|---|---|---|---|
| `current-conflict/` | Current Conflict | Top-down tactical squad shooter, single-player campaign + 4v4 | Yes (Wi-Fi) | Topology A netcode (`docs/23`), line-of-sight |
| `lambda-of-doom-tournament/` | Lambda of Doom: Tournament | Raycast arena shooter; each planet is a rule set | Yes (Wi-Fi) | A raycaster that holds 60 fps at 160×120 |
| `full-send/` | Full Send *(placeholder)* | Arcade racing: karts → formula-class → boats → planes → space | Yes (Wi-Fi) | Affine ground plane at 60 fps |
| `unbalanced/` | Unbalanced | 2D platformer where the build matters more than execution | No | Sprite animation tracks (FR-2) |
| `open-house/` | Open House *(placeholder)* | Isometric social space, dress-up, party minigames, no shops | Yes (Wi-Fi) | Topology A room hosting, OAM compositing |

Cross-cutting facts, from the platform spec rather than from taste:

- The console chip is an **ESP32-S3-WROOM-1-N16R8**: dual-core 240 MHz, 8 MB
  PSRAM, **Wi-Fi + BLE 5**. Wi-Fi is why online play is a target and not a
  fantasy (`docs/24` §3).
- The **P4 PPU has no radio**, by design — it has no OS to host a stack.
- A separate **LoRa SX1262 (E22-900M22S)** is on the board at 22 dBm
  (`docs/28`). It is wired, undriven, and **not** a game tick transport: at
  LoRa rates it carries orders, text and matchmaking beacons, not 60 Hz state.
- **Networking is unstarted.** `docs/23` states that no code implements either
  topology. Three of these five games depend on it, so it is the batch's shared
  critical path, and it is a platform project rather than a game project.

## Original brief (verbatim, 2026-12-22)

> Let's start a few new games projects in respective folders. We need two shooter
> games, a realistic military campaign single player with online multiplayer
> called Current Conflict which is every socom, call of duty, battlefield, and
> counter-strike mixed together; then the fantasy sci-fi shooter Lambda of Doom:
> Tournament where we mash up all the classics, half life, doom, unreal, quake,
> duke nukem, left for dead, team fortress, and use an interplanetary system for
> the game modes, the many game types being different campaigns of battle. We
> need a racing game that's everything from go karts to formula A (formula 1 is
> probably legally distinct) and even planes and boats and space jet things,
> tracks based on real places with two single player campaigns: zero to hero
> where you start out a scrappy nobody and rise through the ranks, then live fast
> and do coke where you're some kind of criminal and you upgrade your car to do
> better crimes, maybe stealing cars, too. "Unbalanced" is a 2D side scrolling
> platformer where you play an overpowered and way too capable character but the
> difficulty scales up to insane levels where loadouts and builds become more
> important than just being good, a strategy platformer for people who've seen it
> all, mixing Castelvania, Mario, Sonic, Metal Slug, etc. And let's round out
> this batch with a fun avatar based isometric view online social interaction game
> combining dress up elements with group activities, like Mario Party meets Habo
> Hotel and games like Hello Kitty Online or Ragnarok Online and Maple Story,
> with no paid content and no "shops" or limited edition of anything, because
> rarity of an outfit isn't important, it's the interactions and community.

## Build a stub

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -G Ninja   # CLI-only if SDL2 is absent
cmake --build build --target mosaic -j
./build/mosaic build games/current-conflict/demo/current-conflict.mpj -o /tmp/cc.mcart
./build/mosaic validate /tmp/cc.mcart
./build/mosaic run /tmp/cc.mcart --frames 60 --right --screenshot /tmp/cc.png
```
