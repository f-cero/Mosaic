# 20 — The physical device: stadium shell and CYD sandwich

Working reference for the handheld the platform targets. Numbers come from the
November design archive (project `7d4f85b3`, rounds R1–R25, and the 304
soldering thread `60d3d18a`); the DXF generator is `field_comms_cad.py`. Where
two revisions disagree, both values are listed — do not "fix" one silently.

## Layout

A SNES controller, split down the middle, with a CYD in the gap:

```
 ┌──────────────────────────────────────────────┐
 │  ╭────────────────────────────────────────╮  │
 │  │  D-pad        [ CYD 2.8" ]       ABXY  │  │   R30.5 ends, no corners
 │  │  cluster      [ 240x320  ]      squished│  │
 │  ╰────────────────────────────────────────╯  │
 └──────────────────────────────────────────────┘
```

* Outline **213.6 × 61 mm stadium, R30.5 half-round ends, zero corners**.
* The width is the donor's 143 mm plus the 32.5 mm the display needs:
  shoulder buttons keep their donor anatomy (32 mm each, 18 mm flat then 14 mm
  riding the R30 curve, 14.5 mm to the end edge) and the e2e gap stretches
  **50 → 82.5 mm**.
* Depth **25.400 mm** (band width constant; the 18 mm figure was a carry-over).

## The display

| | |
|---|---|
| Part | ESP32-2432S028 "Cheap Yellow Display" |
| Module | 85.91 across the yellow ears (85 × 50 board) |
| Glass | 68.58 wide |
| Active area | 58.22 × 43.76 |
| Window cutout | 59.2 × 44.8 (0.5 clearance per side) |
| Touch | resistive, an extra input channel |
| Radios | WiFi + BT on board; LoRa is a separate module |
| Board, across the ears | **85.91 × 50.00** (datasheet 86 × 50; the acrylic case in the listing is 85) |

The CYD is the **PPU node** as well as the screen (see docs/06): scanout over
SPI, no PSRAM, so the active window stays reduced and line buffers stream.

### What the module actually takes up (measured, not assumed)

The glass is centred on the board — measured off the supplied photograph at
0.14 mm, which is inside the antialiasing — so the board is centred on the
window: **x −42.95 … 42.95, y −23.50 … 26.50**. That is 2.09 to the top wall and
5.09 to the bottom, and it clears the d-pad by 6.95 and the ABXY cluster by 2.15.
The module itself therefore fits, and the window lands on the glass with
4.69 / 1.73 to spare.

Orientation is the photograph's own: the board goes on **unrotated**, antenna
strip on the **left**, ribbon on the right. The glass is centred on the board to
0.14 mm, so nothing about the display asks for a 180° turn — and a turn reads,
correctly, as a screen that is upside down.

The board edge at ±42.96 is the line face furniture may not cross. The module has
four mounting holes, one at each corner: the photo puts their centres 3.79 mm in from
both edges, at (±39.2, ±20.3), and the plate registers on them, so nothing else comes
within 2.0 mm of a hole edge for the screw head to seat.

The knob is **Ø19 and fixed** — it is bought. That is what sets the face width: no
width is solved, not chosen. Inboard of the cluster there is nothing but the module
(edge at 42.96); below it is the palm heel, and only 12 mm of band, which cannot hold a
Ø19 knob at any width; above it the cap curves in faster than the cluster falls away.
Outboard, on the button line, is the one place left. At **213.6** the knob sits at
(±93.85, 0.0): 1.55 to the inner wall, 1.52 to the nearest button, 2.16 for the 17.7
body. Both limits are active at once, so 213.6 is a minimum, not a round-up. The
number grew from 206.0 when the donor diamond was corrected to its measured 22 c/c
vertical by 28 c/c horizontal: the wider diamond moves the A bore 2.3 further out
and the knob follows it. The encoder is a Bourns PEC11R (body 12.5 × 12.5 × 6.5, bushing M7 × 0.5
Ø7.1, shaft Ø6.0, washer Ø12.0 × 0.5, nut 10 A/F × 2.0); the plate needs only the M7
hole, with washer and nut proud under the knob. The body's 13.6 window clears the board
by 38.16.

The speakers now fit: out to (±50.0, +17.5) with no vertical move at all, clear of the glass by 10.71, of the
board edge by 2.05, of the wall by 3.09 and of the ABXY cluster by 2.64. `fit_failures` is
empty; the numbers are scored in `out/cyd_fit.pdf`.

## Face controls (measured off the donor, not assumed)

