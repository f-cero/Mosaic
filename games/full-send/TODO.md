# Full Send — TODO

Atomic items. `PLAT-###` items live in the root [`TODO.md`](../../TODO.md).

**Direction (2026-12-22):** this is **the game QFA was meant for.** 160×120
rendered and 2× upscaled is legitimate here because a chase-cam road at speed
wants chunky pixels and the frame budget is spent on distance and opponents.
Pseudo-3D comes from an affine ground plane plus **billboard sprites and SVG-
sourced art at multiple angles** — polygons are reserved for the road and terrain,
not for cars. A `QFA-JUSTIFICATION.md` ships with the cart (PLAT-002).

## P0 · Prove the road

- **FS-001** `qfa=0` at 320×240, like every cart; the chunky look is art
  direction (`QUALITY.md` Rule 1). No test build ships. If the frame budget ever
  forces a resolution question, the answer is fewer opponents, not half-res.
- **FS-002** Affine ground plane, per-scanline, horizon at 1/3 height, 60 fps.
  Depends on PLAT-014-adjacent work; measure at 160×120. *Done:* a straight road
  that reads as a road in a still frame.
- **FS-003** Billboard spríte for one car at 8 pre-rendered angles, scaled by
  depth. *Done:* it turns convincingly at 60 fps.
- **FS-004** SVG → raster pipeline for car bodies, so a new livery is a file, not
  a redraw. Depends on PLAT-029.
- **FS-005** Depth scaling without exhausting the 16 shared affine matrices.
  Depends on PLAT-014. *Done:* 7 opponents on screen.

## P1 · Make it drive

- **FS-006** Feel: grip, drift, braking, collision. One kart, one track, and a
  lap that is fun before anything else is built.
- **FS-007** Engine note from RPM via a pitch-tracked synth instrument. Depends
  on PLAT-037. Cheapest thing here; biggest perceived quality jump.
- **FS-008** Surface constants (road / water / air) read from the level record.
- **FS-009** Camera: chase with speed-based lag; no motion sickness at 320 km/h.
- **FS-010** Lap timing, ghost of your own best lap.
- **FS-011** Second vehicle family (Formula-class) on the same track, measurably
  different to drive.

## P2 · The ladder

- **FS-012** 4 tracks across 3 vehicle families; Campaign A act 1.
- **FS-013** Licences, prize money, repair costs, bankruptcy soft-fail.
- **FS-014** Campaign B: heat level changing routes and pursuit pressure.
- **FS-015** Crime events: delivery run, car theft, pursuit finish.
- **FS-016** Save: garage, licences, heat. Depends on PLAT-031.
- **FS-017** Rating: **Yellow** once PLAT-032 lands.
- **FS-018** Rename Campaign B. "Live Fast and Do Coke" is a brand-collision
  risk, not a censorship worry — decide the shipping title before marketing.
- **FS-019** Split-screen: decide **build or formally decline**, with a record.
  Two affine planes probably don't fit; declining is a legitimate answer.

## P3 · Later

- **FS-020** Online races, 4 racers. Blocked on PLAT-038. Lowest-risk netcode in
  the batch: 10 Hz, no hit adjudication.
- **FS-021** 32 tracks, 6 families, both campaigns complete.
