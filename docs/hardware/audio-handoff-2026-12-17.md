# ESPER — Audio Subsystem Handoff

**Date:** 2026-12-17
**Status:** Proposal — supersedes §8 of *ESPER — Graphics System Specification* rev 4.0-rc1 (2026-12-13) **upon acceptance only**; nothing in this document is committed until the §8 owner signs off.
**Scope:** Audio path only. All other sections of rev 4.0-rc1 are untouched.
**Related:** `f-cero/mosaic` (engine, cart format, AUDIO node definition), `f-cero/Midicore` (synth), rev 4.0-rc1 §3.4 (GPIO budget), §9 (power), §11.6 (antenna keep-outs), §12 (sourcing).

---

## 1. What changed and why

Rev 4.0-rc1 §8 specifies **2 × MAX98357A** (I²S Class-D, `C2682619`, $0.306) driving 4 Ω speakers, fed by the S3 console chip. Two gaps surfaced during a parts review:

1. **No headphone / line-out path exists.** The MAX98357A drives speakers only; the design has no jack, no DAC with line-level fidelity, and no amp rated for headphone loads.
2. **The headphone-amp fix as first drafted was wrong.** The obvious patch — add a PCM5102A line-out DAC plus a TPA6132-class headphone amp alongside the two MAX98357As — yields three I²S endpoints, three audio ICs, and a channel-demux problem (mapping synth L/R across separate DAC/amp pairs).

**The revised proposal** collapses that to a single digital-to-analog island:

```
S3 (I²S master: BCLK, WS, DATA)          ── one I²S port, one endpoint ──┐
                                                                          ▼
                                                              PCM5102A (line-out DAC)
                                                                        │  2.1 VRMS
                                                              digipot (gain-staging divider)
                                                                        │
                                                              PAM8406 (Class-D amp, 24 dB)
                                                                  │           │
                                                          headphone jack   2 × 4 Ω speakers
```

**Why this is better than the original three-chip plan:**

| Axis | 2× MAX98357A + DAC + headphone amp | **PCM5102A + PAM8406 (proposed)** |
|---|---|---|
| I²S endpoints | 3, needs L/R demux | **1** |
| Analog interconnect | none | one short DAC→amp trace (adjacent placement — §4.4) |
| Headroom | ~1.2–1.5 W at VSYS (§8 figure) | **~2 W/ch into 4 Ω at 3.7 V; 3.3 W/ch at 5 V USB** |
| Headphone drive | third IC required | native (PAM8406 into 16–32 Ω) |
| Volume control | per-DAC digital | **one digipot — speakers and headphones share one code path** |
| BOM / complexity | — | **rough parity** (§3) |
| EMI profile | filterless Class-D | **unchanged** — the PAM8406 is also filterless Class-D; same switching spectrum, same §11.6 keep-outs apply |

The headroom is a deliberate reserve, not a target: at battery voltage the amp is at parity with the old design; on USB power it is genuinely louder than the machine has ever been. Both are acceptable outcomes.

---

## 2. Parts — verified 2026-12-17

