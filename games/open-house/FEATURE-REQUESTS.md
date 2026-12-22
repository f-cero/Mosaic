# Open House — Feature Requests

The social game is the heaviest *platform* dependency in the batch and the
lightest *renderer* dependency.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| OH-1 | **Avatar layer compositing** | 8 paper-doll layers × 8 occupants would blow the 128-entry OAM table if each layer is an entry. | `docs/01` §3 | An avatar composites its layers into a cached cell, or 4-layer LOD at distance; 8 avatars on screen at 60 fps |
| OH-2 | **Topology A room host** | The room *is* the game. | `docs/23` | One host, 2-8 clients, 10 Hz avatar state, join/leave without a restart |
| OH-3 | **Persistence** | Unlock flags and room layout across sessions. | `docs/07` | ≤ 8 KB per cart, CRC-checked, survives power-off |
| OH-4 | **Encoder-driven radial UI** | Phrase chat. No keyboard exists on the pad. | `docs/22`, `docs/15` | A radial of ≤ 24 phrases, driven by encoder rotation, selectable in ≤ 1.5 s |
| OH-5 | **Room authoring in Studio** | Player-hosted rooms are the content engine. | `docs/05` | A room scene + furniture set exports as a loadable cart scene |
| OH-6 | **Sprite animation tracks (FR-2)** | Walk cycles, emotes, sit. | `docs/01` §3 | Shared engine work |

## Notes

- **OH-2 gates the project completely.** A social game without a network is a
  dollhouse. This is honest: until `docs/23` has running code, Open House can
  only be prototyped as an offline scene with local avatars.
- **No-economy is a requirement, not a preference.** Any future feature that
  introduces currency, scarcity, rotation or a limited window contradicts the
  brief and must be rejected at review, not debated.
- OH-1 is the one interesting rendering problem: paper-doll compositing under a
  hard OAM cap. Resolve it before authoring 8 layers of costume art.
