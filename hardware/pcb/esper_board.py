"""
ESPER console — electrical baseline model (single source of truth).

Generated from these tables:
  out/netlist.csv, out/netlist.net     connectivity, signal-level
  out/BOM.csv, out/CPL.csv             assembly
  out/outline.dxf, out/placement.dxf   mechanical hand-off
  out/esper-baseline-schematic.pdf     review sheets (esper_sch.py)
  docs/28-console-pcb-baseline.md      the readable half (esper_doc.py)

This is a baseline *template*: connectivity is signal-level (pins are named as on
the part, not by datasheet ball index), placement is locked to the mechanical
model, every sourcing decision is explicit. Pad-number binding and copper routing
are the capture step — see docs/28 section 7.

Authority: docs/22 (owner rules, binding) > docs/21 (geometry, generated) >
docs/24 (electrical intent) > docs/27 (bench mapping this promotes).

Run: python3 esper_board.py
"""

from collections import OrderedDict
import csv
import os

# ---------------------------------------------------------------------------
# Mechanical frame. Face is 213.6 x 61 (pcb_arch.py W,H); the motherboard inside
# it is 208.69 x 56.09 stadium, R 28.045 (docs/21 section 5).
# Origin = board centre, X right, Y toward the top edge.
# ---------------------------------------------------------------------------
BOARD_W = 208.69
BOARD_H = 56.09
END_R = 28.045
THICKNESS = 1.0

PANEL_W = 85.91
PANEL_H = 50.00
PANEL_HOLES = [(-39.2, 20.3), (39.2, 20.3), (-39.2, -20.3), (39.2, -20.3)]
PANEL_HOLE_D = 2.2

MOUNT_HOLES = [(-98.0, 20.0), (98.0, 20.0), (-98.0, -20.0), (98.0, -20.0)]
MOUNT_HOLE_D = 2.4

ANTENNA_KEEPOUT = (-30.0, 22.0, 60.0, 6.0)

