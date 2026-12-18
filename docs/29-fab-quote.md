# 29 — What it costs

**Status:** cost model rev 2, 2026-12-18. Board model: `docs/28`.
**See also:** `docs/30` — this project releases design files and builds a
handful of boards for itself. It sells nothing, so the compliance line in §5
applies to a *future* storefront, not to this order. For the ten-unit build the
compliance cost is $0.
**Supersedes:** rev 1 of this document, which presented one-time compliance
divided by quantity as a "unit cost". That framing was wrong and it made a
$52 board look like a $300 one.

---

## 1 · The number you asked for

One console PCB, assembled, in your hand, at a ten-unit order:

| | per board |
|---|---|
| Fabricated PCB (117.05 cm², 4 layer, 1.0 mm) | $6.44 |
| Components | $37.20 |
| Assembly, setup and feeder fees (one-time, ÷10) | $5.25 |
| Solder joints (413 × 10) | $0.70 |
| Freight (÷10) | $2.50 |
| **One board, delivered** | **$52.09** |

**The whole ten-unit order is $520.88.** Not $3,081. The difference between
those two numbers is entirely a one-time regulatory cost that only exists if you
sell the thing — see §5.

Marginal cost of one more board, once you have ordered: **$43.64** (PCB + parts,
nothing else). That is the only number that behaves like a unit cost.

## 2 · The ten-unit order, line by line

| Line | Amount | Notes |
|---|---|---|
| PCB fabrication | $64.40 | 10 × $6.44, 4 layers, 1.0 mm, HASL, 1 oz |
| Components | $372.00 | 10 × $37.20 |
| PCBA setup + stencil | $9.50 | once per order |
| Extended-part feeder fees | $42.98 | 14 part types × $3.07, once per order |
| Solder joints | $7.02 | 413 pads × 10 × $0.0017 |
| DHL | $25.00 | one shipment |
| **Total** | **$520.88** | |

Cost per board by quantity — equipment only, no compliance anywhere in it:

| qty | order total | per board | parts + PCB per board |
|---|---|---|---|
| 5 | $322.68 | $64.54 | $48.34 |
| **10** | **$520.88** | **$52.09** | **$43.64** |
| 25 | $1,185.98 | $47.44 | $43.64 |
| 50 | $2,294.49 | $45.89 | $43.64 |
| 100 | $4,151.48 | $41.51 | $39.66 |
| 250 | $10,262.50 | $41.05 | $39.08 |
| 500 | $20,447.50 | $40.90 | $39.02 |

Look at the last column. **Volume barely moves the equipment cost.** Going from
10 boards to 500 makes each board 10 % cheaper, not 6× cheaper, because 89 % of
the cost is components bought at a price that is already the 100-piece price.
The fixed fab charges — $9.50 setup, $43 of feeder fees, $25 freight — are $77
total and they are spent once whether you build ten boards or five hundred.

That is the real finding in this table, and it is the opposite of what rev 1 of
this document implied: **there is no volume discount to chase here.** The only
thing that gets dramatically cheaper with volume is compliance, and compliance
is not a manufacturing cost at all.

## 3 · Where the parts money actually goes

`out/parts.csv`, per board, largest first. Basis column: `repo` = price stated
in this repository with a source, `web` = vendor listing, `est` = my estimate.

| Part | Function | each | basis |
|---|---|---|---|
| ESP32-S3-WROOM-1-N16R8 | console SoC | $5.44 | repo |
| ESP32-P4NRW16X | PPU, consigned | $6.00 | repo |
| E22-900M22S | LoRa radio | $5.50 | web |
| ICM-42688-P | IMU | $3.10 | est |
| PEC11R-4215F ×2 | wheel encoders | $1.60 ea | est |
| BQ25895RTWR | charger + PowerPath | $2.60 | est |
| POGO-12W-2.54 | 12-way sprung block | $2.20 | est |
| MCP23017-E/SS ×2 | I/O expanders | $0.96 ea | repo |
| MAX17048G+T | fuel gauge | $1.70 | est |
| PCM5102APWR | line-out DAC | $1.40 | repo |
| MCP40D18 ×2 | digipots | $0.60 ea | repo |
| passives (~60) | R/C/L/crystal/LED | $1.60 | est |
| connectors (11) | USB-C, microSD, FPC ×3, JST ×4, jack, header | $2.70 | est |
| PAM8406 | Class-D | $0.50 | repo |
| TPS61169 | backlight boost | $0.45 | est |
| USBLC6-2SC6 | USB ESD | $0.25 | est |
| SLIDE-SPDT | standby | $0.22 | est |
| membrane pads ×15 | bare PCB pads | $0 | repo |

