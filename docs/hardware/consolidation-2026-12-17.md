# Consolidation record — 2026-12-17

Seven bench documents were consolidated into the repository in this pass. This file
records where each landed, what text was rewritten rather than copied, and the
discrepancies that survived consolidation and must be settled on hardware.

## 1 · What landed where

| Incoming document | Landed as | Treatment |
|---|---|---|
| `esper-hardware-spec.md` (Graphics System Specification, rev 4.0-rc1) | `docs/24-esper-hardware-spec.md` (now **rev 4.1**) | §8 replaced with the audio hop; header, status, and §9.1 load table updated |
| `esper-audio-handoff.md` | `docs/hardware/audio-handoff-2026-12-17.md` | kept verbatim as the decision record behind §8 |
| `esper-wiring-one-sheet.md` (rev 2) | `docs/27-breadboard-build.md` | content verbatim; title renumbered, scope header added (bench rig, not the PCB) |
| `esper-breadboard-schematic.pdf` (3 sheets) | `docs/hardware/esper-breadboard-schematic.pdf` | binary, unchanged |
| `esper-schematic-checks.txt` (20 assertions, 0 failures) | `docs/hardware/esper-breadboard-schematic-checks.txt` | unchanged; gates regeneration of the PDF |
| `cyd-display-profiles.md` | `docs/25-cyd-display-profiles.md` | status line extended with its relationship to the bench rig |
| `shoulder-pcb-spec.md` | `docs/26-shoulder-pcb.md` | purpose unchanged; links to `docs/21` §3 and `docs/22` §C, confidence caveat promoted to the header |

Cross-references were added so none of these are orphaned: `README.md` (docs table),
`AGENTS.md` (where-things-are table), `docs/06-porting-esp32.md` §5,
`docs/16-flash-tool.md` (panel probe), `docs/21-pcb-architecture.md` §3,
`docs/22-device-rules.md` §E, and `docs/hardware/README.md` (folder index).

## 2 · The one normative rewrite

Only `docs/24` §8 was rewritten rather than copied. Rev 4.0-rc1 specified
2 × MAX98357A driving 4 Ω speakers with no headphone path. The handoff replaces that
with PCM5102A → digipot → PAM8406, one I²S endpoint, jack and speakers off the same
output. §8 now states the four load-bearing requirements (divider sizing, mute by
clock-gating, idle current in the load table, single analog island), the
non-changes (audio still on the S3, AUDIO node still `I2S / PWM`) and the open
questions. The superseded MAX98357A text remains readable in the handoff document —
nothing was deleted from the record.

## 3 · Discrepancies that consolidation did not resolve

These are contradictions between sources, not typos. Each is recorded here instead of
being silently "fixed", because the drawing is the thing that gets wired.

| # | Conflict | Where | Call |
|---|---|---|---|
| D1 | Speaker impedance: **4 Ω** in spec §8 and the handoff; **8 Ω 1 W** in the bench one-sheet | `docs/24` §8, `docs/27` §7 | open — output filter sized at schematic freeze |
| D2 | MCP23017 #2 strapping for 0x21: one-sheet says **A0→3V3**, sheet-3 annotation says **A0=A1=A2→GND** | `docs/27` §4 vs the PDF sheet 3 note | one-sheet table wins (0x21 requires A0 high); drawing note is wrong |
| D3 | GY-521 AD0: one-sheet says **AD0→GND (or float)**, sheet-3 note says **AD0→3V3** | `docs/27` §4 vs PDF sheet 3 | A0→3V3 gives 0x69, not 0x68 — GND wins; verify on bring-up |
| D4 | Encoder push routing: **MCP#2 GPB0/GPB1** vs sheet-3's branch from **MCP#1 GPA1 (DOWN)** labelled `E1 PUSH` | `docs/27` §5 vs PDF sheet 3 | GPB0/GPB1 wins; the GPA1 branch is a drawing artifact |
| D5 | P4-Pico UART pins: `boards/reference.json` says **tx 22 / rx 35**; one-sheet resolved **P4 GPIO54 RX / GPIO46 TX** because the header has no 34/35 | `boards/reference.json` vs `docs/27` §3 | `reference.json` is stale relative to the bench doc — update before it is used as a board definition |
| D6 | Panel path: `docs/25` describes **CYD-class** panels (ESP32 as the PPU node); the bench rig drives an **ILI9341 i80 shield from a P4-Pico** | `docs/25` vs `docs/27` §2 | two different paths, both real; `docs/25` is not the bench's driver |

D2-D4 are all on the same sheet, which is why the checks file only tests placement
(it cannot catch a wrong strapping note). D5 is the only one that can break a build
silently — `reference.json` would flash the wrong pins.
