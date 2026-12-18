# ESPER hardware set — what is in this folder

Artifacts that belong to the physical device rather than to the engine. Normative
text lives in `docs/`; this folder holds the drawings and the source documents
they were consolidated from.

| File | What it is | Normative text |
|---|---|---|
| `esper-breadboard-schematic.pdf` | 3 sheets, A3 landscape: (1) power distribution, (2) P4-Pico ↔ ILI9341 i80 pin-to-pin, (3) S3 console + MCP23017 ×2 + encoders + IMU | `docs/27-breadboard-build.md` |
| `esper-breadboard-schematic-checks.txt` | the 20 geometric assertions the drawing generator must pass before a sheet is published — 0 failures on the current set | gates regeneration of the PDF above |
| `audio-handoff-2026-12-17.md` | the audio subsystem proposal that replaced §8's 2 × MAX98357A with PCM5102A + PAM8406, with its sourcing, gain-staging and layout requirements | `docs/24-esper-hardware-spec.md` §8 |

## Regenerating the drawing

The sheets are machine-generated: boxes, lanes and the routing are placed from a
layout table, then the assertions in `esper-breadboard-schematic-checks.txt` are
re-run against the placed geometry. A sheet that fails a check is not published —
the checks exist because the failure mode of a hand-nudged diagram is two boxes
overlapping in a way nobody notices until a wire is cut.

## Reading order for the physical device

1. `docs/24-esper-hardware-spec.md` — the device specification (chip topology,
   renderer, display, input, audio, power, mechanical, certification).
2. `docs/22-device-rules.md` — the owner's binding rules; wins over anything else.
3. `docs/21-pcb-architecture.md` — PCB stack, cartridge, board outlines.
4. `docs/26-shoulder-pcb.md` — the donor shoulder satellites, measured.
5. `docs/27-breadboard-build.md` — the bench rig that proves the topology before
   the board exists.