Line items sum to **$40.0**; the repo's own bottom-up figure is **$37.20** at qty
10 and I use that in every total above. The $2.80 gap is the uncertainty band —
this table is for shape, not for the last dollar. Three parts are 42 % of the
BOM: the two processors and the radio. Nothing else is worth optimising.

Two things that will move this number, both already known:

- **12 part codes are still `tbd`** in `BOM.csv` — unbound connectors and
  regulators. A connector that turns out to be a $1.20 part instead of a $0.25
  part is a real change at this scale.
- **The P4 comes in a 100-piece cut tape.** At ten units you either pay a
  cut-tape premium or buy $390 of chips and shelf 90 of them. The $6.00 above
  assumes the premium.

## 4 · What is not in this order

This is the console PCB only. A working console also needs:

| Item | Status |
|---|---|
| 2.8″ panel, 320×240, 8-bit i80, GT911 touch | not sourced, not priced — target is ~$8–15 each |
| PPU board (ESP32-P4 + 40 MHz i80 bus) | separate assembly, separate BOM, not built |
| Shell | not scoped anywhere in this repo |
| Batteries ×2 | not sourced |
| Membranes, domes, buttons | not sourced |
| Hand-solder labour | encoders, pogo block and jack are THT |

So $52.09 is the electronics board, not the product. But it is the board that
has a real, uploadable fab package attached to it today, which is why it is the
one that gets a number.

## 5 · Compliance — what it actually is, and when it costs zero

This is the line that made the old table look insane. Here is the whole of it.

### 5.1 The literal trigger

Any device that radiates — a clock, a switching regulator, a Wi-Fi radio — may
not be **marketed** in the US until it is authorised under 47 CFR Part 15. Two
routes, and this design needs both:

- **Supplier's Declaration of Conformity** (SDoC) for the board's unintentional
  radiation: the 40 MHz i80 bus, the bucks, the backlight boost. You test it and
  keep the file. No FCC filing.
- **Certification** through a Telecommunication Certification Body for the
  intentional radiators — Wi-Fi/BT in the S3, LoRa in the E22. This produces the
  FCC ID. The FCC itself charges no application fee for this and has not since
  2015; you pay the lab and the TCB.

### 5.2 What the module certificates do and do not cover

`docs/24` §11.3 covers this in detail; the short version is that a module grant
covers the transmitter **in the configuration that was tested**. The
ESP32-S3-WROOM-1 grant (`2AC7Z-ESPS3WROOM1`) says verbatim that the integrator
must assess the final product and that *"separate approval is required for all
other operating configurations, including portable configurations with respect
to 2.1093 and different antenna configurations."*

A handheld console is a portable device. So the module buys you the transmitter
test and nothing else. Still yours: Part 15 Subpart B for the host, a spurious
emissions check with the transmitter on (KDB 996369 D04), and an RF exposure
assessment for a device held in the hands.

### 5.3 When the cost is zero

**The short answer for this project: now.** See `docs/30` §2. Nothing here is
marketed — the repo is not an offer for sale under 47 CFR 2.803(a) — so no
authorisation attaches, and the five-unit limit in 15.23(a) is not a cage the
build has to fit inside. The rest of this section is for the day a storefront
exists.

