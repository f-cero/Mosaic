"""
Quotation model for the ESPER console baseline.

Produces out/quote.csv and docs/29-fab-quote.md tables. Every rate is a stated
assumption with a source or a range — nothing here is a quote from a fab. The
point is to answer one question: is a 10-unit run sane, or does the fixed cost
force a crowdfund to a larger count?

Run: python3 esper_quote.py
"""
import csv
import os

import esper_board as B
import esper_gerber as G

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")

AREA_CM2 = (B.BOARD_W * B.BOARD_H) / 100.0

# --- rates: state them, do not hide them ---------------------------------
# 4-layer, 1.0 mm, 1 oz, HASL, no impedance control, single board > 100 mm
# so it is outside the cheap small-board tier. Range covers JLC vs PCBWay.
PCB_RATE_LOW, PCB_RATE_HIGH = 0.055, 0.110      # $ per cm2 per board
PCB_FLOOR = 1.20                                 # per board, 5-10 pcs minimum

SETUP_PER_SIDE = 8.00          # JLCPCB assembly FAQ
STENCIL = 1.50
PER_JOINT = 0.0017
EXTENDED_FEE = 3.07
HAND_SOLDER = 3.50             # if THT is hand-placed

SHIP_LOW, SHIP_HIGH = 25.0, 45.0    # DHL, one order

# BOM cost per unit, from docs/24 §12.3 ($40.9 @1, $37.2 @10, $33.6 @100),
# plus the audio change's net +$1.5-2.5 (docs/hardware/audio-handoff §3).
BOM_UNIT = {1: (40.9, 42.9), 10: (37.2, 39.2), 100: (33.6, 35.6)}
P4_CONSIGN = {1: 6.0, 10: 6.0, 100: 3.9}          # cut tape vs reel

COMPLIANCE_LOW, COMPLIANCE_HIGH = 2500.0, 6000.0  # docs/24 §11.3


def p4_price(q):
    for k in sorted(P4_CONSIGN, reverse=True):
        if q >= k:
            return P4_CONSIGN[k]
    return P4_CONSIGN[1]


def ext_count():
    return sum(1 for p in B.PARTS if p[4] in ("extended", "tbd"))


def pcb_per_board(q, low=True):
    rate = PCB_RATE_LOW if low else PCB_RATE_HIGH
    return max(PCB_FLOOR, rate * AREA_CM2)


def bom_unit(q):
    for k in sorted(BOM_UNIT, reverse=True):
        if q >= k:
            return BOM_UNIT[k]
    return BOM_UNIT[1]


def joints():
    return len(G.PADS)


def run(q):
    j = joints()
    pcb = pcb_per_board(q) * q
    assembly_fixed = SETUP_PER_SIDE + STENCIL + EXTENDED_FEE * ext_count()
    assembly_var = PER_JOINT * j * q
    bom = (bom_unit(q)[0] + p4_price(q) ) * q \
        if q <= 100 else (bom_unit(q)[0] + 3.9) * q
    ship = SHIP_LOW
    mfg = pcb + assembly_fixed + assembly_var + bom + ship
    comp = COMPLIANCE_LOW
    unit = (mfg + comp) / q
    return {
        "qty": q, "pcb_total": pcb, "pcb_unit": pcb / q,
        "asm_fixed": assembly_fixed, "asm_var": assembly_var,
        "bom_total": bom, "ship": ship,
        "mfg_total": mfg, "mfg_unit": mfg / q,
        "comp": comp, "unit_allin": unit,
        "comp_per_unit": comp / q,
    }


def main():
    rows = [run(q) for q in (5, 10, 25, 50, 100, 250, 500)]
    with open(os.path.join(OUT, "quote.csv"), "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["qty", "pcb_unit", "pcb_total", "asm_fixed", "asm_var",
                     "bom_total", "ship", "mfg_total", "mfg_per_unit",
                     "compliance", "compliance_per_unit", "allin_per_unit"])
        for r in rows:
            cw.writerow([r["qty"], "%.2f" % r["pcb_unit"], "%.0f" % r["pcb_total"],
                         "%.2f" % r["asm_fixed"], "%.2f" % r["asm_var"],
                         "%.0f" % r["bom_total"], "%.0f" % r["ship"],
                         "%.0f" % r["mfg_total"], "%.2f" % r["mfg_unit"],
                         "%.0f" % r["comp"], "%.2f" % r["comp_per_unit"],
                         "%.2f" % r["unit_allin"]])

    # high case: PCBWay-ish rates, upper compliance, upper BOM
    hi = []
    for q in (10, 100, 500):
        pcb = pcb_per_board(q, low=False) * q
        asm = SETUP_PER_SIDE + STENCIL + EXTENDED_FEE * ext_count() + PER_JOINT * joints() * q
        bom = (bom_unit(q)[1] + p4_price(q)) * q
        mfg = pcb + asm + bom + SHIP_HIGH
        hi.append((q, mfg, (mfg + COMPLIANCE_HIGH) / q, (mfg + COMPLIANCE_LOW) / q))

    print("area %.1f cm2   pads %d   extended/tbd %d" % (AREA_CM2, joints(), ext_count()))
    print()
    print("qty   pcb/u   asm/fix  bom tot   mfg/u   comp/u   ALL-IN/u")
    for r in rows:
        print("%4d  %6.2f  %7.2f  %8.0f  %6.2f  %7.2f  %8.2f"
              % (r["qty"], r["pcb_unit"], r["asm_fixed"], r["bom_total"],
                 r["mfg_unit"], r["comp_per_unit"], r["unit_allin"]))
    print()
    print("high case (PCBWay rates, $6000 compliance):")
    for (q, mfg, hiunit, lounit) in hi:
        print("  qty %3d  mfg $%7.0f  all-in $%7.2f (low comp $%.2f)" % (q, mfg, hiunit, lounit))
    print()
    print("wrote out/quote.csv")


if __name__ == "__main__":
    main()
