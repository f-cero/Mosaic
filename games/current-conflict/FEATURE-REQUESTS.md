# Current Conflict — Feature Requests

Engine gaps this game needs, in dependency order. Each entry names the doc that
would have to change and what "done" means. Nothing here is approved work.

| # | Feature | Why this game needs it | Touch points | Done means |
|---|---|---|---|---|
| CC-1 | **Per-tile line-of-sight / vision cone** | A tactical shooter without occlusion is a top-down brawler. Patrol sight cones and cover must be real. | `docs/01` (add a LOS query), `core/`, VM opcode | VM can ask "is cell (x,y) visible from (x0,y0) with radius r and cone θ" in < 100 cycles |
| CC-2 | **Sprite animation tracks (FR-2)** | Prone/crouch/aim poses, hit reactions, 4-direction operator sheets. | `docs/01` §3 OAM, `docs/03` | An actor declares `track=walk` and the engine advances frames; no per-frame VM writes |
| CC-3 | **Squad command radial + encoder binding** | The signature input. Encoders exist on the pad but no UI layer uses them. | `docs/22` (input), `docs/15` (theme) | Encoder rotation + press delivered as a first-class input event with absolute and delta values |
| CC-4 | **Cartridge save memory** | Campaign progress, squad wounds, suspend-safe checkpoint. | `docs/07` lists it unimplemented | A cart can persist ≤ 8 KB across power-off, CRC-checked |
| CC-5 | **Topology A host + client** | Competitive 4v4 — half the brief. | `docs/23` Topology A, `docs/12` withdrawn | One authoritative session, 4 clients, 10 Hz state, input at 30 Hz, reconnect to keyframe |
| CC-6 | **Vehicle motion primitive** | Jeep/APC/heli/boat with mass and turn rate. | VM arithmetic only today | A vehicle entity with accel/turn/mass integrated in engine, not bytecode |
| CC-7 | **LoRa driver (SX1262)** | Field Relay research mode. | `docs/28` (wired, undriven), `docs/04` | Send/receive ≤ 200 B frames at 868/915 MHz from the VM |

## Notes

- **CC-1 before CC-2.** LOS is the mechanic; animation is presentation. A
  prototype with LOS and unanimated tokens is a playable game. The reverse is not.
- **CC-5 is the largest item in the repo**, not just in this game — it is the
  whole of `docs/23`. It should be scheduled by the platform, not by the game.
- CC-7 is deliberately last: LoRa at 22 dBm over ~2 km is a genuine differentiator
  and a genuine distraction. Do not let it delay the campaign.