[47 CFR 15.23(a)](https://www.law.cornell.edu/cfr/text/47/15.23) — verbatim:

> "Equipment authorization is not required for devices that are not marketed,
> are not constructed from a kit, and are built in quantities of five or less
> for personal use."

Read the three conditions together, because all three apply:

| Condition | Your situation |
|---|---|
| Not marketed | true if you never sell, give away, or crowdfund one |
| Not from a kit | true if you build it |
| **Five or less, personal use** | **a ten-unit run is over the line** |

So: **build five for yourself and compliance is $0, by rule.** That is not a
loophole, it is the clause that exists for exactly this. Build ten and keep them
all, and you are outside the letter of the exemption — with no enforcement
mechanism attached to a device nobody sells, but also no exemption to point at.

The moment money or a crowdfunding pledge changes hands, §15.23 stops applying
and you are the responsible party for the finished device.

### 5.4 What it costs when you do sell

Real numbers, not the range I invented last revision. From a November 2026
survey of published lab prices and founder-reported payments
([endothermalsystems.com](https://endothermalsystems.com/notes/fcc-ce-certification-cost.html)):

| Path | Published by labs | Actually paid by founders |
|---|---|---|
| Module host, FCC (Part 15B + transmitter-on check) | $4,900–10,000 US lab | **$1,900–3,500**, middle ≈$2,400 |
| Module host, FCC + CE + RoHS + battery | — | **$7,000–8,000** (China, 2026) |
| Own radio, FCC | $7,900–12,000 US | $4,000–15,000 |
| RF exposure: exemption report | — | **$500–2,000** |
| RF exposure: SAR test, if no exemption calculates out | — | ~$15,000 quoted |
| FCC fees | $35 grantee code, $50 confidentiality | — |

So the honest band for a US-only launch of this device is **$2,500–4,500**, not
$2,500–6,000: module-host lab work plus an exposure exemption report, with the
$10k US-lab headline being the worst case rather than the expectation. My
earlier $6,000 top end assumed SAR, which for a handheld at 2.4 GHz and 22 dBm
LoRa is possible but not the default.

**The landmine nobody budgets:** the Bluetooth SIG charges **$12,000 per product
qualification** (Adopter member fee effective 1 March 2026) for the right to use
the Bluetooth name or logo — five times the FCC lab bill. If the console does
not need Bluetooth functionally, do not put the word on the box and do not
enable the radio. Wi-Fi carries no equivalent mandatory fee.

### 5.5 Why it looked insane at scale

Because it was divided by quantity and called a unit cost. It is not a unit cost.
It is a **product cost**, paid once, per design:

| qty | compliance per unit, if sold (low) | if sold (high) |
|---|---|---|
| 10 | $250 | $450 |
| 100 | $25 | $45 |
| 500 | $5 | $9 |

The cost does not fall because the product gets cheaper. It falls because you
spread a fixed bill over more objects. That is arithmetic, not manufacturing.

## 6 · What the numbers actually say

**A ten-unit build is $521.** That is a hobby budget, not a business decision.
It is also the only number in this document you can act on this month.

**There is no volume case in the equipment.** $52.09 a board at ten, $41.51 at a
hundred. Ten times the units buys you 20 % off the board and ties up 8× the
cash. You do not build 100 because the boards get cheaper; you build 100 because
that is the smallest quantity worth selling.

**Compliance is the only quantity-sensitive cost, and it is 0 or $2.5–4.5k.**
There is no middle setting. Either you are a person building a few consoles, or
you are a responsible party with an FCC ID and a file of test reports.

**So the decision splits cleanly in two, and should be made in that order:**

1. **Build 5–10 boards. ~$521.** Validate the electricals, the fit, the panel.
   No compliance, no shell, no business plan. This is the next move and it is
   cheap. (It is also blocked on routing — see §7.)
2. **Then decide about selling**, as a separate question with its own budget:
   compliance $2.5–4.5k, a shell (unscoped, probably the largest single line),
   membranes and batteries, assembly labour, and a batch size chosen because
   you think you can sell 100 — not because 100 is where the unit cost lands.

The reason not to crowdfund ten is that ten units is not a product; the reason
to crowdfund a hundred is that a hundred is a batch. Between those two numbers
nothing about the hardware changes — only the fixed costs per unit.

## 7 · The thing that is actually blocking you

Not money. **The board has no routed copper.** `docs/28` §7. The quote package
in `out/gerber/` is geometrically real — a fab will price it and its DFM checker
will pass it — and a board made from it would be electrically dead. That is
deliberate: a quote needs area, layers, drills and a BOM, not traces.

Two other gates, both worse than the money:

- **ESP32-P4NRW16X: 0 stock, 23-week lead**, and v1.x is EOL. A 10-unit order
  needs those chips bought now or the board waits five months.
- **12 `tbd` part codes** in the BOM, so the $37.20 is a floor with visible gaps.

## 8 · Assumptions

| Assumption | Value | Basis |
|---|---|---|
| 4-layer PCB rate | $0.055–0.110 / cm² / board | JLC vs PCBWay; >100 mm so outside the small-board tier |
| Assembly setup | $8.00 + $1.50 stencil | JLCPCB assembly FAQ |
| Per joint | $0.0017 | same |
| Extended-part fee | $3.07 × 14 types | `docs/24` §12.2 |
| BOM per board | $41.9 @1, $37.2 @10, $33.6 @100 | `docs/24` §12.3 |
| Shipping | $25 per order | DHL |
| Compliance | $2,500–4,500, one-time, only if sold | §5.4 |

Nothing here is a quote from a fab. Every rate is a number you can check on the
site in five minutes — and the PCB rate is the one most likely to move, because
208.69 × 56.09 mm is awkward to panel.
