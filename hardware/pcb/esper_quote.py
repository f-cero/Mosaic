"""
Cost model for the ESPER console baseline, rewritten to answer the question
that actually gets asked: what do the parts cost per board in my hand, and
what is the total for one order?

Three views, three files:
  out/parts.csv   line-item parts cost per board (where the money is)
  out/order.csv   order totals at each quantity — equipment only
  out/quote.csv   same, with the one-time compliance cost shown separately

The rule this model follows: a one-time cost is never divided by quantity and
then presented as a unit price. Compliance is a line in its own column, and it
only exists if the device is sold.

Run: python3 esper_quote.py
"""
import csv
import os

import esper_board as B
import esper_gerber as G

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
AREA_CM2 = (B.BOARD_W * B.BOARD_H) / 100.0

# --- fab rates -----------------------------------------------------------
PCB_RATE_LOW, PCB_RATE_HIGH = 0.055, 0.110     # $/cm2/board, JLC .. PCBWay
PCB_FLOOR = 1.20

SETUP = 8.00            # assembly setup, once per order
STENCIL = 1.50
PER_JOINT = 0.0017
EXTENDED_FEE = 3.07     # per Extended part *type*, once per order
SHIP = 25.00            # DHL, one order

# BOM per board, from docs/24 §12.3 (includes the P4; it is consigned but you
# still paid for it). Held flat above 100 — never extrapolated.
BOM_UNIT = {1: 41.9, 10: 37.2, 100: 33.6}

# One-time, per product, only if sold. docs/24 §11.3.
COMPLIANCE_LOW, COMPLIANCE_HIGH = 2500.0, 6000.0

# --- per-line parts profile ---------------------------------------------
# Prices marked "repo" are quoted in this repository with a source.
# "web" has a vendor listing behind it. "est" is my estimate, and the column
# is labelled that way — the line-item total runs a few dollars above the
# repo's bottom-up $37.2, and the gap is the honest uncertainty band.
PARTS = [
    ("U1",  "ESP32-S3-WROOM-1-N16R8", "S3 console SoC, PCB antenna",        1, 5.44, "repo"),
    ("U2",  "ESP32-P4NRW16X",         "PPU, consigned, 23-wk lead",         1, 6.00, "repo"),
    ("U10", "E22-900M22S",            "SX1262 LoRa 22 dBm",                 1, 5.50, "web"),
    ("U5",  "ICM-42688-P",            "IMU",                                1, 3.10, "est"),
    ("ENC1/2", "PEC11R-4215F",        "wheel encoders x2",                  2, 1.60, "est"),
    ("U8",  "BQ25895RTWR",            "charger + PowerPath",                1, 2.60, "est"),
    ("J11", "POGO-12W-2.54",          "12-way sprung block",                1, 2.20, "est"),
    ("U3/4", "MCP23017-E/SS",         "I/O expanders x2",                   2, 0.96, "repo"),
    ("U9",  "MAX17048G+T",            "fuel gauge",                         1, 1.70, "est"),
    ("U6",  "PCM5102APWR",            "line-out DAC",                       1, 1.40, "repo"),
    ("U14/15", "MCP40D18T-103E/LT",   "digipots x2, input attenuators",     2, 0.60, "repo"),
    ("passives", "R/C/L/crystal/LED", "~60 placements",                    1, 1.60, "est"),
    ("connectors", "USB-C, microSD, FPC x3, JST x4, jack, header",
                                      "board-edge and cable connectors",    1, 2.70, "est"),
    ("U7",  "PAM8406",                "Class-D, 24 dB fixed",               1, 0.50, "repo"),
    ("U12", "TPS61169",               "backlight boost",                    1, 0.45, "est"),
    ("U13", "USBLC6-2SC6",            "USB ESD",                            1, 0.25, "est"),
    ("SW1", "SLIDE-SPDT",             "standby request",                    1, 0.22, "est"),
    ("B1-B15", "MEMBRANE-PAD",        "bare PCB pads, no part",            15, 0.00, "repo"),
]


def bom_unit(q):
    for k in (100, 10, 1):
        if q >= k:
            return BOM_UNIT[k]
    return BOM_UNIT[1]


def ext_count():
    return sum(1 for p in B.PARTS if p[4] in ("extended", "tbd"))


