# 29 — Fabrication quote package

**Status:** quote package, generated 2026-12-18. Board model: `docs/28`.
**What you can do with it:** upload to JLCPCB / PCBWay and get a real price.
**What you cannot do with it:** build a working board. There is no routed copper.

---

## 1 · Read this before you order

The gerbers here are geometrically real — outline, pads at their placed
positions, drill hits, mask, silk — and an automated DFM check will not reject
them. They contain **no traces**. A board fabricated from them arrives dead.

That is deliberate. A quote needs area, layer count, drill count and a BOM; it
does not need routing. Routing is the one step no generator can do honestly, and
`docs/28` §7 lists it as the blocking item.

**So: quote now, order later.** Use this package to find out what the project
costs. Do not press "pay" until there are traces on it.

## 2 · What is in the zip

| File | Purpose |
|---|---|
| `esper-F_Cu.gtl`, `esper-B_Cu.gbl` | outer copper |
| `esper-In1_Cu.g2`, `esper-In2_Cu.g3` | inner planes (solid, inset 0.4 mm) |
| `esper-F_Mask.gts`, `esper-B_Mask.gbs` | soldermask |
| `esper-F_SilkS.gto`, `esper-B_SilkS.gbo` | legend |
| `esper-Edge_Cuts.gko` | profile — 208.69 × 56.09, R28.045 stadium |
| `esper-PTH.drl` | 24 plated holes, 3 tools |
| `BOM.csv` | JLCPCB-format BOM, LCSC codes where verified |
| `CPL.csv` | pick-and-place, 30 placed parts |
| `quote.csv` | the cost model, every quantity tier |

Headline numbers: **117.1 cm²**, 4 layers, 1.0 mm, 413 pads, 24 PTH,
14 Extended-or-TBD part types.

## 3 · The answer to the actual question

All-in cost per unit, low-compliance case ($2,500), JLC rates:

| qty | PCB/u | BOM/u | mfg/u | compliance/u | **all-in/u** | cash out |
|---|---|---|---|---|---|---|
| 5 | $6.44 | $40.9 | $69.54 | $500 | **$570** | $2,850 |
| 10 | $6.44 | $39.2 | $58.09 | $250 | **$308** | $3,081 |
| 25 | $6.44 | $39.2 | $53.44 | $100 | **$153** | $3,836 |
| 50 | $6.44 | $39.2 | $51.89 | $50 | **$102** | $5,095 |
| 100 | $6.44 | $33.6 | $45.41 | $25 | **$70** | $7,041 |
| 250 | $6.44 | $33.6 | $44.95 | $10 | **$55** | $13,738 |
| 500 | $6.44 | $33.6 | $44.80 | $5 | **$50** | $24,902 |

High case — PCBWay rates, $6,000 compliance: **$669** at 10 units, **$114** at
100, **$65** at 500.

### What the table says

**The 10-unit run does not produce a unit cost. It produces a sample set.**
$308–669 per board is not a product; it is the price of finding out whether the
thing works. Six boards at ~$3.1k is a validation build.

**The curve is set by one line item, not by any fab fee.** Compliance is
$2,500–6,000 once (`docs/24` §11.3). At 10 units it is 81 % of the unit cost; at
100 it is 36 %; at 500 it is 10 %. Every other line — PCB $6.44, assembly
$52 total, shipping — is noise next to it.

**The jump that matters is 10 → 100.** Cash goes from ~$3.1k to ~$7.0k, a
2.3× increase, and the unit cost falls 4.4×. There is no quantity between them
that changes the shape of the problem: 25 units still costs $153 a board.

### Recommendation

Aim the plan at **100 units**, and treat a 10-unit run as a *separate,
earlier* spend with a different purpose:

1. **~$3k, 10 units** — build 10, validate the electrical design and the
   mechanical fit. This is spent whether or not you ever sell one.
2. **~$7k, 100 units** — the first genuinely sellable batch, at ~$70 landed cost.
   At $150 retail that grosses $15k against ~$7k, before shell, assembly labour
   and fulfilment.

Raising for 100 rather than 10 is the right shape because the $3k validation
spend is *inside* the $7k. Fund the whole thing once, at 100, and the sample
sets come out of it.

Two things this model does not include, and both are real: the **shell** (not
scoped anywhere yet) and **assembly labour** for anything the fab does not
place — the encoders, the pogo block and the jack are THT or hand work.

## 4 · Assumptions, stated

Nothing here is a quote from a fab. Each rate is a number you can check against
the real site in five minutes:

| Assumption | Value | Basis |
|---|---|---|
| 4-layer PCB rate | $0.055–0.110 / cm² / board | JLC vs PCBWay spread; board is >100 mm so it misses the small-board tier |
| Assembly setup | $8.00 / side | JLCPCB assembly FAQ |
| Stencil | $1.50 | same |
| Per joint | $0.0017 | same |
| Extended-part fee | $3.07 each × 14 | `docs/24` §12.2 |
| BOM per unit | $33.6–42.9 | `docs/24` §12.3 + audio delta |
| P4 consigned | $6.00 cut tape, $3.90 reel | `docs/24` §12.4 |
| Shipping | $25–45 per order | DHL, single order |
| Compliance | $2,500–6,000 | `docs/24` §11.3 |

The number most likely to move is the PCB rate: a 208.69 × 56.09 board is
awkward to panel (one dimension over 100 mm, 117 cm² each) and both houses
price large-area 4-layer above the headline rate. Treat $6.44/board as a floor.

## 5 · How to get the quote

1. `hardware/pcb/out/gerber/` → zip → JLCPCB *Order now → Add gerber file*, or
   PCBWay *Quote → PCB*.
2. Set: 4 layers, 1.0 mm, HASL, 1 oz, no impedance control, 10 or 100 pcs.
3. `BOM.csv` + `CPL.csv` → the assembly quote, Standard PCBA (the RF modules and
   the GT911 QFN are not Economic-class).
4. Expect the fab to flag: no copper on nets (it will not — they do not compare
   nets), but **silk over pads** may appear where my block outlines cross a pad.
   Ignore it for a price; fix it at routing.

## 6 · Open items that change the price

- **Routing** — the board is unbuildable until it exists (`docs/28` §7).
- **12 TBD part codes** — an unbound connector can move the BOM by a few dollars.
- **Shell** — not costed anywhere in this repo. For a sellable unit it is
  probably the second-largest line after the PCB.
- **4 Ω or 8 Ω speakers** — changes nothing in the BOM, changes the filter.
