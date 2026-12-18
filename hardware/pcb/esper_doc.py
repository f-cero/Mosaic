"""Generate docs/28-console-pcb-baseline.md from esper_board.py."""
import os
import esper_board as B

HERE = os.path.dirname(os.path.abspath(__file__))
DOC = os.path.abspath(os.path.join(HERE, "..", "..", "docs", "28-console-pcb-baseline.md"))


def counts():
    cls = {}
    for p in B.PARTS:
        cls[p[4]] = cls.get(p[4], 0) + 1
    return cls


def rail_table():
    rows = [
        ("VBUS", "5 V USB", "charger input only", "J1 -> U8"),
        ("VSYS", "3.5-4.5 V", "amp, buck input, gauge", "BQ25895 PowerPath"),
        ("3V3", "3.3 V / 3 A", "both SoCs, logic, radio", "MP2145 buck"),
        ("AUD_3V3", "3.3 V filtered", "PCM5102A analog", "3V3 -> ferrite L3"),
        ("VLED", "~12 V", "panel backlight", "TPS61169 boost, PWM dim"),
    ]
    out = ["| rail | volts | loads | source |", "|---|---|---|---|"]
    for r in rows:
        out.append("| **%s** | %s | %s | %s |" % r)
    return "\n".join(out)


def i2c_table():
    rows = [("0x20", "MCP23017 #1", "U3", "dpad, ABXY, paddles, shoulders"),
            ("0x21", "MCP23017 #2", "U4", "encoder pushes, HOME, VOL, START/SELECT, standby"),
            ("0x68", "ICM-42688-P", "U5", "IMU, AD0 strapped low"),
            ("0x0B", "MAX17048", "U9", "gauge (fixed address)"),
            ("0x2E", "MCP40D18", "U14", "digipot L, address strap TBC"),
            ("0x2F", "MCP40D18", "U15", "digipot R, address strap TBC"),
            ("0x5D/0x14", "GT911", "CTP", "touch, address depends on the reset sequence"),
            ("0x60", "PCM5102A", "U6", "no I2C — listed to show it is absent")]
    out = ["| 7-bit | device | ref | what |", "|---|---|---|---|"]
    for r in rows:
        out.append("| `%s` | %s | %s | %s |" % r)
    return "\n".join(out)


def part_table():
    out = ["| ref | part | package | LCSC | class | side | what |", "|---|---|---|---|---|---|---|"]
    for p in B.PARTS:
        out.append("| %s | %s | %s | `%s` | %s | %s | %s |"
                   % (p[0], p[1], p[2], p[3], p[4], p[5], p[10]))
    return "\n".join(out)