# ---------------------------------------------------------------------------
# Parts: ref, value, footprint, lcsc, class, side, x, y, rot, height, note
# class: basic | extended | consign | tbd   (tbd = bind the code at capture)
# ---------------------------------------------------------------------------
PARTS = [
    ("U1", "ESP32-S3-WROOM-1-N16R8", "SMD-40_25.5x18.0mm", "C2913202", "basic", "top",
     -30.0, 2.0, 0, 3.1, "console SoC; PCB-antenna variant, modular grant retained (24/11.5)"),
    ("U2", "ESP32-P4NRW16X", "QFN-104_10x10_P0.5", "C9900269849", "consign", "top",
     -4.0, 0.0, 0, 0.9, "PPU; 0 stock, consign at freeze, 23-week lead (24/12.4)"),
    ("U3", "MCP23017-E/SS", "SSOP-28_5.3x10.2_P0.65", "C47023", "extended", "top",
     -62.0, 16.0, 0, 2.0, "expander 0x20: dpad, ABXY, paddles, shoulders"),
    ("U4", "MCP23017-E/SS", "SSOP-28_5.3x10.2_P0.65", "C47023", "extended", "top",
     -62.0, -16.0, 0, 2.0, "expander 0x21: pushes, HOME, VOL, START/SELECT, standby"),
    ("U5", "ICM-42688-P", "LGA-14_2.5x3.0_P0.5", "C1850418", "extended", "top",
     -82.0, -20.0, 0, 1.0, "0.0028 deg/s/rtHz, clears the 0.01 requirement (24 section 7)"),
    ("J3", "FPC-16P-0.5mm", "FPC-16P_0.5mm_H1.2", "tbd", "extended", "top",
     -4.0, -25.0, 0, 1.2, "panel tail: i80 8-bit + RS/CS/RST/RD/WR/BL"),
    ("J4", "FPC-6P-0.5mm", "FPC-6P_0.5mm_H1.2", "tbd", "extended", "top",
     6.0, -25.0, 0, 1.2, "CTP tail: I2C + INT, RST tied to the panel reset"),
    ("U6", "PCM5102APWR", "TSSOP-20_4.4x6.5_P0.65", "C126392", "extended", "bottom",
     26.0, -8.0, 0, 1.2, "line-out DAC; Extended, +$3.07 feeder"),
    ("U14", "MCP40D18T-103E/LT", "SOT-23-6", "tbd", "extended", "bottom",
     36.0, -12.0, 0, 1.1, "digipot L: input attenuator, not a volume knob (24/8.1)"),
    ("U15", "MCP40D18T-103E/LT", "SOT-23-6", "tbd", "extended", "bottom",
     36.0, -2.0, 0, 1.1, "digipot R"),
    ("U7", "PAM8406", "SOP-16_3.9x9.9_P1.27", "tbd", "extended", "bottom",
     48.0, -7.0, 0, 1.75, "Class-D, 24 dB fixed, no shutdown pin, BTL out"),
    ("J7", "SPK-L", "JST-SH-2P_1.25mm", "tbd", "basic", "bottom", 58.0, 16.0, 0, 3.0, "8R 1W"),
    ("J8", "SPK-R", "JST-SH-2P_1.25mm", "tbd", "basic", "bottom", 58.0, -16.0, 0, 3.0, "8R 1W"),
    ("J9", "JACK-3.5-5P", "Jack_3.5mm_5P_TH", "tbd", "basic", "bottom", 70.0, -2.0, 0, 6.0,
     "mechanical-switch jack: insertion mutes speakers, zero GPIO (24/8)"),
    ("U10", "E22-900M22S", "SMD-21x17.5_castellated", "tbd", "consign", "top",
     78.0, 0.0, 0, 2.6, "SX1262 22 dBm 868/915; IPEX and on-PCB antenna pads (22/H6)"),
    ("J2", "microSD-pushpush", "microSD_H1.8_pushpush", "tbd", "basic", "bottom",
     -78.0, 2.0, 0, 1.8, "own slot, face of the board beside the cart mouth (22/H5)"),
    ("J1", "USB-C-16P", "USB-C_16P_2.4mm", "tbd", "basic", "top",
     35.0, 25.5, 0, 3.2, "top edge, centred in the top panel (22/H4)"),
    ("U13", "USBLC6-2SC6", "SOT-23-6", "tbd", "basic", "top", 29.0, 24.0, 0, 1.1, "USB ESD"),
    ("J10", "HDR-1x6-2.54", "PinHeader_1x06_P2.54", "tbd", "basic", "top",
     -70.0, -22.0, 90, 8.5, "UART0/EN/BOOT/3V3/GND: recovery and bring-up"),
    ("J11", "POGO-12W-2.54", "Pogo_12W_P2.54", "tbd", "consign", "bottom",
     0.0, -25.0, 0, 4.0, "12-way sprung block on the y=-17.5 plane (21/1)"),
    ("J12", "FFC-12P-0.5mm", "FPC-12P_0.5mm_H1.2", "tbd", "extended", "top",
     62.0, 24.0, 0, 1.2, "top-panel daughter: shoulders, START/SELECT, status LED"),
    ("U8", "BQ25895RTWR", "QFN-24_4x4_P0.5", "C80200", "extended", "top",
     -92.0, 0.0, 0, 0.8, "charger with PowerPath"),
    ("U9", "MAX17048G+T", "TDFN-8_2x2_P0.5", "C669436", "extended", "top",
     -92.0, -14.0, 0, 0.75, "gauge"),
    ("U11", "MP2145GQ", "QFN-12_2x2_P0.5", "tbd", "extended", "top",
     -82.0, 14.0, 0, 0.8, "3V3 buck 3A, 2.5-5.5V in, covers VSYS 3.0-4.2V"),
    ("U12", "TPS61169", "SOT-23-6", "tbd", "extended", "bottom",
     -66.0, -22.0, 0, 1.1, "backlight boost, PWM dimmed"),
    ("J5", "BAT-A", "JST-PH-2P_2.0mm", "tbd", "basic", "top", -100.0, 14.0, 0, 6.0,
     "behind the dpad (22/H1)"),
    ("J6", "BAT-B", "JST-PH-2P_2.0mm", "tbd", "basic", "top", -100.0, -14.0, 0, 6.0,
     "behind ABXY; mismatched capacity tolerated"),
    ("SW1", "SLIDE-SPDT", "SW_Slide_SPDT_2.7x5.0", "tbd", "basic", "top", -96.0, 24.0, 0, 2.0,
     "standby request to the expander: 'off' is sleep (22/H7)"),
    ("ENC1", "PEC11R-4215F", "Encoder_PEC11R", "tbd", "basic", "top", -93.8, 0.0, 0, 13.0,
     "O19 knob outboard of the panel (21/2b)"),
    ("ENC2", "PEC11R-4215F", "Encoder_PEC11R", "tbd", "basic", "top", 93.8, 0.0, 0, 13.0,
     "mirrored"),
]

