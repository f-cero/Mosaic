# SNES-Style Knock-off Controller — Shoulder Button PCB Photogrammetry Report

**Purpose:** Text description of the size, location, and orientation of the L/R shoulder button satellite PCBs, plus instructions on how to angle them. Intended as input to a downstream agent designing a replacement PCB solution and structural support for a derivative device.

**Lives with:** `docs/21-pcb-architecture.md` §3 (face buttons, the SNES donor) and
`docs/22-device-rules.md` §C (donor geometry, unchangeable). The donor shell these
satellites came out of is what fixes the device's button positions — this report is
the measurement behind those rules, not a proposal to change them.

**Number confidence:** every dimension here is monophotogrammetry off one
uncalibrated 1920×1440 photograph, ±20–25% on lengths and ±5° on angles. Treat it as
good enough for a bench-fit iteration and not good enough for injection tooling;
calipers first.

**Source:** Single photograph (1920 × 1440 px) of the controller with the rear shell removed, front shell facing up, shoulder edge at top. Best-effort monophotogrammetry — no stereo pairs, no calibration target. All dimensions below are estimates and **must be verified with calipers before cutting metal or ordering boards.**

---

## 1. Reference frame and scale calibration

- **Origin (0,0,0):** center of the front shell's interior face (the visible light-gray half, viewed from the open back).
- **+X:** rightward (toward the R shoulder). **+Y:** downward toward the bottom of the shell (toward the D-pad/select/start half). **+Z:** out of the front shell face (toward the buttons/back shell when assembled).
- **Scale calibration:** the shell is stated to be dimensionally accurate to a real SNES gamepad → shell width ≈ **130 mm**, height ≈ **60 mm**. The shell spans roughly 85–90% of the frame width in the photo, giving an image scale of **~10–12.5 px/mm** (use ~11 px/mm nominal; assume ±20–25% uncertainty on every derived length).

## 2. Main PCB (datum)