| Feature | Value |
|---|---|
| D-pad cross | 23.25 overall, 7.35 arms |
| ABXY | squished diamond — X↔B 22, Y↔A 28, perimeter c2c ≈ 18, Ø 10.36 |
| START / SELECT | soft rubber forward-slash pills, 9.5 × 4.0, 3.4 thick |
| Select↔Start spacing | 10.5 (center section 25.0) |
| Speakers | ×2, vertical pill **10 wide × 15 tall, R5 ends, 3.5 thick** |
| Battery | 65 × 35 × 10 |

Speaker grilles are GBA heritage: diagonal slot pairs at ±40°, slot width 1.3,
clipped to the speaker silhouette so the cluster reads as a pill, not a grid.

## The shell

**14 gauge (0.075") 304 stainless, #4 finish**, roughed by hand and finished in
olive drab CARC — the "issued equipment" look, not a consumer gloss.

Construction, in the user's own terms:

1. **The face is the nexus** — flat, carries the window, D-pad, ABXY, pills.
2. **One press bend only**: the top edge, where face meets band. Everything
   else is a pull, not a fold.
3. **The band wraps the perimeter** — pulled around the R30.5 ends into place
   by a mechanism not yet specified (out of scope at mockup stage). Because it
   is pulled rather than pressed, the run/arc junctions are curves, so the
   shoulder slots may straddle them exactly as the donor's buttons do.
4. **Asymmetric overlap** — the band runs ~1" past the radius on the left and
   the remainder attaches on the right: repairability plus a smaller laser
   footprint.
5. **Mid-frame is the real chassis**; PCBs, standoffs and rails hang off it.
   Back panel is a separate screwed piece.

Perimeter math for the flat: `2×114.5 + 2×π×30.5 = 420.64` outer. The neutral
axis (R − T/2 = 29.55) is **414.65**, and rev J/K's 416.8 band is that plus
2.15 forming allowance. The 1.92 mm per side the band gives up against the
outer profile is the **weld V valley** — see docs/21 §1. Earlier 424.47 figure
was wrong (arc counted at R + T/2 against an R30.5 envelope).

### Joining

Silver-based low-temperature solder with phosphoric-acid flux: abrade, flux,
pretin both faces, bend, then a valley rather than a butt joint — the seam runs
around the rounded ends and the bottom edge; the top edge is the bend. Heat
from an oven or hot-air station. (Thread `60d3d18a`.)

### Penetrations

Two bulkhead SMA: one for LoRa, one for WiFi/BT. Fabrication is laser cut +
brake press (Safan e-100T), so there is no need to design for flat-pack
simplicity — compound geometry is acceptable.

## Why this matters to the software

* 213.6 × 61 with a 68.58 glass means the **active screen is 58.22 wide** — a
  240×320 panel lying landscape, so the engine's 320×240 canvas maps 1:1 in
  pixels, not in millimetres.
* The CYD has no PSRAM: memory budgets in docs/06 are device budgets, not
  desktop ones.
* The shell is steel: **RF does not pass**. Every radio needs its bulkhead SMA,
  which is why the antenna decision is mechanical, not electrical.

## The cartridge bay

The bay is in the **bottom edge**.  That is not a preference: the top edge is the
only press bend in the shell — the face folds into the band there — and it carries
the top panel (USB-C, START, SELECT, power).  Cutting a 56.9 mm opening through a
fold and a control strip removes both.  The bottom edge is flat band, so the bay is
a laser cut, and the band flat in `hardware/out/band_flat.dxf` carries it at the
midpoint of the blank, with the bend at the far end.

The cartridge is ours, not a donor's:

| | |
|---|---|
| shell | 56.6 × 47.2 × 7.65, board 53.5 × 44.2 × 2.0 |
| contacts | 12 pads, 2.0 × 2.2, 2.54 pitch, straddling the leading edge |
| opening | 56.9 × 8.05 through the bottom edge, centred, 28.8 to the end radius |
| travel | 13.0 in, 34.2 out, socket plane y = −17.5 |
| cart z | 12.800 – 20.450, behind the motherboard, 3.05 under the back panel |
| contact | 12-way sprung block, 2.5 mm nominal stroke, y −17.5 … −11.5 |

Pins press on the **plated end** of the board, along the insertion axis — a PCB
edge is already a 90° surface off the board, so there is no ramp and no wedge
multiplier.  The block mounts to the mid-frame and comes back to the motherboard on
an FFC.  Numbers here are generated by `hardware/pcb_arch.py`; `docs/21` is the
generated copy — change the code, not the prose.
