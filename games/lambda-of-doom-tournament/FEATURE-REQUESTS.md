# Lambda of Doom: Tournament — Feature Requests

Engine gaps this game needs, in risk order. The first one can kill the project.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| LD-1 | **Software 3D renderer at 320×240** | The entire view, in both cameras. No 3D path exists in the engine. | `docs/01` (new render mode), `core/ppu` | Textured cells, per-column depth, 60 fps **measured** — go/no-go |
| LD-2 | **Depth-sorted billboard sprites** | Enemies and pickups occluded by geometry in both cameras. | `docs/01` §3 | A sprite behind a wall is not drawn; sort cost bounded at 64 actors |
| LD-3 | **First-person camera + viewmodel layer** | 1P mode, weapon sway/recoil/flash. | PPU layers, VM | Camera node with pitch/yaw and near-plane clip; viewmodel above the world |
| LD-4 | **Third-person camera with pull-in** | 3P mode; camera must not end up inside a wall. | PPU + occlusion query | Camera orbits, shortens on collision, no clipping artifacts |
| LD-5 | **Per-plane palette swap at runtime** | Seven planets over one texture atlas. | `docs/01` §1 | Palettes rewrite at level load without a re-mount |
| LD-6 | **Mutable tile cells** | Grit's destructible scenery. | `docs/02` level record | VM rewrites a cell, renderer reflects it next frame |
| LD-7 | **Sprite animation tracks (FR-2)** | Enemy walk/attack/death; 3P character set. | `docs/01` §3 | Actor declares a track; no per-frame VM writes |
| LD-8 | **Topology A multiplayer** | Hive co-op and Bastion 4v4. | `docs/23` | Shared with the platform item, not game-specific |

## Notes

- **LD-1 is the gate.** v0.1 proposed a raycaster because it was cheaper; that
  was reverted because a raycaster cannot render a third-person camera at all.
  Build the smallest 3D pipeline that works, measure it, then decide scope.
- **LD-3 and LD-4 are one feature with two modes**, not two features. Build the
  camera abstraction once so 1P and 3P cannot drift apart on hit registration.
- LD-5 is cheap and disproportionately valuable: one texture set, seven moods.
- **No LoRa feature is requested or wanted here.** See PLAT-040.
