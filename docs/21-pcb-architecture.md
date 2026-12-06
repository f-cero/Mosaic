# 21 · PCB architecture — rev 3

Every number here is produced by `hardware/pcb_arch.py`; the drawings by
`hardware/pcb_iso.py`, which imports the same constants. If a number in this
document disagrees with the model, the model is right.

Origin at the centre of the device, X right, Y toward the top edge, Z out of the
face. The front outer surface is Z = 0.

## 1 · What changed from rev 2

| item | rev 2 | rev 3 |
|---|---|---|
| START / SELECT | face pills at (41.5, 3) | **top panel**, side-actuated tacts on D3 at x = 44 / 51 |
| D-pad hole | 23.25 square, R1 | **true plus**, 7.80 arms, 24.20 span |
| knob holes | Ø7.2 for the shaft only | **Ø19 counterbore 1.2 deep + Ø8.2 shaft** |
| battery | 6.64 pocket, cell optional | **65 × 35 × 10 fixed**; D follows the cell |
| mid-frame | 6.64 solid slab with a cave | **10.99 frame, the cell pocket is cut through it** |
| speakers | proposed lower flank | **top of the face, either side of the screen** |
| button contacts | board at 11.405 | **deck at 7.00 — the SNES dimension** |
| D | 21.550 | **25.400** |

The 21.55 envelope was a consequence of a thin cart and a 6 mm cell. With the
3000 mAh cell fixed, D is set by the cell: 25.40.

## 2 · Stack

| # | layer | Z | t |
|---|---|---|---|
| 1 | face plate, 304 #4 | 0.000 – 1.905 | 1.905 |
| 2 | CYD assembly (glass 1.1, PCB 1.2, comps 3.2) | 1.905 – 7.405 | 5.500 |
| 3 | spacer, POM | 7.405 – 10.905 | 3.500 |
| 4 | motherboard, FR4 | 10.905 – 12.505 | 1.600 |
| 5 | mid-frame, POM — cell pocket 66 × 36 through | 12.505 – 23.495 | 10.990 |
| 6 | back panel, 304 #4 | 23.495 – 25.400 | 1.905 |

Σ = 25.400, which is the band width; closure is exact by construction.
The 0.50 membrane of rev 1 is gone from this column — the SNES membrane lives
only under the button clusters now, so the glass sits directly on the plate.

## 3 · Face buttons — the SNES donor interface

The requirement is that the motherboard contacts sit at the same distance from
the front face as they do in a Super Famicom pad, so the donor membrane and
buttons are used unchanged.

| quantity | mm |
|---|---|
| F2PCB — front outer surface to contact face | **7.000** |
| membrane sheet | 0.500 |
| dome | 1.600 |
| carbon pad | 0.150 |
| membrane foot (underside) | 4.750 |
| button body under the plate | 2.845 |
| button deck, FR4, contact face | 7.000 – 8.600 |
| deck pocket into the spacer | 1.195 |

So: plate 1.905 → button body 2.845 → membrane foot 4.750 → domes → carbon on a
1.6 deck at 7.000 → deck rear 8.600 buried 1.195 in the spacer. The button has
exactly the travel it has in the donor because nothing in between changed.

`F2PCB = 7.00` sits in the middle of the 6.5 – 8.0 bracket the shell posts
imply. It is one constant: caliper the donor (front surface to carbon face) and
change `F2PCB` if it reads otherwise; the deck, the spacer pocket and the plate
gap all move with it.

Membranes as sold: D-pad 40 × 34, ABXY 37 × 33. Both fit inside the plate
outline at their cluster centres, corners included (worst case 0.8).

## 4 · Battery — the design follows the cell

| quantity | mm |
|---|---|
| cell | 65 × 35 × 10 |
| cell Z | 13.195 – 23.195 |
| behind the board's rear face | 0.690 |
| off the back panel's inner face | 0.300 |
| mid-frame | 10.990 |
| pocket, cut through the mid-frame | 66 × 36 |
| land to the cart bay | 5.500 |
| plan centre | (0, 10.50), y −7.0 … +28.0 |

The mid-frame is a 10.99 deep hollow frame: its depth is the cell pocket and its
depth is also what makes it stiff. No board window, no wings — the motherboard
stays a single piece and the cell sits entirely behind it.

## 5 · Cartridge

| quantity | mm |
|---|---|
| cart | 60 × 18 × 8.00 |
| Z | 15.495 – 23.495 (rear face on the panel) |
| clear of the motherboard's rear face | 2.990 |
| pogo working height 2.00 leaves | 0.990 |
| back-panel door | 70 × 22, 4 × M2 |

The cart no longer dictates anything. It sits in a 25.40 shell with a metre of
margin, and the same bay will take a 12 mm module if one is ever wanted.

## 6 · Board set

- **M — motherboard**, 170.59 × 56.09, cart notch 62 × 22, two 13.6 encoder
  windows at (±42, −16), no battery opening.
- **D3 — top I/O**, 32 × 11 at (49, 22): USB-C at x 36.5, START 44, SELECT 51,
  power 60, all opening through the top band.

## 7 · Face furniture

| feature | position | size |
|---|---|---|
| d-pad | (−62, 2) | plus, 7.80 arms, 24.20 span |
| ABXY | (62, 2) | four Ø10.36 at ±11.70 / ±13.00 |
| speakers | (±36.5, 17.5) | pill 10 × 15, R5, 3.5 thick |
| grille | in each pill | 2 slot pairs at ±40°, 1.3 wide, offset 2.6, clipped |
| knobs | (±42, −16) | knob Ø18, counterbore Ø19 × 1.2, shaft Ø8.2 |
| encoder bodies | same centres | 12 × 12, windows 13.6 through board and spacer |
| START / SELECT | x 44 / 51, top edge | Ø5.6 caps, 7.0 apart |

The knobs moved to the lower flank and the speakers took the top corners:
speaker to window edge 1.90, speaker to plate land 3.60, knob Ø18 to the Y
button 6.30, knob to the screen edge 3.40.

## 8 · Clearance check (computed, `fit_failures` empty)

knob→Y +6.30 · knob→window +3.40 · knob→cell pocket +14.50 · speaker→window +1.90 ·
speaker→land +3.60 · encoder window→cell pocket +4.20 · cell→cart bay +5.50 ·
cell→board back +0.69 · cell→panel +0.30 · deck→spacer pocket −1.20 (a pocket,
not a clash) · START–SELECT gap +1.40 · cart→board +2.99.

## 9 · Open

1. `F2PCB` — caliper the donor: front surface to carbon contact face. 7.00 now.
2. Knob Ø18 vs Ø12: Ø18 is drawn and clears everything by ≥3.4; the Ø12 pair
   also fits if you prefer it.
3. Cell tolerance: 10.0 nominal; anything over 10.2 needs `BAT_T` raised and D
   with it.
4. Speaker depth 3.5 behind a 1.905 plate — the rear of the pill lands at 5.4,
   inside the spacer pocket, clear of the CYD edge by 2.1.
