# 22 — The device, as ordered

Binding rules for the Esper shell, PCB and mechanical model, extracted from the
four source sessions that specified it (`7d4f85b3`, `aa0366db`, `1698741b`,
`c9fa53df`) plus the rulings given in the master session (`4abbf45e`).

**This file is the intent. `20-device-shell.md` and `21-pcb-architecture.md` are
the current numbers.** Where a number here disagrees with those, the number in
this file wins only if it is marked *fixed* — fixed means the user set it and no
fit failure may override it. Where this file is silent, the model files govern.

Read this before moving anything. A change that violates a rule here is a
regression no matter how well it scores in `fit_checks`.

---

## A · What the device is

**A1 — One handheld, integrated gamepad.** D-pad, four face buttons, two
shoulder buttons, top-mounted start/select, and **two rotary encoders in place of
analog sticks.** Not a dock, not a module stack, not a phone grip. `[4abb]`

**A2 — The encoders are the only quasi-analog input.** Discrete steps, no sticks.
A gyro is a maybe, and only with a bulletproof anti-drift scheme: *"I will NOT
ship a drifting device."* `[4abb]`

**A3 — The console is DIY, the cart is the product.** The console must be
turnkey from parts anyone can buy; the ecosystem defines a standard rather than a
vendor. Carts must be profitable for the person making the game — target **$40
retail, 30 % margin, packaging included.** `[4abb]`

**A4 — The hardware split stays modular.** Which chip does audio, video, IO or
networking is the assembler's decision, not ours. Nothing in the design may
assume the reference P4+CYD pairing. `[4abb, D1]`

**A5 — No Nintendo IP in the design language.** Function may be equivalent;
appearance and naming must not be. `[7d4f]`

**A6 — The standard defines the boards; the enclosure is the builder's.** The
sheet-metal shell is a **showpiece**: the owner's personal device, a stylized
demonstration of the fact that Esper is customizable, not the product form. The
device that ships will most likely be a **3D-printed plastic shell with on-PCB
antennas.** A printed, milled or hand-formed enclosure must hold the same PCBs,
so no mechanical requirement may depend on the metal being present. `[aa03, 4abb]`

## B · Shell: the stainless wrap

**B1 — 304 stainless, 14 ga — 0.075 in nominal (1.905 mm),** roughed and finished
to read as issue kit: olive drab CARC. Military, not skeuomorphic-retro. It is
also the reason the plate is 1.905 thick: that is the sheet, not a chosen wall.
`[7d4f, 4abb]`

**B2 — SNES ergonomics, stretched not re-proportioned.** The donor's end contour
is kept (`R ≈ 30.5` at 61 mm tall); the middle is widened to add screen, knobs and
speakers. `[7d4f]`

**B3 — Exactly one bend: the top edge.** Face, top IO panel and wrap strip are one
continuous surface; the strip is pulled around and secured with screws. No five-
sided tube, no rolled bends, no hinge. `[7d4f]`

**B4 — The wrap strip is asymmetric and exact.** ~1 in of flat past the *left*
radius, remainder on the right; no overlap, no trimming in place. It exists for
assembly/service order and sheet yield. `[7d4f]`

**B5 — The face sits above the outer band, and the band is short.** The perimeter
leaves a V valley at the face/band junction for welding — the band is *smaller*
than the face perimeter, and the gap is not clearance for anything. `[4abb]`

**B6 — The mid-frame is the chassis.** It locates and rigidifies the boards; it is
not a spacer. Hollows in it for batteries are the *intended* use. `[4abb]`

**B7 — Back panel is separate and screwed.** `[7d4f]`

**B8 — Height is fixed at 61 mm; width is the free variable.** The control
envelope rules the height. To make something fit, widen — there is no rule that
says the device stays under any particular width. `[7d4f, 4abb]`

**B9 — Nothing thinner than the thickest SMD,** with allowance for builder
variance in part choice. Provenance is ambiguous and is left as such: the ruling
was written about the **3D-printed cartridge shell**, and may also have covered
the separation layer and the mid-frame. It binds the cart without question; for
the two internal layers it is applied as good practice, not as an order. `[4abb]`

## C · Controls (donor geometry, unchangeable)

**C1 — Buttons are harvested SNES-replica membranes and caps.** The PCB contact
height above the front face must match the donor controller's, or the membrane
does not travel correctly. `[4abb]`

**C2 — Face button geometry is the donor's:** squished diamond, X–B ≈ 22 mm c/c
vertical, Y–A ≈ 28 mm c/c horizontal, ~18 mm perimeter c/c. Do not "fix" it. `[7d4f]`

**C3 — Shoulders: 32 mm long, 50 mm apart edge-to-edge on the donor, position
fixed.** In our wider body the gap is `50 + (W − 143)`. `[7d4f]`