# Membrane pads on the motherboard. Shoulders and START/SELECT live on the
# daughter board (22/C9) and arrive over J12, so they are not repeated here.
BUTTONS = [
    ("B1", "UP", -64.0, 8.0), ("B2", "DOWN", -64.0, -4.0),
    ("B3", "LEFT", -70.0, 2.0), ("B4", "RIGHT", -58.0, 2.0),
    ("B5", "A", 70.0, -2.0), ("B6", "B", 64.0, -6.0),
    ("B7", "X", 64.0, 10.0), ("B8", "Y", 58.0, 6.0),
    ("B11", "PADDLE_L", -40.0, -22.0), ("B12", "PADDLE_R", 30.0, -22.0),
    ("B13", "HOME", -16.0, 22.0), ("B14", "VOL_UP", -6.0, 22.0),
    ("B15", "VOL_DN", 0.0, 22.0),
]

# Passives: ref, value, footprint, net_a, net_b, note
PASSIVES = [
    ("R11", "4.7k", "R_0402", "3V3", "I2C_SDA", "I2C0 SDA pull-up (the board owns it)"),
    ("R12", "4.7k", "R_0402", "3V3", "I2C_SCL", "I2C0 SCL pull-up"),
    ("R13", "10k", "R_0402", "3V3", "MCP_RST", "expander reset"),
    ("R14", "10k", "R_0402", "3V3", "IMU_INT1", "IMU INT pull-up"),
    ("R15", "10k", "R_0402", "3V3", "TCH_INT", "touch INT pull-up"),
    ("R16", "0R", "R_0402", "3V3", "MCP1_A0", "U3 = 0x20: A0 high"),
    ("R17", "0R", "R_0402", "GND", "MCP1_A1", "A1 low"),
    ("R18", "0R", "R_0402", "GND", "MCP1_A2", "A2 low"),
    ("R19", "0R", "R_0402", "3V3", "MCP2_A0", "U4 = 0x21: A0 high"),
    ("R20", "0R", "R_0402", "GND", "MCP2_A1", "A1 low"),
    ("R21", "0R", "R_0402", "GND", "MCP2_A2", "A2 low"),
    ("R22", "0R", "R_0402", "GND", "IMU_SDO", "AD0 low gives 0x68"),
    ("R23", "10k", "R_0402", "3V3", "ENC1_A", "phase pull-up"),
    ("R24", "10k", "R_0402", "3V3", "ENC1_B", "phase pull-up"),
    ("R25", "10k", "R_0402", "3V3", "ENC2_A", "phase pull-up"),
    ("R26", "10k", "R_0402", "3V3", "ENC2_B", "phase pull-up"),
    ("C21", "100n", "C_0402", "ENC1_A", "GND", "~1 ms with R23; 10n if fast spins mush"),
    ("C22", "100n", "C_0402", "ENC1_B", "GND", "~1 ms with R24"),
    ("C23", "100n", "C_0402", "ENC2_A", "GND", "~1 ms with R25"),
    ("C24", "100n", "C_0402", "ENC2_B", "GND", "~1 ms with R26"),
    ("R27", "22k", "R_0402", "AUD_DAC_L", "AUD_MID_L", "divider upper, 2.1 Vrms to ~150 mV"),
    ("R28", "22k", "R_0402", "AUD_DAC_R", "AUD_MID_R", "divider upper"),
    ("R29", "1.5k", "R_0402", "AUD_MID_L", "GND", "divider lower; retune to Vs at 3.7 V"),
    ("R30", "1.5k", "R_0402", "AUD_MID_R", "GND", "divider lower"),
    ("C31", "470p", "C_0402", "AUD_MID_L", "GND", "input LP, kills charge-pump whistle"),
    ("C32", "470p", "C_0402", "AUD_MID_R", "GND", "input LP"),
    ("R31", "33R", "R_0402", "I2S_BCK", "AUD_BCK", "series damping at the DAC"),
    ("R32", "33R", "R_0402", "I2S_WS", "AUD_WS", "series damping"),
    ("R33", "33R", "R_0402", "I2S_DIN", "AUD_DIN", "series damping"),
    ("R34", "5.1k", "R_0402", "USB_CC1", "GND", "sink advertisement"),
    ("R35", "5.1k", "R_0402", "USB_CC2", "GND", "sink advertisement"),
    ("R36", "100k", "R_0402", "VSYS", "CHG_ILIM", "charge current set, verify BQ25895 table"),
    ("R37", "10k", "R_0402", "3V3", "P4_CHIP_PU", "PPU reset release"),
    ("R38", "1k", "R_0402", "CHG_STAT", "LED1_K", "status LED series"),
    ("R39", "10k", "R_0402", "3V3", "LORA_NRST", "radio reset RC, held low at boot"),
    ("R40", "100k", "R_0402", "LORA_DIO1", "GND", "loads DIO1 so the VDD_SPI strap reads 0"),
    ("C1", "100n", "C_0402", "3V3", "GND", "U1 3V3"),
    ("C2", "100n", "C_0402", "3V3", "GND", "U2 VDD"),
    ("C3", "100n", "C_0402", "3V3", "GND", "U3 VDD"),
    ("C4", "100n", "C_0402", "3V3", "GND", "U4 VDD"),
    ("C5", "100n", "C_0402", "3V3", "GND", "U5 VDD"),
    ("C6", "100n", "C_0402", "3V3", "GND", "U9 VDD"),
    ("C7", "100n", "C_0402", "VSYS", "GND", "U8 SYS"),
    ("C8", "100n", "C_0402", "VSYS", "GND", "U7 VCC"),
    ("C9", "100n", "C_0402", "AUD_3V3", "GND", "U6 AVDD behind the ferrite"),
    ("C10", "100n", "C_0402", "VLED", "GND", "boost output"),
    ("C11", "10u", "C_0805", "3V3", "GND", "bulk"),
    ("C12", "22u", "C_0805", "VSYS", "GND", "bulk at PowerPath"),
    ("C13", "1u", "C_0603", "AUD_3V3", "GND", "DAC bulk"),
    ("C14", "100n", "C_0402", "3V3", "GND", "U10 VCC"),
    ("L1", "10u", "L_0603", "SW_3V3", "3V3", "buck inductor"),
    ("L2", "10u", "L_0603", "SW_VLED", "VLED", "boost inductor"),
    ("L3", "600R@100MHz", "L_0603", "3V3", "AUD_3V3", "ferrite: DAC analog island feed"),
]

