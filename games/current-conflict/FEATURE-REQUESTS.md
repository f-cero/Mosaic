# Current Conflict — Feature Requests

Engine gaps this game needs, in dependency order. Each entry names what "done"
means. Nothing here is approved work.

**Revised 2026-12-22:** the game is **first and third person**, not top-down.
That reorders everything below: the 3D view is now the first gate, and the
LoRa item from v0.1 is withdrawn — no game in this batch needs LoRa.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| CC-1 | **Software 3D renderer at 320×240** | Both cameras. No 3D path exists. | `docs/01`, `core/ppu` | Textured cells, 60 fps measured — go/no-go |
| CC-2 | **First-person camera + weapon viewmodel** | Hip and aimed fire. | PPU layers | Weapon sways, recoils, flashes; near plane clips walls |
| CC-3 | **Third-person camera with pull-in** | 3P mode; over-the-shoulder, no wall clipping. | PPU + occlusion | Pulls in on collision; aim stays screen-centre |
| CC-4 | **Identical hit registration in 1P and 3P** | Switching camera must not change the game. | VM + camera | Same shot resolves the same in both |
| CC-5 | **Line-of-sight / vision cone** | Patrol sight, cover, suppression — the tactical core. | `docs/01`, VM | ±48° cone, ≤ 150 cycles/ray, cached per tile |
| CC-6 | **Sprite animation tracks (FR-2)** | Poses, hit reactions, 8-direction 3P character. | `docs/01` §3 | Track declared, engine advances frames |
| CC-7 | **Encoder + gyro aiming** | Fast turn on ENC0, fine aim on the gyro, hip/ADS. | `docs/33`, PLAT-016…025 | A strafing target tracked at 20 tiles without oscillation |
| CC-8 | **Squad radial on ENC1** | 8 orders selectable while moving. | `docs/22`, `docs/15` | ≤ 1.5 s selection, no menu pause |
| CC-9 | **Cartridge save memory** | Suspend-safe checkpoint, campaign state. | `docs/07` | ≤ 8 KB, CRC, survives power-off |
| CC-10 | **Topology A host + client** | 4v4 — half the brief. | `docs/23` | 4 clients, 10 Hz state, 30 Hz input, keyframe reconnect |
| CC-11 | **Vehicle motion primitive** | Jeep/APC/heli/boat with mass and turn rate. | VM arithmetic | Integrated in engine, not bytecode |
| CC-12 | **Content rating field** | Yellow tier declared in the manifest. | `docs/32` | Build refuses a cart with no tier |

## Notes

- **CC-1 before CC-5.** Without a view there is nothing to occlude. But CC-5 is
  what makes it a tactical shooter rather than a shooter-shaped thing.
- **CC-7 is not optional.** An encoder alone cannot track a moving target — one
  detent is several degrees. The gyro is what makes aiming possible, and its
  anti-drift scheme is a hardware requirement, not polish (`docs/33`).
- **No LoRa.** Withdrawn. `docs/28` wires the SX1262 and it stays unwired by
  game code until some game can justify it (PLAT-040).
