# Unbalanced — Feature Requests

This is the most tractable game in the batch and it needs the fewest new engine
features. Two of them are already open requests from Star Bunny 32.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| UB-1 | **Sprite animation tracks (FR-2, already open)** | Dash, whip, shoot, hit-react. A platformer without actor animation is not shippable. | `docs/01` §3, `docs/03` | Actor declares a track; engine advances frames with no per-frame VM writes |
| UB-2 | **Multi-layer parallax (FR-1, already open)** | Acts 3-6 assume depth layers. | `docs/01` §2, `mosaic video compose` | N BG layers with independent scroll rates, authored once |
| UB-3 | **Cartridge save memory** | Checkpoints, unlocks, Daily Contract seed record. | `docs/07` | ≤ 8 KB persisted |
| UB-4 | **Deterministic seeded RNG in the VM** | The Director must produce the same level from the same seed on every unit. | `docs/03` ISA | A seed opcode and a documented generator; same seed → identical level |
| UB-5 | **Tile collision query** | Slope/one-way/solid classification read by the VM per frame. | `docs/02` | Cell flags queryable, < 50 cycles |
| UB-6 | **Palette cycling** | Act identity and hazard telegraphs. | `docs/01` §1 | Per-frame palette entries writable from the VM |

## Notes

- **Nothing here is a new renderer** — unlike Lambda's raycaster and Full Send's
  affine plane. Unbalanced is the batch's proof that the platform can ship a
  game, and it should be scheduled as such.
- UB-1 and UB-2 are Star Bunny 32's FR-2 and FR-1. They are the platform's most
  requested features and this project is the best argument for building them:
  a 2D action game is where animation tracks pay for themselves immediately.