EXTRA_BOM = [
    ("D2", "SS34", "SOD-123", "tbd", "basic", "battery OR, pack A"),
    ("D3", "SS34", "SOD-123", "tbd", "basic", "battery OR, pack B"),
    ("LED1", "LED-0805-G", "LED_0805", "tbd", "basic", "charge status"),
    ("Y1", "40MHz", "Crystal_3225_4P", "tbd", "basic", "P4 reference clock"),
    ("TP1", "TP", "TestPoint_1.0mm", "n/a", "basic", "PPU USB D+"),
    ("TP2", "TP", "TestPoint_1.0mm", "n/a", "basic", "PPU USB D-"),
]

# ---------------------------------------------------------------------------
# Nets
# ---------------------------------------------------------------------------
NETS = OrderedDict()


def N(name, *ends, note=""):
    if name in NETS:
        raise SystemExit("duplicate net: " + name)
    NETS[name] = {"ends": list(ends), "note": note}


N("VBUS", "J1.VBUS", "U8.VBUS", "U13.VBUS", note="USB 5V in")
N("VSYS", "U8.SYS", "U11.VIN", "U7.VCC", "D2.K", "D3.K", "C7.1", "C8.1", "C12.1", "R36.1",
  note="PowerPath out 3.5-4.5V; the amp runs here, not from a 5V rail")
N("BAT_A", "J5.+", "D2.A", note="pack A")
N("BAT_B", "J6.+", "D3.A", note="pack B, parallel, mismatched capacity tolerated")
N("BATT_SENSE", "D2.K", "D3.K", "U9.CELL", note="gauge sense on the OR'd node")

N("3V3", "U11.VOUT", "C11.1", "U1.3V3", "U2.VDD33", "U3.VDD", "U4.VDD", "U5.VDD",
  "U5.VDDIO", "U6.DVDD", "U9.VDD", "U10.VCC", "U13.VCC", "C1.1", "C2.1", "C3.1", "C4.1",
  "C5.1", "C6.1", "C14.1", "R11.1", "R12.1", "R13.1", "R15.1", "R16.1", "R19.1",
  "R23.1", "R24.1", "R25.1", "R26.1", "R37.1", "R39.1", "L3.1",
  note="2A+ buck, two-chip ceiling (24/9.3)")
