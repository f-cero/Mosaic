# Full Send — Feature Requests

Engine gaps this game needs. The first two decide whether the project is
affordable at all.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| FS-1 | **Affine ground plane, per-scanline** | The road. `AFFINE`/`AFFINE2` exist in spec; no shipped content exercises them. | `docs/01` §1, PPU | A 320×240 frame with a perspective tile plane at 60 fps, fill rate measured |
| FS-2 | **Per-sprite depth scale** | 7 opponents shrinking into the distance, without exhausting the 16 shared affine matrices. | `docs/01` §3 | N sprites each with an independent scale factor; 16-matrix cap either raised or worked around |
| FS-3 | **Per-surface grip parameters** | Road / water / air are the same model with different constants. | VM arithmetic | Surface constants readable from the level record, not hard-coded |
| FS-4 | **Split-screen (2 viewports)** | Optional. Two 160×120 views. | PPU modes | Two viewports render at 60 fps, or the feature is formally declined |
| FS-5 | **Cartridge save memory** | Garage, licences, heat level. | `docs/07` | ≤ 8 KB persisted, CRC-checked |
| FS-6 | **Topology A races** | Online races; the lowest-risk netcode in the batch (10 Hz, no hit adjudication). | `docs/23` | 4 racers, state interpolation, position reconciliation |
| FS-7 | **Pitch-tracked synth instrument** | Engine note from RPM with no PCM path. | `docs/01` §4 | A MIDI instrument whose pitch and timbre follow a VM variable per frame |

## Notes

- **FS-1 first.** If the affine plane cannot hold 60 fps with 8 sprites, the game
  is a top-down racer instead of a chase-cam one, and the design changes shape.
  Measure before authoring 32 tracks.
- FS-7 is the single cheapest thing in this document and the one players will
  notice most: a synth engine note that rises through the gears is the genre's
  entire sensory hook.