**C4 — Start/select are the donor's two soft rubber slashes** (11 × 3.5 mm, 25 mm
left-right, 8 mm top-bottom → fixed angle), on the **top panel, next to the R
shoulder.** Size, arrangement and spacing unchanged. The move is deliberate
provocation, not a space fix: taking start/select out of the thumb's resting
paradigm is meant to push both builders and games toward the encoder's own push
button. `[7d4f, 4abb]`

**C5 — The D-pad is a cross, cut as one piece.** A square with notches is wrong. `[4abb]`

**C6 — Rear paddles** where the middle and ring fingers rest, as on a Steam Deck. `[4abb]`

**C7 — Only the clusters move.** Every control sits at its donor position relative
to its own cluster; the *only* permitted change is the distance between the two
clusters. `[7d4f]`

**C8 — Encoders are deep.** Body is 15 mm+ before the knob: the encoder mounts to
the rear plate and passes through the mid-frame, separation layer and face. A
snap-off daughter board on headers, or through-hole pins the builder solders at
final assembly, are both acceptable. `[4abb]`

**C9 — The top panel with the shoulders is its own PCB** (daughter board) with a
cheap, easy connector to the motherboard. `[4abb]`

## D · The display module

**D1 — The CYD is the display, and the buyer's board is the authority.** Model the
revision in hand (silkscreen, port count, antenna end) — not the datasheet's
generic one. `[4abb]`

**D2 — The board's four corner mounting holes are the position reference.**
They sit at the board corners (measured 3.79 mm inset from both edges), and each
needs **2 mm of seat clearance**. They do not pass through the WiFi module or the
USB-C connector. `[4abb, fixed]`

**D3 — Orientation: black WiFi antenna strip on the LEFT.** The naive render was
180° out. `[4abb, fixed]`

**D4 — Glass is 68.58 mm wide.** Active area 58.22 × 43.76, board 85.91 × 48.23. `[7d4f]`

**D5 — The module is a 1:1 footprint in plan,** scaled from the photo to the
measured board, and nothing may overlap it. `[4abb]`

**D6 — Touch is resistive and expects calibration.** It is deliberately the
laziest possible keyboard, and is wanted for internationalization. `[1698, aa03]`

## E · Speakers

### Note — audio chain as of 2026-12-17 (spec, not an owner rule)

The amplifier is filterless Class-D and always on: PCM5102A + PAM8406, one I2S
endpoint, headphone jack off the same output (`docs/24-esper-hardware-spec.md` §8).
Quiescent ~3-5 mA, no shutdown pin. Speaker impedance at the amp's output filter is
still open — the spec sizes for 4 ohm, the bench rig carries 8 ohm 1 W modules.
E1-E3 above govern where the speakers go and how they are grilled; they are
unchanged by the amplifier change.

**E1 — Two 15 × 10 × 3.5 mm, pill radius 5 mm.** They are shallow; depth is not a
constraint and must not be treated as one. `[7d4f, 4abb]`

**E2 — Top of the face, either side of the screen, symmetric about centre.** When
something obstructs them the move is **out first, down only if out cannot work**,
and only as far as the obstruction requires. Relocation is not a fit fix. `[4abb, fixed]`

**E3 — Grilles are GBA heritage:** diagonal pill slots, clipped to the speaker's
pill outline. Slots may extend past the speaker but are silhouetted to its shape. `[7d4f]`

## F · Encoders and knobs

**F1 — Ø19 knobs are bought and set.** Non-negotiable. They are not to be turned
down, knurled smaller, or replaced with Ø13. `[4abb, fixed]`

**F2 — Knob is ~15 mm tall; the encoder is Bourns PEC11R-class** — body
12.5 × 12.5 × 6.5, M7 × 0.5 bushing 7.5 long, Ø6.0 shaft, Ø12.0 washer, 10 A/F nut.
Use the real datasheet, not a recollection of it. `[7d4f, 4abb]`

**F3 — The knob must be thumb-reachable** — thumbstick class, worked by the thumb
while gripping. The palm heel and the low wing below the clusters are not knob
locations; a knob there cannot be turned in play. `[4abb, fixed]`

**F4 — If it does not fit, the device gets wider.** The one forbidden fix is
making the knob smaller. `[4abb, fixed]`

## G · Cartridge and connector

**G1 — Landscape, Game Boy-ish, flush inside the 61 mm body,** ~8 mm thick,
sized to hold a thick PCB plus its parts and a legible label. `[4abb]`

**G2 — Thick PCB fingers, pogo pins in the console.** The pins act in line with
insertion: the cart presents a 90° face so pins are not ramped or sheared. `[4abb]`