N("AUD_3V3", "L3.2", "U6.AVDD", "C9.1", "C13.1", note="DAC analog island, behind ferrite")
N("VLED", "U12.VOUT", "L2.2", "C10.1", note="backlight boost out")
N("SW_3V3", "U11.SW", "L1.2", note="buck switch node")
N("SW_VLED", "U12.SW", "L2.1", note="boost switch node")

N("GND", "U6.GND", "U6.CP_GND", "U7.GND", "U8.GND", "U9.GND", "U10.GND", "U11.GND",
  "U12.GND", "U13.GND", "U14.VSS", "U15.VSS", "U1.GND", "U2.GND", "U3.VSS", "U4.VSS",
  "U5.GND", "J1.GND", "J1.SHIELD", "J2.GND", "J3.GND", "J4.GND",
  "J9.S", "J10.GND", "J11.GND", "J12.GND", "SW1.2", "C1.2", "C2.2", "C3.2", "C4.2",
  "C5.2", "C6.2", "C7.2", "C8.2", "C9.2", "C10.2", "C11.2", "C12.2", "C13.2", "C14.2",
  "R17.1", "R18.1", "R20.1", "R21.1", "R22.1", "R29.1", "R30.1", "R34.2", "R35.2",
  "R40.2", "C21.2", "C22.2", "C23.2", "C24.2", "C31.2", "C32.2", "U2.EPAD",
  note="one star at the battery return; the P4 pad is plane, not signal")

N("SPI_SCK", "U1.IO38", "U2.GPIO35", "U10.SCK", "J11.SCK",
  note="one bus, three consumers: PPU link, cart slot, radio — each with its own CS")
N("SPI_MOSI", "U1.IO39", "U2.GPIO36", "U10.MOSI", "J11.MOSI")
N("SPI_MISO", "U1.IO40", "U2.GPIO37", "U10.MISO", "J11.MISO")
N("LINK_CS", "U1.IO47", "U2.GPIO38")
N("LINK_IRQ", "U1.IO48", "U2.GPIO39", note="PPU to console frame IRQ")

N("LCD_D0", "U2.GPIO20", "J3.D0")
N("LCD_D1", "U2.GPIO21", "J3.D1")
N("LCD_D2", "U2.GPIO22", "J3.D2")
N("LCD_D3", "U2.GPIO23", "J3.D3")
N("LCD_D4", "U2.GPIO26", "J3.D4")
N("LCD_D5", "U2.GPIO27", "J3.D5")
N("LCD_D6", "U2.GPIO32", "J3.D6")
N("LCD_D7", "U2.GPIO33", "J3.D7")
N("LCD_RS", "U2.GPIO17", "J3.RS")
N("LCD_CS", "U2.GPIO18", "J3.CS")
N("LCD_RST", "U2.GPIO2", "J3.RST", "J4.RST", note="panel reset also resets the CTP")
N("LCD_RD", "U2.GPIO16", "J3.RD", note="kept: the probe's GRAM read-back path")
N("LCD_WR", "U2.GPIO15", "J3.WR", note="start 20 MHz, grade to 40")
N("LCD_BL_PWM", "U2.GPIO14", "U12.PWM", note="dim at the boost, not a pass FET")

N("I2C_SDA", "U1.IO8", "U3.SDA", "U4.SDA", "U5.SDA", "U9.SDA", "U14.SDA", "U15.SDA",
  "J4.SDA", "U2.GPIO40", note="bus 0: six devices plus the CTP")
N("I2C_SCL", "U1.IO9", "U3.SCL", "U4.SCL", "U5.SCL", "U9.SCL", "U14.SCL", "U15.SCL",
  "J4.SCL", "U2.GPIO41")
N("TCH_INT", "J4.INT", "U1.IO18", "R15.2", note="CTP interrupt")
N("MCP_RST", "U3.RESET", "U4.RESET", "R13.2")