def main():
    c = counts()
    extended = c.get("extended", 0) + c.get("tbd", 0)
    body = f"""# 28 — Console PCB baseline

**Status:** baseline template, generated 2026-12-17 by `hardware/pcb/esper_board.py`.
**Scope:** the motherboard. The top-panel daughter board (shoulders, START/SELECT)
and the cartridge are separate items with their own connectors and are not drawn here.
**Supersedes nothing.** It is the first PCB-level artifact; `docs/21` still owns geometry.

This file and everything in `hardware/pcb/out/` are generated. Edit the model, not
the output. A number that disagrees with `hardware/pcb/esper_board.py` is wrong.

---

## 1 · What this package is, and what it is not

It is the electrical and mechanical contract in a form a PCB engineer — or another
agent — can pick up and finish:

| File | What it carries |
|---|---|
| `out/netlist.net` | every part and every net, KiCad-importable, signal-level |
| `out/netlist.csv` | the same, with the intent note per net |
| `out/BOM.csv` | JLCPCB-format BOM, LCSC codes where verified, `tbd` where not |
| `out/CPL.csv` | pick-and-place, coordinates from the mechanical model |
| `out/outline.dxf` | board edge, mount holes, panel holes, antenna keep-out |
| `out/placement.dxf` | refdes at its placed position |
| `out/esper-baseline-schematic.pdf` | four A3 review sheets, net-label form |

**It is not gerbers.** There is no copper in this package, so there is nothing to
send a fab yet. A stackup of pads with no traces is not a board, and shipping it as
"manufacturing files" would be worse than shipping nothing. What is left is the one
step a generator cannot do honestly: routing. Everything routing needs is here —
netlist, placement, stackup, design rules, the keep-outs — so the layout is a
mechanical exercise rather than a design one. Section 7 lists it as the single
blocking item.

---

## 2 · Decisions taken, and the parts that carry them

{part_table()}

Class counts: {c.get('basic',0)} basic, {c.get('extended',0)} extended,
{c.get('consign',0)} consigned, {c.get('tbd',0)} with the code still to bind.
**Extended budget check:** {extended} parts are Extended or TBD against the ~12 cap in
`docs/24` §12.2. That is over, and it is the honest number — the audio island (§8)
alone adds three, and the four `tbd` connectors are Extended-class by nature. Trim
at capture, not by pretending the count is lower.

### 2.1 The panel — no, it is not the 2.4″ buydisplay

The settled panel is **2.8″, 320×240, 8-bit i80** (`docs/24` §6), and the mechanical
authority is the **buyer's CYD board as measured**, not any catalogue drawing
(`docs/22` D1). That is why the footprint in §2b is 85.91 × 50.00 mm with the glass
at 68.58 × 48.26 and four Ø2.2 holes at (±39.2, ±20.3) — those numbers came off a
photograph of a board in hand, to 0.14 mm.

A 2.4″ panel is 20 % smaller on the diagonal and would not fill a 58.6 × 44.2 window.
It is not what this design uses, and swapping to it would re-open the bezel, the
window and the mounting holes. If a 2.4″ variant is ever wanted it is a new panel
bracket, not a new connector.

**Touch is the live conflict.** `docs/24` §6 specifies bonded **capacitive** (GT911,
I²C + INT + RST). `docs/22` D6 says **resistive**, and calls it deliberate — "the
laziest possible keyboard, wanted for internationalisation". Both are in the repo,
both are dated, and they cannot both be true of one part.

This baseline implements the **capacitive** path (`J4`, GT911 address depends on the
reset sequence, RST shared with the panel reset). Reason: §6 is the later electrical
statement and it is the one the PPU's pin budget was written against. The resistive
path needs no pins on this board at all — the XPT2046 lives on the CYD module — so
choosing capacitive does not foreclose it; it only means the CYD module must be the
capacitive variant. **D6 needs an owner decision**, and it is cheap now and expensive
after the panel bracket is cut.

### 2.2 The chips

| role | part | why this one |
|---|---|---|
| console | `ESP32-S3-WROOM-1-N16R8` | the only part simultaneously dual-core, 8 MB octal PSRAM, radio-bearing and in stock. PCB antenna variant keeps the modular grant (`docs/24` §11.5) |
| PPU | `ESP32-P4NRW16X` v3.2 | 768 KB SRAM, i80, no radio. **Consigned**: 0 stock anywhere, 23-week lead, buy at freeze (`docs/24` §12.4) |
| radio | `E22-900M22S` | SX1262, 22 dBm, 868/915 MHz, castellated SMD, IPEX *and* on-PCB antenna pads — which is what `docs/22` H6 asks for ("either antenna route is a build choice") |
| expanders | 2 × `MCP23017-E/SS` | not a convenience: the R8 module's octal PSRAM eats GPIO33-37, and without the expanders the console is two pins over budget (`docs/24` §3.4) |
| IMU | `ICM-42688-P` | 0.0028 °/s/√Hz against a 0.01 requirement. The MPU6050 on the bench (0.05) could never meet it — this is the part that makes the deadband scheme work |
| audio | `PCM5102A` + `PAM8406` | one I²S endpoint, one volume law, jack and speakers off the same node (`docs/24` §8) |

### 2.3 Batteries: Schottky OR, not the P-FET

`docs/22` H2 says "P-FET the batteries". A single P-FET cannot OR two packs — it
either parallels them through one FET (no isolation, so a hot-swap inrush goes
straight into the charged pack) or needs two FETs plus a controller. This baseline
uses **two SS34 Schottkys** (`D2`, `D3`) into one node: correct OR-ing, hot-swap
tolerated, mismatched capacity tolerated, and about 0.3 V of drop that the 3.3 V buck
absorbs. An ideal-diode IC is the upgrade if that drop ever matters. **Deviation from
H2 is deliberate and recorded** — an owner call, not a silent rewrite.

### 2.4 One SPI bus, three consumers

The PPU link, the cartridge slot and the radio share SCK/MOSI/MISO and each has its
own chip select (`SPI_SCK`, `LINK_CS`, `CART_CS`, `LORA_NSS`). That is legal at
40 MHz with short stubs, and it is what saves the pin budget. It is also the one
place where a bad layout shows up as three intermittent bugs at once — route it as a
bus with a single trunk, and put the radio stub last.

The radio's control pins were the awkward ones: `BUSY` lands on **IO46**, which is
input-only on the S3 and therefore ideal; `DIO1` lands on **IO45**, the `VDD_SPI`
strap, with `R40` loading it low and the radio held in reset at boot so the strap
reads clean. `NRST` is an RC, not a GPIO. That is three pins saved and one strap
hazard documented rather than discovered.

---

## 3 · Power

{rail_table()}

The amplifier runs from **VSYS**, not from a 5 V rail: there is no 5 V rail on this
board, because PowerPath gives 3.5-4.5 V and the PAM8406 is happier there than on a
boost that would cost an inductor and 6 % efficiency. The 5 V USB input is charging
current, not a system rail.

Charger `BQ25895` (PowerPath, so the device runs while charging), gauge `MAX17048`
on the OR'd battery node. Both were already named in `docs/24` §9.3.

---

## 4 · I²C map

{i2c_table()}

Six devices on bus 0 is why the pull-ups are on this board (`R11`, `R12`) rather than
inherited from a breakout. The two digipots are the newest and least certain members:
their strap addresses must be confirmed against the chosen part before the netlist is
frozen — that is open item 4.

---

## 5 · Console pin map

Every console GPIO, assigned once, with the constraint that made it that pin.

| GPIO | net | why this pin |
|---|---|---|
| IO4, IO10, IO11, IO15 | `ENC1_A/B`, `ENC2_A/B` | PCNT-capable; RC filtered at ~1 ms |
| IO5, IO6, IO7, IO42 | SD | 1-bit SDMMC plus card detect |
| IO8, IO9 | `I2C_SDA/SCL` | bus 0 |
| IO12, IO13, IO14 | I²S | BCLK/WS/DIN into the DAC |
| IO16 | `MCP_INT` | expander wired-OR, wakes from sleep |
| IO17 | `IMU_INT1` | motion wake |
| IO18 | `TCH_INT` | touch wake |
| IO19, IO20 | USB D-/D+ | native USB, no bridge |
| IO38, IO39, IO40 | `SPI_SCK/MOSI/MISO` | bus trunk to PPU, cart, radio |
| IO41 | `CART_CS` | cartridge, silent when absent |
| IO47, IO48 | `LINK_CS`, `LINK_IRQ` | PPU link |
| IO42 | `SD_CD` | doubles as write interlock |
| IO1 | `LORA_NSS` | radio CS |
| IO46 | `LORA_BUSY` | input-only pin, perfect for a busy line |
| IO45 | `LORA_DIO1` | `VDD_SPI` strap, loaded by R40, safe only because NRST holds the radio high-Z at boot |
| IO2 | `CART_INT` | cart interrupt |
| IO0, IO43, IO44, EN | `BOOT_N`, UART0, reset | recovery header J10 |

Deliberately unused: IO3, IO21, IO26-IO37, IO44/45 pair partial. Those are the pins
`docs/24` §3.4 told us to keep clear (strapping, octal PSRAM, UART0) plus one spare
each side for the inevitable respin.

---

## 6 · Mechanical

| Item | Value | Source |
|---|---|---|
| motherboard | 208.69 × 56.09, R28.045 stadium | `docs/21` §5 |
| thickness | 1.0 mm | `docs/24` §10.4 |
| panel footprint | 85.91 × 50.00, glass 68.58 × 48.26 | `docs/21` §2b |
| panel holes | 4 × Ø2.2 at (±39.2, ±20.3) | `docs/22` D2, 2 mm seat clearance |
| mount holes | 4 × Ø2.4 at (±98.0, ±20.0) | **assumption** — no rule covers these |
| antenna keep-out | 60 × 6 at top edge, centred | `docs/24` §11.6 |
| knobs | Ø19 at (±93.85, 0) | `docs/21` §2b, this is what sets the width |

`docs/24` §10 still says the face is 168 × 61. That is stale: `docs/21`/`docs/22`
widened it to 213.6 for a Ø19 knob that is bought and fixed (`docs/22` F1/F4), which
puts the motherboard at 208.69. **The 208.69 number is the live one**; the 168 figure
is left in §10 for the next revision to correct rather than silently edited here.

---

## 7 · Open items, in the order they block

1. **Routing.** The blocking item. 4-layer, 1.0 mm, JLC04161H-7628 stackup: L1 signal
   / L2 GND plane / L3 power / L4 signal. 0.15 mm trace, 0.15 mm space, 0.3 mm via,
   0.5 mm drill. Everything above is an input to it.
2. **Pad binding.** The netlist names signals, not datasheet pad indices. Bind the
   P4 QFN-104, the S3 module, the PAM8406 and the E22 against their datasheets at
   capture — the E22 in particular has two pinouts across revisions.
3. **The panel variant** (`docs/22` D6 resistive vs `docs/24` §6 capacitive). Cheap
   now, expensive after the bracket is cut.
4. **Digipot selection and strap addresses** — two devices, both `tbd`, both on a bus
   that already has six members.
5. **BOM codes marked `tbd`** — 12 of them. Most are connectors, where the mechanical
   drawing decides the part; bind them when the bracket is final.
6. **4 Ω or 8 Ω speakers** (carried from `docs/hardware/consolidation-2026-12-17.md`
   D1). The output filter is sized by this and the bench rig still runs 8 Ω.
7. **Gain staging** — `R27`-`R30` are a first-pass divider (22k/1.5k ≈ 14:1). The
   spec demands the number be computed from the PAM8406's sensitivity at 3.7 V, not
   eyeballed. Recompute before the board is ordered; the digipot trims the residual.

---

## 8 · How a developer uses this

```sh
cd hardware/pcb
python3 esper_board.py     # netlist, BOM, CPL, DXF
python3 esper_sch.py       # the four A3 review sheets
python3 esper_doc.py       # this file
```

Import `out/netlist.net` into KiCad, place from `out/CPL.csv`, route against the
stackup above, then export gerbers and drill and run DRC. Change the model, never the
output — the generated files are the stale copy by definition.
"""
    os.makedirs(os.path.dirname(DOC), exist_ok=True)
    open(DOC, "w").write(body)
    print("wrote", DOC, len(body), "bytes")


if __name__ == "__main__":
    main()
