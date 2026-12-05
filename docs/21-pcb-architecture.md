# 21 — PCB architecture, rev 1

Status: **numbers closed, three conflicts surfaced, one drawing source.**
Everything is generated: `hardware/pcb_arch.py` emits the ten DXFs and the
dimension report, `hardware/pcb_iso.py` emits `out/iso_layers.pdf` (exploded
isometric stack, one plate per layer, no side-wall section). Change a constant,
re-run, every view follows.

## 1. The 8 mm was never an error

| | mm |
|---|---|
| outer envelope perimeter (175.5 × 61, R30.5) | 420.64 |
| neutral axis, R − T/2 | 414.65 |
| rev J/K band flat | 416.80 |
| **relief per side** | **1.92** |

The 1.92 per side is the **weld V valley**: the face overhangs, the band's outer
skin is set in, the weld fills the step. 1.9 wide × 1.1 deep ≈ 82° included,
inside the 60–90° range you want to TIG. Face plate = 420.64 profile; band flat
= 416.80. Two different parts, permanently. (The old 424.47 figure counted the
arc at R + T/2 against an R30.5 envelope — wrong, corrected in docs/20.)

## 2. Stack — 21.55 exactly

| Z | layer | mm |
|---|---|---|
| 0.000 | face plate 304 | 1.905 |
| 1.905 | membrane | 0.500 |
| 2.405 | CYD glass + touch | 1.100 |
| 3.505 | CYD PCB | 1.200 |
| 4.705 | CYD components | 3.200 |
| 7.905 | spacer | 3.500 |
| 11.405 | motherboard (components rear) | 1.600 |
| 13.005 | mid-frame pocket | 6.640 |
| 19.645 | back panel | 1.905 |
| **21.550** | | |

## 3. Cartridge — 13.64, and the one place it does not fit

Rear panel subtracted as instructed:

```
cart = 21.55 − (1.905 + 0.500 + 1.600 + 2.000 + 1.905) = 13.640
```

The cart's rear face is the panel's **inner** face (Z 19.645), so its front face
lands at **6.005** — and the CYD component band ends at **7.905**. That puts
**1.90 mm of cart inside the display** at the bottom centre, because the CYD is
85.91 × 56 in a 56.09-wide cavity: it spans the full interior width, so the bay
is always under it.

Depth actually available in front of the CYD: `19.645 − 7.905 = 11.74`, less
2.00 pogo → **9.74 mm** of cart. Options, in order of cost:

1. **9.74 mm cart** — pogo in the 2.0 gap behind the CYD. No other change. The
   cart is then a module of DS-cart-plus proportions rather than Game Boy.
2. **Narrow cart at one end** (≤ 34 wide, outside the CYD's 85.91 footprint) —
   keeps 13.6 thickness, loses the wide-cart feel.
3. **Grow D to 23.45** — every shell number moves, 13.64 survives.

Nothing else in the design depends on which of the three you pick except the
notch width in §5, which is one constant.

Cart otherwise: 60 × 22 plan, 16 pogo pads on 2.54 (38.10 span), 5.0 row gap,
pads on the front face; the back panel carries a **70 × 30 door** (`CART DOOR`
in `back_panel.dxf`) on 4 × M2 so the cart is changeable without opening the
whole shell.

## 4. Board partition

| ref | board | size | face |
|---|---|---|---|
| M | motherboard | 170.6 × 56.1, R27.95, notch 62 × 22 | pads front, components rear |
| D1 | L shoulder | arc band r 18.6–27.6, 76° | pads radially out |
| D2 | R shoulder + START/SELECT | same arc + 12 × 22 tab | R pad out, pills on the tab |
| D3 | top I/O | 44 × 11 | USB-C + toggle through the band |
| D4a/b | rear paddles | 22 × 8 each | pad rear |
| D5 | pogo carrier | 58 × 6 | 16 pins rear |

Shoulder boards are **arcs, not rectangles**: at x = −76.5 the cavity boundary is
y = 20.7, so a 38 × 13 rectangle at y = 27.5 walked through the R30.5 cap. The
fit check rejected it; the boards now follow r = 27.60 and every vertex clears
(`fit_failures: []`). The arc also gives the button a natural 3° tilt, and the
board is the spring's hard stop.

## 5. Edge budget

Free span between the shoulder slots: **82.5**. L slot 32.5 | D3 44.0 (USB-C at
X = 0, state toggle at X = +22) | R slot 32.5.

## 6. SD card — bottom edge, right of the cart

Socket on the **front** face of the motherboard at (47, −26), 14.5 × 15.5, card
plane Z 8.6–11.4, exit window **13.0 × 2.4 centred 10.0 below the face
surface** through the bottom band. Push-push, card stands 9 mm proud when
ejected. Clear of the cart bay by 9.75.

## 7. Encoders — the Ø18 knob does not fit the face

Fitted part: EC11, body 12 × 12 × 10, shaft Ø6 × 15 above the body (25 overall).

- body sits 10 mm forward of the panel's inner face → Z 9.645–19.645, crossing
  the motherboard: **13.6 × 13.6 window** in M and in the spacer (in the DXFs).
- knob clearance on the face: between the 59.2-wide window and the ABXY cluster
  (B at x = 51) there is 45.8 − 29.6 = **16.2 mm of clear strip**. A Ø18 knob
  needs 18 → 1.8 short, at every y. Ø12 fits with 2.9 to the screen and 9.1/12.4
  to B/Y; that is the largest that works.
- `Ø18 × 16.2` also stands 16.2 proud of the face — on a 21.55 body that is the
  tallest thing on the device.

Placed at **(±38.5, 18)**, Ø12 knobs. If the Ø18 knobs are non-negotiable the
only home is the rear: knobs through the back panel, which loses the "pass
through mid-frame + spacer + face" arrangement.

## 8. Battery — 3.36 over

MakerFocus 3.7 V 3000 mAh, 65 × 35 × 10, JST 1.25. Depth behind the board is
**6.64**; the cell is **10.0**. Options: (a) 65 × 35 × 6 cell — fits, board stays
whole; (b) form a 3.4 mm pocket into the back panel over 66 × 36, keeps this
cell; (c) grow D. Drawn in `iso_layers.pdf` p.3 as a depth comparison.

## 9. Zero-slop datum

A = face plate inner land (machined flat, sets Z for everything). B/C = two
Ø3.00 H7 bores at (±45, 0) with Ø2.98 pins in the spacer and the board. Rotation
= one 6 × 3 slot at (0, −24), so thermal growth runs along X and cannot bind. The
CYD is not pinned — the spacer's 3.2 pocket registers it, so the spacer is the
fixture. All of it derives from the window centre.

## 10. Open

| # | item | needed |
|---|---|---|
| 1 | cart 9.74 vs narrow-end vs D = 23.45 | your call, §3 |
| 2 | Ø18 knobs or Ø12 | §7 |
| 3 | battery (a)/(b)/(c) | §8 |
| 4 | MVID physical pin list | 16 is assumed |
| 5 | pills at (41.5, 3 ± 5.25) | thumb check |