N("USB_DP", "U1.IO20", "J1.DP1", "U13.DP", note="native USB, no bridge")
N("USB_DM", "U1.IO19", "J1.DN1", "U13.DN")
N("USB_CC1", "J1.CC1", "R34.1")
N("USB_CC2", "J1.CC2", "R35.1")
N("UART0_TX", "U1.IO43", "J10.3", note="recovery console at 115200")
N("UART0_RX", "U1.IO44", "J10.4")
N("BOOT_N", "U1.IO0", "J10.5")
N("EN_S3", "U1.EN", "J10.2", note="module RC plus button, per reference design")

N("SD_CLK", "U1.IO5", "J2.CLK")
N("SD_CMD", "U1.IO6", "J2.CMD")
N("SD_D0", "U1.IO7", "J2.DAT0")
N("SD_CD", "J2.CD", "U1.IO42", note="card detect, also gates cart writes")

N("ENC1_A", "U1.IO4", "ENC1.A", "R23.2", "C21.1")
N("ENC1_B", "U1.IO10", "ENC1.B", "R24.2", "C22.1")
N("ENC2_A", "U1.IO11", "ENC2.A", "R25.2", "C23.1")
N("ENC2_B", "U1.IO15", "ENC2.B", "R26.2", "C24.1")
N("ENC1_SW", "ENC1.S1", "U4.GPB0", note="push, GPPU=1 plus software debounce")
N("ENC2_SW", "ENC2.S1", "U4.GPB1")
N("ENC1_C", "ENC1.C", "GND")
N("ENC2_C", "ENC2.C", "GND")

N("MCP_INT", "U3.INTA", "U4.INTA", "U1.IO16", note="wired-OR into one console pin")

BTN_MAP = [
    ("UP", "U3", "GPA0"), ("DOWN", "U3", "GPA1"), ("LEFT", "U3", "GPA2"),
    ("RIGHT", "U3", "GPA3"), ("A", "U3", "GPA4"), ("B", "U3", "GPA5"),
    ("X", "U3", "GPB0"), ("Y", "U3", "GPB1"), ("PADDLE_L", "U3", "GPB4"),
    ("PADDLE_R", "U3", "GPB5"), ("HOME", "U4", "GPA2"), ("VOL_UP", "U4", "GPA3"),
    ("VOL_DN", "U4", "GPA4"),
]
for _name, _ref, _pin in BTN_MAP:
    _bref = [b[0] for b in BUTTONS if b[1] == _name][0]
    N("BTN_" + _name, _ref + "." + _pin, _bref + ".1",
      note="membrane land, other leg to GND, GPPU=1")

N("IMU_SDO", "U5.SDO", "R22.2")
N("IMU_INT1", "U5.INT1", "U1.IO17", "R14.2")

N("I2S_BCK", "U1.IO12", "R31.1")
N("I2S_WS", "U1.IO13", "R32.1")
N("I2S_DIN", "U1.IO14", "R33.1")
N("AUD_BCK", "R31.2", "U6.BCK")
N("AUD_WS", "R32.2", "U6.LRCK")
N("AUD_DIN", "R33.2", "U6.DIN")
N("AUD_SCK", "U6.SCK", "GND", note="3-wire I2S: SCK low, internal PLL regenerates")
N("AUD_DAC_L", "U6.LROUT", "R27.1")
N("AUD_DAC_R", "U6.ROUT", "R28.1")
N("AUD_MID_L", "R27.2", "R29.2", "C31.1", "U14.A")
N("AUD_MID_R", "R28.2", "R30.2", "C32.1", "U15.A")
N("AUD_IN_L", "U14.WIPER", "U7.LIN", note="digipot trims the divider at bring-up")
N("AUD_IN_R", "U15.WIPER", "U7.RIN")
N("SPK_L_P", "U7.LOUT+", "J7.+", "J9.L", note="jack taps the same BTL node")
N("SPK_L_N", "U7.LOUT-", "J7.-", note="BTL: never to GND")
N("SPK_R_P", "U7.ROUT+", "J8.+", "J9.R", note="jack taps the same BTL node")
N("SPK_R_N", "U7.ROUT-", "J8.-", note="BTL: never to GND")
N("AMP_MUTE", "U7.MUTE", "3V3", note="tied active; a GPIO is spent only if bring-up demands it")

N("LORA_NSS", "U1.IO1", "U10.NSS", note="own chip select")
N("LORA_BUSY", "U10.BUSY", "U1.IO46", note="IO46 is input-only on the S3, exactly right for BUSY")
N("LORA_DIO1", "U10.DIO1", "U1.IO45", "R40.1",
  note="IO45 is the VDD_SPI strap: R40 loads it low and NRST holds the radio high-Z at boot")