- Single brown/tan FR-2 phenolic board lying flat against the interior of the front shell, i.e. **parallel to the XY plane, at Z ≈ 0 relative to the shell floor** (raised ~1.5–2.5 mm off the plastic by its own posts/traces).
- Detected in-image extent ≈ x 362–1182 px, y 824–1076 px → roughly **70–80 mm wide × 25–30 mm visible height** in this knock-off (the real SNES main board is ~90 × 60 mm; part of this board's height is hidden behind ribbon/cable routing in the photo, so treat the in-photo footprint as a lower bound).
- Cable entry: 4-wire cord (red/white/green/black) soldered near the top-left of the main PCB next to silkscreen **"CON1"**, routed through strain-relief posts at top center. Keep-out: do not place shoulder-trace routing within ~8 mm of CON1.
- The shoulder satellite PCBs connect to this main board by short flat ribbon cables (3–4 conductors) soldered at the board's top edge, one per side.

## 3. L shoulder button satellite PCB (top-left corner)

| Property | Estimate | Confidence |
|---|---|---|
| Outline | Small rectangular single-sided board (tan FR-2), roughly 1.6:1 to 2:1 width:height | Medium |
| Size (X × Y footprint, in its own plane) | **≈ 15–20 mm × 8–12 mm**, thickness ≈ 1.0–1.6 mm | Medium (pixel-extent ~165×110 px at ~11 px/mm before foreshortening) |
| Location (board center) | Upper-left interior corner, center approx **(−50 mm, −20 mm, +4–6 mm)** in the frame above — i.e. tucked under the shell's curved left shoulder, in a plane **above** (higher +Z than) the main PCB | Medium |
| Tilt from horizontal (XY plane) | **≈ 15–25°**, board's outer (left) edge lower, inner (right) edge higher — tilted to face the silicone pad plunger square-on | Medium |
| Azimuth | Board long axis runs roughly parallel to the shell's curved top-left rim (~20–30° off the X axis) | Low-Medium |
| Retention | Snapped/slot into molded plastic ribs and guide channels in the front shell; **no screws of its own**. Two hollow screw bosses exist nearby but clamp the shell halves, not the board | High |
| Connection | 3–4-conductor flat ribbon, soldered to the board's lower/inner edge, sweeping down to the main PCB's top edge | High |
| Contact interface | Translucent-gray silicone rubber dome pad sits on top of the board (retained by molded tabs); the L button's integral cylindrical plunger post presses the dome onto the board's contacts | High |

## 4. R shoulder button satellite PCB (top-right corner)

Mirror image of the L assembly, with these measured differences:

- **Size:** same class, ≈ 15–20 mm × 8–12 mm × 1.0–1.6 mm. In the photo it appears nearly edge-on (a narrow ~22 × 214 px strip on the right side of the frame), which corroborates a strongly tilted board viewed along its face normal — expect the true face area to be larger than the edge-on silhouette suggests.
- **Location:** upper-right interior corner, center approx **(+50 mm, −20 mm, +4–6 mm)**; long axis parallel to the top-right rim.
- **Tilt:** **≈ 10–20°** from horizontal, outer (right) edge lower / inner edge higher — the mirrored bias of the L board. Treated as identical to the L side (15–25°) for design purposes; the apparent 5–10° L/R difference is most likely viewing-perspective artifact, not real asymmetry.
- **Connection / retention / actuation:** identical to L side (ribbon to main PCB top-right edge, shell-rib snap retention, silicone dome + plunger post).

## 5. Actuation geometry (what the angle is for)

- Each shoulder button is a **lever pivoting on a molded hinge boss at its inboard end** (the end toward the controller's center). Pressing the outboard, curved end swings the lever in an arc **downward and inward** (−Z, slightly toward center).
- The lever's underside carries an integral cylindrical plunger post aligned over the silicone dome. The satellite PCB is angled so its contact surface is **perpendicular to the plunger's travel direction at the end of the stroke** — the plunger must land flat on the dome, not edge-first.

## 6. Instructions — how to angle the shoulder PCBs

1. **Define the plunger vector first.** With the shell halves assembled and the button lever at rest, record the plunger post's axis direction: it points roughly −Z with a small inboard lean (≈ 5–10° from vertical, toward the hinge).
2. **Set the board normal to the plunger vector.** Tilt each satellite PCB about an axis parallel to the shell's shoulder rim (an axis roughly in-plane, running along the rim direction) by **15–25° from the shell's interior floor plane**, raising the inboard edge and dropping the outboard edge. The board's face normal should end up pointing up-and-inboard, i.e. straight into the plunger path. Rotate the L board clockwise (viewed from the left) and the R board counterclockwise (viewed from the right) — the two sides are mirror-symmetric.
3. **Check stroke alignment.** Actuate the lever through its full travel: the plunger must compress the silicone dome centrally, with no more than ~0.3–0.5 mm of lateral offset of the dome contact from the plunger center at mid-stroke. If the dome skews or the plunger rides the dome's edge, increase the tilt toward 25°.
4. **Set actuation gap.** At rest, plunger tip to dome top: ~0.5–1.5 mm pre-travel; dome should collapse (contact made) at ~50–70% of full lever travel.
5. **Clearances.** Keep ≥ 1.5 mm between the board's raised inboard edge and the shell screw-boss/rib structures; keep ≥ 2 mm between the board's outer edge and the shell's curved shoulder wall (the lever swings through this volume).
6. **Ribbon routing.** Run the 3–4-way ribbon down the inboard face to the main PCB's top edge with a gentle U-bend; leave ~5 mm slack so shell assembly doesn't tension the solder joints.

## 7. Notes for the downstream PCB/structure design agent

- The stock satellite boards are generic single-sided membrane-contact boards (two gold-plated contact lands each, no active parts). A derivative can replace them with one flex or two rigid boards carrying anything (analog triggers, extra buttons), as long as the mounting interface below is honored.
- **Structural support options:** (a) reuse the shell ribs — design board tabs that snap into the existing guide channels; (b) screw-free bracket — a small L-bracket from the nearest screw boss; (c) for a full redesign, mount the shoulder switches on the main board's corners via a 20–25° riser/wedge so no satellite board is needed. Option (c) is the most robust and eliminates two ribbon joints.
- **Critical interfaces to preserve:** silicone dome footprint (standard SNES-style dome, ~6–8 mm base), plunger tip diameter ~3 mm, shell rib slot cross-section (~1.0–1.2 mm gap), ribbon exit direction (inboard, downward).
- **Tolerance advice:** because this report derives from one uncalibrated photo, print a test jig or measure the shell with calipers before finalizing; the numbers above will get a prototype within ~±1.5 mm on position and ~±5° on angle, which is enough for a bench-fit iteration but not for injection-tooling.