**G3 — The cart is clamped by the shell front and back against the connector** —
friction plus contact force. No special hardware, no keyed shell, on the cart. `[4abb]`

**G4 — The console connector comes from the PCB house catalogue:** right angle,
at least as many contacts as the cart, in stock for production. Not random parts
found on the web. `[4abb]`

**G5 — Staggered finger lengths:** ground longest (first make, last break), data
next, VCC/PWR shortest. `[4abb]`

**G6 — Burn pads on top of the cart PCB, fingers on the bottom,** reachable only
with the cart open; the same programming tool serves the $20 cart. `[4abb]`

**G7 — The cart shell is 3D printable, zero infill, 2 mm walls, minimal supports.**
Front interlocks into the rear. No tooling, no assembly house, no cost floor.
Cart art is the focal point. `[4abb, fixed]`

**G8 — Bank switching by chip select; up to 8 NAND sites on the cart PCB.** Support
up to 8 Gbit for anyone who wants it; nominal game target 64 MB. `[4abb]`

**G9 — The cart sits inside the back panel:** its envelope loses the rear panel
thickness. `[4abb]`

## H · Power, IO, radios

**H1 — Batteries are the common JST type, 1000/2000/3000 mAh, one or two,
mismatched capacity tolerated.** They live behind the D-pad and the face buttons,
one at each end. `[4abb, fixed]`

**H2 — P-FET the batteries:** hot swap is a feature. PH 2.0 mm lead for the large
pack. `[4abb]`

**H3 — 7 h under load, with a charging path sized for high draw.**
Battery state and level are read by firmware and passed to the game. `[4abb]`

**H4 — USB-C is centred in the top panel** and must give access to the P4's SD card. `[4abb, fixed]`

**H5 — SD slot: the P4's is on its bottom edge;** the console's own slot component
sits on the face of the motherboard PCB, beside the cartridge slot, reachable
without dismantling the device. `[4abb]`

**H6 — Radios: the motherboard carries P4 + SX1262 + WiFi module with IPEX
pigtails, so either antenna route is a build choice.** The steel showpiece runs
two SMA bulkheads through the shell, one per radio. The shipping device uses
**on-PCB antennas**, so the board must reserve their keep-out and a plastic shell
must leave them unobstructed. A hopeful housing gap is not a radio solution
either way. `[7d4f, 4abb]`

**H7 — A power switch exists, but "off" is sleep** — the device is never fully
offline, because the social layer depends on it. `Home` is on the expander, not
the power switch, and minimises the running game. `[7d4f, 4abb]`

**H8 — MCP23017 is the chosen IO expander** and is specified on the board. `[4abb]`

## I · How to work on this device

**I1 — Real dimensions or nothing.** No assumed parts, no invented mounting
holes, no conservative guess presented as a measurement. Anything unverified is
labelled unverified. `[4abb]`

**I2 — Minimum movement.** One feature, one axis, one stated physical reason.
Relocating a component is a redesign, not a fit fix. `[4abb, fixed]`

**I3 — Answer with a number and a drawing.** Coordinates, clearances, and a 1:1
view beat prose every time. `[4abb]`

**I4 — Verify in the 1:1 plan against the photo-scaled module, and score every
clearance** before calling anything a fit. Zero unnumbered claims. `[4abb]`

**I5 — D3 is out of scope.** It exists in the model; don't raise it, don't argue
about it. `[4abb, fixed]`

**I6 — Print at 1:1 on Letter** when the question is how the device feels. `[7d4f]`

---

## Regressions this file exists to prevent

| What went wrong | Rule that forbids it |
|---|---|
| Ø19 knobs "solved" by shrinking to Ø13 | F1, F4 |
| Knobs placed on the palm heel | F3 |
| Speakers moved ~35 mm down to clear a hole that did not exist | E2, I2 |
| Speakers moved out asymmetrically | E2 |
| CYD modelled upside down | D3 |
| Mounting holes drawn through the WiFi module and USB-C | D2, I1 |
| D3 argued about across three turns | I5 |
| Welding valley treated as clearance | B5 |
| Cart width driven by a render instead of the parts | B8, I1 |
| 18 ga quoted for 0.075 in sheet | B1 |
| Metal shell treated as the product form | A6 |
| "Fits" claimed without a scored clearance | I4 |

## Provenance

`7d4f85b3` — shell, donor geometry, speakers, knobs, top panel (Nov 2026)
`aa0366db` — form factor, harvesting the donor, enclosure freedom (Nov 2026)
`1698741b` — the CYD in hand, revision quirks, resistive touch (Nov 2026)
`c9fa53df` — console concept, board split, radios (Nov 2026)
`4abbf45e` — master session; every ruling marked *fixed* above (Dec 2026)