def pcb_unit(low=True):
    return max(PCB_FLOOR, (PCB_RATE_LOW if low else PCB_RATE_HIGH) * AREA_CM2)


def order(q, high=False):
    """Equipment only. No compliance — that is not a per-order cost."""
    pcb = pcb_unit(not high) * q
    parts = bom_unit(q) * q
    setup = SETUP + STENCIL + EXTENDED_FEE * ext_count()
    joints = PER_JOINT * len(G.PADS) * q
    ship = 45.0 if high else SHIP
    total = pcb + parts + setup + joints + ship
    return {
        "qty": q, "pcb": pcb, "parts": parts, "setup": setup,
        "joints": joints, "ship": ship, "total": total,
        "per_board": total / q,
        "per_board_parts": pcb / q + bom_unit(q),
    }


def main():
    os.makedirs(OUT, exist_ok=True)

    # 1. parts profile
    with open(os.path.join(OUT, "parts.csv"), "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["designator", "part", "function", "qty", "unit_usd",
                     "line_usd", "basis"])
        tot = 0.0
        for (ref, part, fn, qty, price, basis) in sorted(
                PARTS, key=lambda r: -r[3] * r[4]):
            line = qty * price
            tot += line
            cw.writerow([ref, part, fn, qty, "%.2f" % price,
                         "%.2f" % line, basis])
        cw.writerow(["", "LINE-ITEM TOTAL", "", "", "", "%.2f" % tot, "sum"])
        cw.writerow(["", "repo bottom-up (docs/24 12.3 @10)", "", "", "",
                     "%.2f" % BOM_UNIT[10], "repo"])

    # 2. order totals, equipment only
    QS = (5, 10, 25, 50, 100, 250, 500)
    rows = [order(q) for q in QS]
    with open(os.path.join(OUT, "order.csv"), "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["qty", "pcb_total", "parts_total", "asm_setup",
                     "joints", "shipping", "order_total",
                     "per_board_parts", "per_board_allin"])
        for r in rows:
            cw.writerow([r["qty"], "%.0f" % r["pcb"], "%.0f" % r["parts"],
                         "%.2f" % r["setup"], "%.2f" % r["joints"],
                         "%.0f" % r["ship"], "%.2f" % r["total"],
                         "%.2f" % r["per_board_parts"],
                         "%.2f" % r["per_board"]])

    # 3. with compliance as its own column, not divided into the unit price
    with open(os.path.join(OUT, "quote.csv"), "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["qty", "order_total", "per_board_parts", "per_board_allin",
                     "compliance_if_sold_low", "compliance_if_sold_high",
                     "compliance_per_unit_low", "compliance_per_unit_high"])
        for r in rows:
            cw.writerow([r["qty"], "%.2f" % r["total"],
                         "%.2f" % r["per_board_parts"],
                         "%.2f" % r["per_board"],
                         "%.0f" % COMPLIANCE_LOW, "%.0f" % COMPLIANCE_HIGH,
                         "%.2f" % (COMPLIANCE_LOW / r["qty"]),
                         "%.2f" % (COMPLIANCE_HIGH / r["qty"])])

    print("board %.1f x %.1f mm   %.1f cm2   4 layers   413 pads   14 ext/tbd"
          % (B.BOARD_W, B.BOARD_H, AREA_CM2))
    print()
    print("EQUIPMENT ONLY — what you pay, what arrives")
    print("qty   pcb     parts    setup   joints   ship    TOTAL     /board")
    for r in rows:
        print("%4d %7.0f %8.0f %7.2f %7.2f %6.0f  %8.2f  %7.2f"
              % (r["qty"], r["pcb"], r["parts"], r["setup"], r["joints"],
                 r["ship"], r["total"], r["per_board"]))
    print()
    print("per-board parts+PCB only (marginal cost of one more board):")
    for r in rows:
        print("  qty %3d  $%6.2f" % (r["qty"], r["per_board_parts"]))
    print()
    print("one-time, per product, only if sold: $%.0f - $%.0f"
          % (COMPLIANCE_LOW, COMPLIANCE_HIGH))
    print("wrote parts.csv, order.csv, quote.csv")


if __name__ == "__main__":
    main()
