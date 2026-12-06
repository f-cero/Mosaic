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

## 3. Cartridge — 8.0, and it clears the display

Revised on your call: an 8 mm module, not 13.6.

| | mm |
|---|---|
| rear face, on the panel's inner face | 19.645 |
| thickness | 8.00 |
| **front face** | **11.645** |
| clear to the CYD component band (7.905) | 3.74 |

The cart passes **1.36 through the motherboard plane** (11.405–13.005); that is what
the 62 × 22 notch is for. The pogo carrier moves to the *front* of the board (Z
9.405–11.405, 1.50 clear of the CYD) and its pins spring rearward 1.76 through the
notch onto the cart's front pads. The notch is the pin travel — the bay must stay open
through the board.

Plan 60 × 18. Back-panel door **70 × 22** on 4 × M2, so carts swap without opening the
shell. A cart now needs `8.00 + 2.00 pogo + 1.905 panel = 11.905` behind the CYD
against 11.74 available — 0.17 over, which the notch absorbs; the 13.64 cart needed
4.0 and could not be made to work at all.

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

## 8. Battery — shell depth is now 14.91 + t

The only rear volume the cell can use is the pocket behind the board:
`pocket = D − 1.905 − 13.005 = D − 14.91`. So depth is set by the cell, not the cart:

| cell thickness | D | verdict |
|---|---|---|
| 6.0 (≈2000 mAh) | 20.91 | fits today's 21.55, 0.64 spare |
| 8.0 | 22.91 | +1.36 |
| **10.0 — MakerFocus 3000 mAh** | **24.91** | +3.36 |

In plan the cell can only sit centred, x ±32.5, y −8 → +27: the 65 mm between the two
encoder bodies (32.5 → 44.5), above the cart bay, 0.1 clear each side and 1.0 to the
board edge. Every other 65 × 35 rectangle in the footprint hits the bay or an encoder.

1. **D = 24.91** with the 3000 mAh cell — nothing else changes; the 8 mm cart then has
   5.1 of slack in its own column.
2. **D = 21.55** with a 6 mm ≈2000 mAh cell — no cost, a third less runtime.
3. **D = 21.55 with a 66 × 36 window in the board** — but bay 18 + rail 2 + cell 35 is
   55.0 of 56.09, so the board becomes two wings on a 1.6 strip. Not recommended.

The 3.2 component band is the CYD's *perimeter* (USB-C, JSTs, TF slot, ESP32 module);
its centre is 1.0–1.8 of SMT. That is why the spacer cannot be thinned to recover the
3.36 — the tall parts are exactly where the board's edges are.

## 9. Zero-slop datum

A = face plate inner land (machined flat, sets Z for everything). B/C = two
Ø3.00 H7 bores at (±45, 0) with Ø2.98 pins in the spacer and the board. Rotation
= one 6 × 3 slot at (0, −24), so thermal growth runs along X and cannot bind. The
CYD is not pinned — the spacer's 3.2 pocket registers it, so the spacer is the
fixture. All of it derives from the window centre.

## 10. Open

| # | item | needed |
|---|---|---|
| 1 | cart at 8.0 | done, §3 |
| 2 | Ø18 knobs or Ø12 | §7 |
| 3 | 6 mm cell at D 21.55, or 10 mm at D 24.91 | your call, §8 |
| 4 | MVID physical pin list | 16 is assumed |
| 5 | pills at (41.5, 3 ± 5.25) | thumb check |