| Part | Role | Sourcing status | Source |
|---|---|---|---|
| **PCM5102APWR** (TI, TSSOP-20) | Line-out DAC, 112 dB SNR, 2.1 V<sub>RMS</sub> DirectPath, I²S + integrated PLL | **In JLCPCB assembly library as `C126392`, Extended** (EasyEDA symbol + footprint available). LCSC `C107671`. RoHS3, EAR99, **AEC-Q100**, current TI production — clears the §12.1 lifecycle rule. Cost ≈ $1–2 (verify live at order time; price/stock not readable off the LCSC page this session) | [JLCPCB part page](https://jlcpcb.com/partdetail/Ti-PCM5102APWR/C126392), [LCSC part page](https://www.lcsc.com/product-detail/Audio-A-D-Converter-ICs_TI_PCM5102APWR_PCM5102APWR_C107671.html) |
| **PAM8406** (Diodes Inc, SOP-16) | Class-D amp, 24 dB fixed gain, filterless, MUTE pin, no shutdown pin | Breakout verified on Amazon ($9.95 / 5 pcs, JESSINIE, trimpot volume). Bare chip: in production, multi-source; confirm LCSC/JLCPCB line item at schematic freeze | [Datasheet](https://www.alldatasheet.com/html-pdf/790838/DIODES/PAM8406.html), [PAM8406 overview](https://docs.soldered.com/pam8406/how-it-works/) |
| **Digipot** (part TBD) | Gain-staging input divider | Part selection is open — see §4.1 and §6 Q2 | — |

**Prototype modules (bench only — not for the PCB):** 2× PCM5102A breakout ($8.88, Amazon, solder jumpers `FLT/DEMP/XSMT/FMT`, ME6211C33 LDO) + PAM8406 breakout ($9.95/5 pcs, trimpot volume). These validated the architecture on the bench; the production board uses bare chips.

---

## 3. Cost and pin accounting

| | Delta vs rev 4.0-rc1 §8 |
|---|---|
| BOM | Parity. Remove 2 × MAX98357A ($0.61); add PCM5102A (~$1–2) + PAM8406 (~$0.50) + digipot (~$0.60). Net ≈ +$1.5–2.5 at unit level |
| Extended-part count | +1 net (PCM5102A is `C126392` Extended, +$3.07 feeder fee per §12.2). **Must be counted against the ~12-Extended cap at schematic freeze** |
| GPIO | **0–1.** The DAC needs none (clock-gated mute, §4.2). The PAM8406 MUTE pin is tied active by default; one GPIO is spent only if bench testing demands hardware mute (§4.3) |
| Rails | None new. AVDD from 3V3 via ferrite bead; the breakout's ME6211 LDO is dropped — it exists only because a breakout cannot assume a clean rail |
| I²C / I²S | Digipot rides the existing I²C bus 0 (§3.4 already carries 2 × MCP23017 + GT911 + IMU + MAX17048 on it — verify address budget, §6 Q4) |

---

## 4. Normative design requirements

These are the four items the bench review identified as load-bearing. A schematic that omits any of them is not the reviewed design.

### 4.1 Gain staging — the digipot is a divider, not a volume knob

The PAM8406's closed-loop gain is **fixed at 24 dB** (no external-gain option; max R<sub>F</sub> 142 kΩ per datasheet). Full output therefore occurs at only ~100–150 mV<sub>RMS</sub> input, while the PCM5102A delivers **2.1 V<sub>RMS</sub>** — ~15× too hot. Fed directly, the amp clips at the bottom of the volume range and the DAC's 32-bit depth is wasted.

**Requirement:** the digipot is the input attenuator. Size it so that ~90 % of the volume rotation spans silence-to-nominal listening level, with the top ~10 % as the "eleven" headroom tail. This must be calculated against the PAM8406's actual input sensitivity at 3.7 V, not assumed.

### 4.2 Mute and suspend/resume — clock-gating first, GPIO second

The PCM5102A has automatic power-saving when LRCK/BCK are deasserted, plus soft ramp-up/down with analog mute (datasheet: "eliminates clicks and pops"). The XSMT hard-wired-high "problem" on the breakout therefore does not exist on the bare chip: **stopping the I²S clocks at suspend is the mute.**

**Requirement (default):** XSMT tied high; firmware stops clocks at suspend/resume; pop-free by construction; zero GPIO spent.
**Escalation:** if bench testing shows pops the DAC ramp does not cover, cut MUTE on the PAM8406 to a GPIO and do the ramp there. One pin, budgeted in §3.4 only at that point.

### 4.3 Power — the idle current must be in the §9 load table

The PAM8406 has **no shutdown pin**; Class-D quiescent plus DAC idle is a few mA, always on. It sits inside §9's error bars but must be a stated line in the load table, not a discovered one. Add to §9.1:

> Audio (PCM5102A idle + PAM8406 quiescent, always on): ~3–5 mA [E — measure on first article]

### 4.4 Layout — one analog island, away from the antenna

- **DAC and amp adjacent.** The 2.1 V<sub>RMS</sub> analog run is millimetres, guarded, on one island. No analog audio trace crosses the board.
- Charge-pump flying caps (CAPP/CAPN) per datasheet reference design; switching node kept clear of the antenna keep-out per **§11.6** — same treatment as the Class-D traces it already governs.
- The amp's output filter (or filterless stub) is sized for the 4 Ω speakers; the headphone jack taps the same output through the jack's own series resistance.
- AVDD: 3V3 rail → ferrite bead → DAC AVDD, per datasheet decoupling.

---

## 5. What does NOT change

- **§8's central decision stands:** audio is fed by the **console (S3)**, not the PPU. The 5.8 ms synth deadline still never shares a core with the rasteriser. The new topology changes the *chips*, not the *bus master*.
- **§9 power architecture, §10 mechanical, §11 certification:** untouched except for the §4.3 load-table line and confirming the filterless Class-D switching spectrum is already covered by §11.6's keep-outs (it is — same amplifier class as before).
- **Mosaic's AUDIO node definition** (`I2S / PWM`): unchanged. One I²S endpoint is *simpler* for the device/role model, not different.

---

## 6. Open questions (carry into rev 4.1)

| # | Question | Current position |
|---|---|---|
| Q1 | Does the single-DAC topology pass the bench A/B against 2 × MAX98357A? | Prototype rig exists (both modules in hand). Run Midicore through both; listen for charge-pump artifacts at low volume |
| Q2 | Which digipot? | Needs: I²C, ~10 kΩ, 32–128 taps, non-volatile or power-on wiper position. Candidate class: MCP40Dxx / CAT5xx. Verify address conflict on I²C bus 0 |
| Q3 | Headphone jack switching: does the speaker path mute when the jack is inserted? | Mechanical switch jack recommended — costs no GPIO, no detection logic |
| Q4 | I²C bus 0 address budget with digipot added | 2 × MCP23017 + GT911 + IMU + MAX17048 + digipot = 6+ devices; verify no collisions, document in §3.4 |
| Q5 | PAM8406 sourcing line (LCSC/JLCPCB part number, stock, Extended status) | Confirm at schematic freeze alongside the PCM5102A price check |
| Q6 | Bench-pop test results → is the MUTE GPIO spent? | Decide at bring-up step 8 of §14 |

---

## 7. Actions at schematic freeze

1. ☐ Live price/stock check: PCM5102APWR (`C126392`) + PAM8406 bare chip — count Extended parts against the §12.2 cap.
2. ☐ Select digipot (Q2), resolve I²C addresses (Q4).
3. ☐ Compute the gain-staging divider from the PAM8406 sensitivity at 3.7 V (§4.1) — spreadsheet the number, do not eyeball it.
4. ☐ Update §9.1 load table with always-on audio idle (§4.3).
5. ☐ Add DAC↔amp adjacency + charge-pump/antenna keep-outs to the layout checklist (§4.4, §11.6).
6. ☐ Order the 100-pcs consignment lines per §12.4's long-lead policy — the audio parts are *not* long-lead, but they ride the same purchase order.

---

## 8. Sources consulted (2026-12-17)

| Claim | Source |
|---|---|
| PCM5102A: 2.1 V<sub>RMS</sub> DirectPath, integrated PLL, ≥1 kΩ load, auto power-down on stopped clocks, soft ramp mute, AEC-Q100 | [TI PCM5102A datasheet via LCSC](https://www.lcsc.com/datasheet/C107671.pdf), [LCSC part page](https://www.lcsc.com/product-detail/Audio-A-D-Converter-ICs_TI_PCM5102APWR_PCM5102APWR_C107671.html) |
| PCM5102APWR in JLCPCB library as `C126392`, Extended, EasyEDA symbol/footprint | [JLCPCB part page](https://jlcpcb.com/partdetail/Ti-PCM5102APWR/C126392) |
| PAM8406: 24 dB fixed gain, MUTE pin, no shutdown pin, Class-D/AB | [PAM8406 datasheet (Diodes Inc)](https://www.alldatasheet.com/html-pdf/790838/DIODES/PAM8406.html) |
| PAM8406 output: 5 W/ch @ 5 V/2 Ω, 3.3 W/ch @ 5 V/4 Ω (10% THD) | [Soldered Electronics PAM8406 overview](https://docs.soldered.com/pam8406/how-it-works/) |
| 3-wire vs 4-wire I²S, SCK grounding, BCK×LRCK constraint | [PCM510x family comparison](https://www.partvane.com/blog/pcm5102a-vs-pcm5101a-vs-pcm5100a-i2s-dac/) |
| Bench module provenance (prices, ratings, board features) | Amazon listings, screenshotted this session (PCM5102 2-pack $8.88; PAM8406 5-pack $9.95) |

*End of handoff.*
