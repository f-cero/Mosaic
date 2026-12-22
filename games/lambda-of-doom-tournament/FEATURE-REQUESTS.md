# Lambda of Doom: Tournament — Feature Requests

Engine gaps this game needs, in risk order. The first one can kill the project.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| LD-1 | **Column raycaster + depth buffer** | The entire first-person view. No raycast path exists in the engine today. | `docs/01` (new render mode), `core/ppu` | 160×120, 240 wall columns, textured, 60 fps on measured hardware — **measure before authoring** |
| LD-2 | **Depth-sorted billboard sprites** | Monsters and pickups must be occluded per column by walls. Affine sprites have no depth test. | `docs/01` §3, PPU | A sprite behind a wall is not drawn; sorting is O(n log n) at n ≤ 64 |
| LD-3 | **Per-plane palette swap at runtime** | Seven planets, one texture atlas. The whole art budget depends on it. | `docs/01` §1 (2×256 banks) | Palettes can be rewritten mid-frame between level loads without a re-mount |
| LD-4 | **Mutable tile cells** | Grit's destructible scenery. | `docs/02` level record | A cell's tile id can be rewritten by the VM and re-rendered next frame |
| LD-5 | **Sprite animation tracks (FR-2)** | Monster walk/attack/death cycles. | `docs/01` §3 | Same as CC-2 — shared engine work |
| LD-6 | **Topology A multiplayer** | Hive co-op and Bastion 4v4. | `docs/23` | Shared with CC-5 |

## Notes

- **LD-1 is a go/no-go gate.** Everything else is conventional engine work; a
  raycaster that cannot hold 60 fps at 160×120 makes the entire design invalid.
  Build the renderer, measure it, then decide whether the game exists.
- LD-1 and LD-2 are the only places in this batch where the engine must grow a
  genuinely new renderer. Everything else is a smaller feature.
- LD-3 is cheap and disproportionately valuable: one texture set, seven moods.
