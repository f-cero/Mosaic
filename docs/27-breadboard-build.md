# 27 · ESPER breadboard — one-sheet wiring (rev 2 — 2026-12-17)

Bench build for the device specified in `docs/24-esper-hardware-spec.md`. The drawing
set is `docs/hardware/esper-breadboard-schematic.pdf` (3 sheets: power, panel bus,
console + expanders + encoders + IMU), and
`docs/hardware/esper-breadboard-schematic-checks.txt` records the 20/20 geometric
assertions that gate its regeneration.

This sheet is the bench rig, not the PCB: it proves the S3-console / P4-PPU / panel
topology with modules on a breadboard before anything is laid out. Where this sheet
and `docs/22-device-rules.md` disagree about the physical device, the rules win —
this sheet only has to be wired.

**The build is exactly these modules — nothing else exists on this board:**

| Role | Module |
|---|---|
| Power | NULLLAB LiPo module (USB-C in, 5V/3V3/GND out) |
| CPU | ESP32-S3-**DevKitC-1 N16R8** (the production §3.2 chip) |
| PPU | Waveshare **ESP32-P4-Pico** |
| Panel | DIYmall 2.8″ **ILI9341** i80-8 shield |
| Input I/O | 2 × **MCP23017** (buttons / encoder pushes) |
| IMU | **GY-521** MPU6050 @ 0x68 (bench; ~0.05 °/s/√Hz deadband vs §7 0.01 target) |
| Encoders | 2 × **EC11** (A / C / B + S1 / S2 push) |
| Buttons | 12 × 6×6 tact |
| Audio | **PCM5102A** I2S DAC → **PAM8406** 5W+5W amp → 2 × 8 Ω 1 W speakers (JST) |
| Expansion | **Cartridge-slot stand-in** header on the SPI bus |

Keep-clear on DevKitC: GPIO 0/3/45/46 (strapping) · 33–37 (octal PSRAM) · 19/20 (USB D±) · 43/44 (UART0).
Keep-clear on P4-Pico: GPIO 9–13, 24/25 (USB D±), 7/8. TF slot + touch: unwired.

---

## 1. Power (NULLLAB)

| NULLLAB pin | Feeds |
|---|---|
| 5V | DevKitC `5V0` · P4 `VSYS` · PAM8406 `VCC` · PCM5102A `VIN` *(or power DevKitC from its own USB-C while flashing — never both)* |
| 3V3 | MCP23017 #1/#2 `VCC` · GY-521 `VCC` · EC11 pull-up rail · I²C pull-up rail |
| GND | Every board, module, encoder C pins, tact grounds, amp/DAC grounds — one star point at the breadboard GND rail. DevKitC GND mandatory even when USB-powered |
| VBAT | n.c. |

⚠ IP5306-class auto-shutoff below ~45–60 mA — keep USB passthrough connected during flashing/idle.

## 2. Panel bus — P4-Pico ↔ ILI9341 shield (16 straight jumpers, ≤15 cm, GND dupont in the bundle)

| Shield pin | P4 GPIO | | Shield pin | P4 GPIO |
|---|---|---|---|---|
| LCD_D0 | 20 | | LCD_RS | 17 |
| LCD_D1 | 21 | | LCD_CS | 18 |
| LCD_D2 | 22 | | LCD_RST | 2 |
| LCD_D3 | 23 | | LCD_BL | 14 (PWM) |
| LCD_D4 | 26 | | VCC | P4 `3V3` pin |
| LCD_D5 | 27 | | GND | P4 `GND` |
| LCD_D6 | 32 | | LCD_RD | **16 — keep wired** |
| LCD_D7 | 33 | | LCD_WR | 15 |

Start WR at 20 MHz, grade to 40.

## 3. CPU ↔ PPU link (UART — register stream only, pixels never cross)

| DevKitC | P4-Pico | Note |
|---|---|---|
| GPIO17 (silkscreen U1TXD) | **GPIO54** (UART RX) | matrix-routed UART1 |
| GPIO18 (silkscreen U1RXD) | **GPIO46** (UART TX) | matrix-routed UART1 |
| GND | GND | |

RESOLVED: the P4-Pico header has **no GPIO34/35** — 54/46 are the confirmed free pins. Start 921.6 kbaud → 3 Mbaud.

## 4. I²C bus 0 — DevKitC GPIO8 (SDA) / GPIO9 (SCL) + 3V3 + GND

| Device | Addr | Strapping |
|---|---|---|
| MCP23017 #1 — buttons | 0x20 | A0=A1=A2→GND |
| MCP23017 #2 — encoder pushes | 0x21 | A0→3V3, A1=A2→GND |
| GY-521 (MPU6050) | 0x68 | AD0→GND (or float — both give 0x68) |