N("LORA_NRST", "U10.NRST", "R39.2", note="10k plus cap: reset release, no GPIO spent")

N("CART_CS", "J11.CS", "U1.IO41")
N("CART_INT", "J11.INT", "U1.IO2")

N("PANEL3V3", "J12.1", "3V3")
N("PANEL_GND", "J12.2", "GND")
N("PANEL_SHLD_L", "J12.3", "U3.GPB2", note="shoulder L")
N("PANEL_SHLD_R", "J12.4", "U3.GPB3", note="shoulder R")
N("PANEL_START", "J12.5", "U4.GPA0")
N("PANEL_SELECT", "J12.6", "U4.GPA1")

N("CHG_ILIM", "U8.ILIM", "R36.2")
N("CHG_STAT", "U8.STAT", "R38.1")
N("LED1_K", "R38.2", "LED1.K")
N("LED1_A", "LED1.A", "J12.7", note="status LED, driven from charger STAT")
N("P4_CHIP_PU", "U2.CHIP_PU", "R37.2")
N("P4_XTAL_P", "U2.XTAL_P", "Y1.1")
N("P4_XTAL_N", "U2.XTAL_N", "Y1.2")
N("STANDBY", "SW1.1", "U4.GPA5", note="sleep request; the switch never cuts VSYS (22/H7)")
N("P4_USB_DP", "U2.GPIO24", "TP1.1", note="PPU USB pair on test pads, no connector")
N("P4_USB_DM", "U2.GPIO25", "TP2.1")


# ---------------------------------------------------------------------------
# Validation
# ---------------------------------------------------------------------------
def resolve_aliases():
    """A bare net name in a net's ends means 'this stub belongs to that net'."""
    for name in list(NETS):
        d = NETS[name]
        for tok in list(d["ends"]):
            if "." not in tok and tok in NETS and tok != name:
                NETS[tok]["ends"].extend(e for e in d["ends"] if e != tok)
                del NETS[name]
                break


def all_refs():
    return (set(p[0] for p in PARTS) | set(b[0] for b in BUTTONS)
            | set(p[0] for p in PASSIVES) | set(e[0] for e in EXTRA_BOM))


def validate():
    problems = []
    refs = all_refs()
    owner = {}
    for net, d in NETS.items():
        if len(d["ends"]) < 2:
            problems.append("net %s has %d endpoint(s)" % (net, len(d["ends"])))
        for end in d["ends"]:
            if "." not in end:
                problems.append("net %s: malformed endpoint %r" % (net, end))
                continue
            ref, pin = end.rsplit(".", 1)
            if ref not in refs:
                problems.append("net %s: unknown ref %r" % (net, ref))
            if ref.startswith(("U", "J", "SW", "ENC", "Y")):
                key = (ref, pin)
                if key in owner:
                    problems.append("pin %s.%s on two nets: %s and %s"
                                    % (ref, pin, owner[key], net))
                owner[key] = net
    used = set(e.rsplit(".", 1)[0] for d in NETS.values() for e in d["ends"])
    missing = [p[0] for p in PARTS if p[0] not in used]
    if missing:
        problems.append("parts with no nets: " + ", ".join(missing))
    return problems


# ---------------------------------------------------------------------------
# Writers
# ---------------------------------------------------------------------------
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")


def _open(name):
    os.makedirs(OUT, exist_ok=True)
    return open(os.path.join(OUT, name), "w", newline="")


def write_netlist():
    with _open("netlist.csv") as f:
        cw = csv.writer(f)
        cw.writerow(["net", "endpoints", "note"])
        for net, d in NETS.items():
            cw.writerow([net, " ".join(d["ends"]), d["note"]])
    with _open("netlist.net") as f:
        f.write('(export (version D)\n  (design (source "esper-console-baseline"))\n  (components\n')
        for p in PARTS:
            f.write('    (comp (ref "%s") (value "%s") (footprint "%s"))\n' % (p[0], p[1], p[2]))
        f.write("  )\n  (nets\n")
        for i, (net, d) in enumerate(NETS.items(), 1):
            f.write('    (net (code %d) (name "%s")\n' % (i, net))
            for end in d["ends"]:
                ref, pin = end.rsplit(".", 1)
                f.write('      (node (ref "%s") (pin "%s"))\n' % (ref, pin))
            f.write("    )\n")
        f.write("  )\n)\n")