Interrupts: MCP #1 INTA→GPIO10 · MCP #2 INTA→GPIO11 · GY-521 INT→GPIO15 (new — was unwired). MCP INTB both n.c.
Pull-ups: 2 × **4.7 kΩ** SDA/SCL→3V3 only if the breakouts lack onboard ones. MCP `RESET`→3V3 via **10 kΩ** if the breakout lacks it.

## 5. Encoders (2 × EC11) — A/B on PCNT, RC on every phase

| EC11 pin | Goes to |
|---|---|
| ENC0 A / B | DevKitC GPIO4 / GPIO5 |
| ENC1 A / B | DevKitC GPIO6 / GPIO7 |
| C (both) | GND |
| ENC0 S1 / ENC1 S1 | MCP23017 #2 GPB0 / GPB1 (GPPU=1, SW debounce) |
| ENC0 S2 / ENC1 S2 | GND (second switch contact) |

**RC on every phase (R1–R4 = 10 kΩ→3V3, C1–C4 = 100 nF→GND):** ~1 ms; drop to 10 nF if fast spins mush out. The RC also protects the PCNT inputs.

## 6. Buttons (12 × 6×6 tact; one leg → expander pin, other → GND; no external parts)

| MCP23017 #1 pin | Button | | MCP23017 #1 pin | Button |
|---|---|---|---|---|
| GPA0–GPA3 | UP, DOWN, LEFT, RIGHT | | GPB2, GPB3 | L, R (shoulders) |
| GPA4, GPA5 | A, B | | GPB4, GPB5 | START, SELECT |
| GPB0, GPB1 | X, Y | | MCP #2 GPA0–1 | spare |

Internal pull-ups (`GPPU=1`) + 5–20 ms software debounce.

## 7. Audio chain (full — wire at the audio stage; pins reserved)

| From | To | Note |
|---|---|---|
| DevKitC GPIO12 | PCM5102A `BCK` | I²S bit clock |
| DevKitC GPIO13 | PCM5102A `LRCK` | word select |
| DevKitC GPIO14 | PCM5102A `DIN` | data |
| DevKitC GND | PCM5102A `SCK` | internal PLL |
| PCM5102A `VIN` | 5V | + C6 100 nF |
| PCM5102A `LROUT` / `ROUT` | PAM8406 `LIN` / `RIN` | line level |
| PCM5102A `AGND` ×2 | GND | common with amp |
| PAM8406 `VCC` | 5V | + C7 100 nF |
| PAM8406 `LOUT+ / LOUT−` | Speaker L | 8 Ω 1 W |
| PAM8406 `ROUT+ / ROUT−` | Speaker R | 8 Ω 1 W |

Jumpers: **FLT=LOW, DEMP=LOW, FMT=LOW, XSMT=HIGH** (XSMT=H or it stays muted). **BTL: LOUT−/ROUT− never touch GND.**

## 8. Cartridge-slot stand-in (2×4 header on the SPI bus)

| Stand-in pin | DevKitC |
|---|---|
| SCK | GPIO38 |
| MOSI | GPIO39 |
| MISO | GPIO40 |
| CS | GPIO41 |
| INT | GPIO21 |
| 3V3 / GND | 3V3 / GND |

## 9. Every passive, by placement

| Refs | Value | Where |
|---|---|---|
| R1–R4 | 10 kΩ | Encoder phase pull-ups (E0A/E0B/E1A/E1B → 3V3) |
| R9–R10 | 10 kΩ | MCP23017 #1/#2 RESET→3V3 (skip if onboard) |
| R11–R12 | 4.7 kΩ | I²C SDA/SCL→3V3 (only if breakouts lack pull-ups) |
| R13–R26 *(optional)* | 33 Ω | Series in D0–D7 + WR — kills ringing; socket them |
| C1–C4 | 100 nF | Encoder phase nets → GND |
| C5–C10 | 100 nF | VCC decoupling: ILI9341 shield, PCM5102A, PAM8406, MCP #1, #2, GY-521 |
| C11–C12 | 470 µF electrolytic | Bulk at the 5V and 3V3 rails (1000 µF on 5V even better) |

## 10. Bring-up order

1. ☐ Unpowered continuity: 16 panel jumpers, UART cross, GND star.
2. ☐ Rails alone: 5V ±0.25 / 3V3 ±0.1; check NULLLAB auto-shutoff.
3. ☐ P4 + panel: init → band fills → clock sweep (WR 20 MHz → 40).
4. ☐ UART link loopback → register stream, one present token/frame.
5. ☐ I²C scan: expect **0x20, 0x21, 0x68** — nothing else.
6. ☐ Buttons + encoders + IMU: debounce logged, PCNT edges at 1–2 rev/s, gyro idle drift logged.
7. ☐ Cart stand-in: SPI loopback through the header.
8. ☐ Audio stage: XSMT first, then 1 kHz tone, then speakers both channels.