def bom_rows():
    rows = []
    for p in PARTS:
        rows.append((p[0], p[1], p[2], p[3], p[4], 1, p[10]))
    for b in BUTTONS:
        rows.append((b[0], "MEMBRANE-PAD", "Pad_2x3mm_1.0mm", "n/a", "basic", 1, b[1]))
    for q in PASSIVES:
        rows.append((q[0], q[1], q[2], "basic-passive", "basic", 1, q[5]))
    for e in EXTRA_BOM:
        rows.append((e[0], e[1], e[2], e[3], e[4], 1, e[5]))
    return rows


def write_bom():
    rows = bom_rows()
    with _open("BOM.csv") as f:
        cw = csv.writer(f)
        cw.writerow(["Designator", "Comment", "Footprint", "LCSC Part", "Class", "Qty", "Note"])
        for r in rows:
            cw.writerow([r[0], r[1], r[2], r[3], r[4], r[5], r[6]])
    return rows


def write_cpl():
    with _open("CPL.csv") as f:
        cw = csv.writer(f)
        cw.writerow(["Designator", "Val", "Package", "Mid X", "Mid Y", "Layer", "Rotation"])
        for p in PARTS:
            cw.writerow([p[0], p[1], p[2], "%.2f" % p[6], "%.2f" % p[7], p[5], p[8]])


def write_dxf():
    cx = BOARD_W / 2 - END_R
    with _open("outline.dxf") as f:
        w = f.write
        w("0\nSECTION\n2\nENTITIES\n")
        w("0\nLINE\n8\nEDGE\n10\n%.3f\n20\n%.3f\n11\n%.3f\n21\n%.3f\n" % (-cx, END_R, cx, END_R))
        w("0\nLINE\n8\nEDGE\n10\n%.3f\n20\n%.3f\n11\n%.3f\n21\n%.3f\n" % (cx, -END_R, -cx, -END_R))
        for s in (1, -1):
            w("0\nARC\n8\nEDGE\n10\n%.3f\n20\n0.0\n40\n%.3f\n50\n%.1f\n51\n%.1f\n"
              % (s * cx, END_R, 270.0 if s > 0 else 90.0, 90.0 if s > 0 else 270.0))
        for (hx, hy) in MOUNT_HOLES:
            w("0\nCIRCLE\n8\nHOLES\n10\n%.3f\n20\n%.3f\n40\n%.3f\n" % (hx, hy, MOUNT_HOLE_D / 2))
        for (hx, hy) in PANEL_HOLES:
            w("0\nCIRCLE\n8\nPANEL\n10\n%.3f\n20\n%.3f\n40\n%.3f\n" % (hx, hy, PANEL_HOLE_D / 2))
        kx, ky, kw, kh = ANTENNA_KEEPOUT
        w("0\nLWPOLYLINE\n8\nKEEPOUT\n90\n4\n70\n1\n")
        for (px, py) in [(kx, ky), (kx + kw, ky), (kx + kw, ky + kh), (kx, ky + kh)]:
            w("10\n%.3f\n20\n%.3f\n" % (px, py))
        w("0\nENDSEC\n0\nEOF\n")
    with _open("placement.dxf") as f:
        w = f.write
        w("0\nSECTION\n2\nENTITIES\n")
        for p in PARTS:
            w("0\nCIRCLE\n8\nREFDES\n10\n%.3f\n20\n%.3f\n40\n1.5\n" % (p[6], p[7]))
            w("0\nTEXT\n8\nREFDES\n10\n%.3f\n20\n%.3f\n40\n1.6\n1\n%s\n"
              % (p[6] + 2, p[7] + 2, p[0]))
        w("0\nENDSEC\n0\nEOF\n")


if __name__ == "__main__":
    resolve_aliases()
    probs = validate()
    print("parts %d  nets %d  endpoints %d"
          % (len(PARTS), len(NETS), sum(len(d["ends"]) for d in NETS.values())))
    if probs:
        print("VALIDATION PROBLEMS:")
        for p in probs:
            print("  -", p)
    else:
        print("validation: clean")
    write_netlist()
    write_bom()
    write_cpl()
    write_dxf()
    print("wrote: netlist.csv netlist.net BOM.csv CPL.csv outline.dxf placement.dxf")
