# ESPER — Graphics System Specification

**Document type:** Graphics-system design brief. Device material (§9–§11) is *context*, included only because panel choice, power, chip count, radio certification and enclosure size are consequences of the renderer's memory and cycle budget.
**Revision:** 4.1 — 2026-12-17 (audio topology revised; `docs/hardware/audio-handoff-2026-12-17.md`)
**Status:** Release candidate. Graphics architecture closed. §8 revised 2026-12-17 to the single-DAC audio island. Two decisions remain open (§15 Q1, Q2) and neither blocks schematic capture.
**Supersedes:** rev 3.0 (band rendering, two-chip), rev 2.0 (PPU-32, single P4), rev 1.x (PPU-16)
**Owner:** f-cero

**Companion documents (consolidated 2026-12-17):** `docs/27-breadboard-build.md` — the bench rig, sheet by sheet · `docs/26-shoulder-pcb.md` — donor shoulder satellites, measured · `docs/25-cyd-display-profiles.md` — CYD variants A–H and the flash-time probe · `docs/hardware/` — drawing set, geometric checks, audio handoff.

**Related repositories:** `f-cero/Mosaic` — engine, cart format, **and the authority for the PPU feature set**. `f-cero/Midicore` — synth. `f-cero/ESP-PPU` is **superseded**; retained only as a reference implementation of the 2D base plane.

---

## 0. How to use this document

The subject is a **renderer**. Everything else here exists to answer four questions the renderer forces:

| Question | Section |
|---|---|
| How much SRAM does it need, and does that fit one chip? | §2 |
| How many cycles per pixel can we afford, and what features does that buy? | §4 |
| What does it cost in watts and millimetres? | §9–§10 |
| Can we legally ship it with a radio? | §11 |

Read §2 first. It is the only section that can invalidate the rest.

| Mark | Meaning |
|---|---|
| **[V]** | Verified against a source cited in §16, this session |
| **[C]** | Computed here; the arithmetic is shown |
| **[E]** | Engineering estimate — plausible, not measured |
| **[K]** | Settled platform knowledge, used as design precedent |

---

## 1. What the graphics system must do

### 1.1 The floor

| # | Requirement | Why it is a floor, not a wish |
|---|---|---|
| G1 | 320×240, **60 Hz locked**, RGB565 | 240p 1:1, no scaling, no shimmer |
| G2 | 2D: tiles, scroll, per-scanline register writes | The engine's baseline; every game uses it |
| G3 | Sprites with scale/rotate, priority, 4 semi-transparency modes | Inherited from PPU-16; non-negotiable |
| G4 | 4/8 bpp CLUT textures | The only way texture memory fits at all (§4.4) |
| G5 | Affine textured quads, Gouraud, fog, dither, mask | The 32-bit-era tier |
| G6 | Tear-free present at 60 Hz | A locked frame rate that tears is not locked |

### 1.2 The ceiling — and why 3D is a tier, not a feature

**3D is a tier-2 feature: added when the cycle budget proves it fits, not designed for up front.** That is the correct structure, because every kilobyte and every cycle the renderer takes is unavailable to the game, the OS and the Wi-Fi stack. §4 prices each tier; §2 decides chip count against tier 1 (2D + light affine). Tier 2 is purchasable, and §3 says exactly what it costs.

### 1.3 The lower limits, stated as numbers

| Quantity | Absolute floor | Comfortable | Above this = second chip |
|---|---|---|---|
| Shaded pixels/frame | 76,800 (1× screen) | 150,000 (2×) | 300,000 (3.9×) |
| Primitives/frame | 240 (one per scanline) | 750 quads | 1,250 quads |
| Renderer SRAM, excl. textures | ≈120 KB | ≈190 KB | ≈254 KB |
| Texture SRAM | 0 (all PSRAM, miss-bound) | 48 KB resident | 256 KB resident |
| Cycles/px | 10 (base plane) | 13–18 (tier 1) | 19–26 (tier 2) |

Below the floor it stops being the machine described. Above the comfortable column it is a different console.

---

## 2. Can one P4 run it? — the SRAM verdict

### 2.1 The number that changed

Rev 2.0 spent **307 KB on two framebuffers** — 48 % of the P4's 768 KB — then asked the VM, the OS, Wi-Fi and the synth to live in what remained:

| Consumer | Size |
|---|---|
| Framebuffer A + B (RGB565 320×240) | 307.2 KB |
| Mask plane + ordering table + quad arena | 61.7 KB |
| Manual texture cache + CLUT/OAM/rows | 131 KB |
| Synth bank | 66.5 KB |
| **Renderer + audio subtotal** | **566.4 KB** |
| Usable internal SRAM [E] | ≈640 KB |
| **Left for VM + game + OS + Wi-Fi + stacks** | **≈74 KB — not viable** |

Rev 2.0 did not fit. The fix is not a second chip; it is deleting the framebuffers.

### 2.2 The fix: scanline bands, not framebuffers

**The panel already contains a 320×240×16-bit framebuffer.** It is the ST7789's GRAM. Rendering a full frame into SRAM and then copying it does the same job twice.

**Decision: render in horizontal bands and push each band into panel GRAM as it completes. No SRAM framebuffer at all.**

| Band height | Bytes/band | Buffered | Total |
|---|---|---|---|
| 16 lines | 10,240 B | 3 | 30 KB |
| **32 lines** | **20,480 B** | **3** | **61.4 KB** |
| 64 lines | 40,960 B | 2 | 82 KB |

32-line bands, triple-buffered: **61.4 KB instead of 307.2 KB — a 245.8 KB saving from one decision.** Three buffers give one band rasterising, one in DMA flight, one waiting to present.

This is also what the era did. The hardware that inspired this design had no framebuffer either; it rendered scanlines into a line buffer and chased the beam [K]. We are restoring the original arrangement, and 32 lines is generous beside the 1–2 lines those machines had.

### 2.3 What band rendering costs

| Cost | Detail | Mitigation |
|---|---|---|
| Ordering table walked **once per band**, not per frame | 8 walks × 1,250 entries ≈ 10 k steps ≈ 0.1 M cycles | 1.5 % of budget |
| **Tear risk** — GRAM is single-buffered | A band must be written after the beam clears it and before the beam returns | Beam chasing off TE + line counter; 3-band pipeline (R15) |
| Renderer must start mid-frame | Binning happens once; raster is per-band by construction | already true of a scanline rasteriser |
| Static scenes | only changed bands are pushed | free win: menus cost near nothing |

One extra state machine is the entire implementation penalty.

### 2.4 Revised SRAM budget — single P4, band-rendered

| Consumer | Size | Note |
|---|---|---|
| Band buffers, 3 × 32 lines | 61.4 KB | replaces both framebuffers |
| Mask plane (1 bpp, full screen) | 9.6 KB | |
| Ordering table (1,024 × 4 B) | 4.1 KB | |
| Quad / OT arena | 48 KB | ~1,250 quads |
| Hot texture pool (SRAM-resident tilesets) | 48 KB | §2.5 |
| CLUT (16 pages × 256 × 2 B) | 8 KB | pinned hot, never misses |
| OAM + row descriptors | 8 KB | |
| MIDI synth bank | 66.5 KB | full GM bank [V] |
| **Subtotal** | **253.6 KB** | **39.6 % of the ≈640 KB budget** |
| **Left for VM + game + OS + Wi-Fi + stacks** | **≈386 KB** | **viable** |

### 2.5 Where textures live, and the PSRAM trap

Textures are 4 bpp / 8 bpp CLUT, PSRAM-resident, with **48 KB of the hottest tileset held in SRAM**.

| Format | 256×256 page | Why |
|---|---|---|
| **4 bpp CLUT (16 colours)** | 8 KB | the workhorse — 8× less traffic than RGB565 |
| **8 bpp CLUT (256 colours)** | 16 KB | gradients, translucent ramps |
| RGB565 direct | 128 KB | sparingly: title art, FMV frames |

**The trap, verified this session [V]:** on the P4, *"External RAM uses the same cache region as the external flash."* PSRAM traffic and the renderer's own code compete for one cache. A rasteriser streaming textures from PSRAM evicts its own inner loops; the guide warns explicitly that large external accesses can *"push out cached flash."*

Three consequences, all normative:

1. **The raster inner loop and the texture-cache fill routine live in IRAM.** Non-negotiable.
2. **48 KB of tileset is pinned in SRAM**, so the most-drawn textures never touch PSRAM. A 2D game's tile atlas is typically 16–32 KB, so this covers the common case entirely.
3. **3.9× overdraw with PSRAM textures is the worst case, not the target.** Content inside the SRAM pool runs at the pure-cycle rate.

### 2.6 Verdict

| Configuration | Fits one P4? | Free for game/OS | Playtime (3,000 mAh) |
|---|---|---|---|
| **Tier 1** — 2D base plane + sprites + affine | **Yes, comfortably** | ≈386 KB | ~11 h |
| **Tier 1.5** — + quads at 150 k shaded px | **Yes** | ≈330 KB | ~9.5 h |
| **Tier 2** — 300 k px, 1,250 quads, + Wi-Fi + 16-voice synth | **Marginal** — ~0 KB headroom, renderer at 79 % of a core | ~0 KB | ~7.5 h |
| Tier 2 + ambition (z-buffer, perspective, 480p) | **No** | — | — |

**One P4 runs a guaranteed-60fps 2D machine with 3D as a measurable increment. It does not run a guaranteed-60fps 3D machine with a full OS and network stack on top.**

### 2.7 Why "just add more SRAM" does not exist

The P4's in-package PSRAM is not SRAM. It is cache-mediated external memory [V] that shares a cache with flash [V], and it can never satisfy `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`. Every kilobyte a framebuffer claims is a kilobyte the VM cannot have — which is exactly what makes the band decision worth 246 KB.
---

## 3. Chip topology — who runs the console, who runs the pixels

### 3.1 What "the modern console paradigm" actually demands

This is the requirement the console SoC has to satisfy, stated as behaviour rather than features:

| Demand | Consequence for silicon |
|---|---|
| A supervisor that can **suspend a running game** and restore it later | Preemptive RTOS + enough PSRAM for a state snapshot (~200–500 KB) |
| **Wi-Fi stays associated** while the game is suspended | The radio task must never be starved by the game |
| **Two cores minimum** | One core for game/VM, one for radio + supervisor. A single core cannot preempt a 60 Hz game for 20 ms of Wi-Fi without dropping frames |
| OTA update of a game and of the OS, independently | ≥8 MB flash, two app partitions |
| BLE for controllers and companion | BLE 5 radio |
| Audio, SD, I²C, USB in parallel | I²S, SDMMC/SPI, I²C, USB-OTG |

**This is a scheduling requirement, not a specification-sheet requirement.** It rules out single-core parts before any clock number is considered — which is the real reason the C6 and C5 are out.

### 3.2 Candidates

| Part | Cores / MHz | SRAM | PSRAM option | Radio | Parallel LCD | Buyable? | Verdict |
|---|---|---|---|---|---|---|---|
| **ESP32-S3** | **2 × 240** | 512 KB | **8 MB octal (R8)** | Wi-Fi + BLE 5 | i80 8–16 bit | **Yes** — `C2913202`, in stock | **Console — chosen** |
| ESP32-P4 | 2 × 400 | **768 KB** | 16 MB in-package | **none** | i80, DSI | 0 now, 2,000 ETA 2027-05-24 (§12.4) | **PPU — chosen** |
| ESP32-C6 | 1 × 160 | 512 KB | — | Wi-Fi 6 + 802.15.4 | no usable bus | yes | **Out** — single core, too slow to host an OS plus radio |
| ESP32-C5 | 1 × 240 | 384 KB | optional | Wi-Fi 6 dual-band | — | yes | **Out** — single core fails §3.1 outright |
| ESP32-C3 | 1 × 160 | 400 KB | — | Wi-Fi | — | yes | **Out** — single core, no PSRAM |
| ESP32-S31 | 2 × 320 | 512 KB | 250 MHz DDR | Wi-Fi 6 + BLE 5.4 | i80, RGB | **No** — 0 stock, devkit ETA 2027-05 [V] | **Out on availability, not merit** |
| ESP32-H2 | 1 × 96 | 320 KB | — | 802.15.4 only | — | yes | **Out** — no Wi-Fi |

### 3.3 Decision: S3 runs the console, P4 runs the renderer

| Role | Chip | Why this one |
|---|---|---|
| **Console** — VM, OS, supervisor, audio, SD, input, Wi-Fi/BLE | **ESP32-S3-WROOM-1-N16R8** | The only part that is *simultaneously* dual-core, PSRAM-capable at 8 MB, radio-bearing, and **in stock at the assembler**. 240 MHz × 2 with the radio pinned to core 1 is exactly the §3.1 shape |
| **PPU** — renderer, panel, bands | **ESP32-P4NRW16X** (v3.2) | 768 KB entirely for renderer state, i80, JPEG block for FMV, most fill rate. No radio needed, so having none costs nothing |
| **C6** | **deleted** | Its only job was to give the P4 a radio. The console chip has one. Deleting it also removes a load switch and its sleep current |

**On the "P4 got bumped from CPU to PPU" concern:** the swap is right, and it is not scope creep. The P4 is the only part with 768 KB of low-latency SRAM *and* a parallel panel bus *and* no radio — which makes it the natural PPU. The S3 is the only part that is dual-core *and* has a radio *and* can be bought. Each part is being used for what it uniquely is. Forcing either into the other role costs more money and produces a worse machine.

**The OS lives on the S3, and that is the correct place for it.** The renderer has a hard 16.6 ms deadline; the OS has soft ones. Putting the scheduler, the network stack and the game supervisor on the same die as the rasteriser is how you get a frame hitched every time the Wi-Fi stack garbage-collects.

### 3.4 The GPIO tax that makes the expanders mandatory

The R8 variants use **octal** PSRAM, which claims GPIO33–37 for the PSRAM interface [E — verify against the module datasheet at schematic capture]. That leaves roughly **20 usable GPIO** on the console chip, and the budget is:

| Function | Pins |
|---|---|
| Link to P4 (SPI: CLK, MOSI, MISO, CS, IRQ) | 5 |
| I²S to the two MAX98357A (BCLK, WS, DATA, shared) | 3 |
| microSD, 1-bit SDMMC | 3 |
| USB D−/D+ | 2 |
| I²C bus 0 — 2 × MCP23017, GT911, IMU, MAX17048 | 2 |
| PCNT — 2 encoders × 2 phases | 4 |
| Encoder push ×2, power button, lid | 3 |
| **Total** | **22** |

That is over budget by two pins *before* the seven button groups. **This is why the MCP23017s are not a convenience — they are load-bearing.** With them, 14 buttons arrive over 2 pins (shared I²C) plus 2 interrupt lines; without them the console chip runs out of GPIO. Two MCP23017s, `C47023`, $0.96 each.

### 3.5 The link

Console → PPU is a **register write stream**, which is the interface Mosaic's device/role model already defines. No new protocol is invented: the register model PPU-16 exposed over SPI is reused, with the P4 as the far end.

| Option | Throughput | Verdict |
|---|---|---|
| **SPI, console as master, 40 MHz** | ~5 MB/s of commands | **Chosen** — command traffic is kilobytes/frame |
| SDIO 4-bit | ~20 MB/s | reserved if tile uploads prove heavy |
| Parallel slave port | — | not needed; nothing bulk crosses |

**The critical property: pixels never cross the link.** The PPU owns its panel and its bands. If pixels crossed the link it would become the bottleneck it was on the CYD — the exact failure this architecture exists to escape.

---

## 4. The renderer

### 4.1 The primitive: a distorted quad

Four independently positioned screen-space corners, each carrying `(u, v)`, `(r, g, b)` and `z` — Saturn VDP1's model, not PS1's triangle [K].

| Why a quad | Consequence |
|---|---|
| One primitive covers sprites, tiles, billboards, walls, floors and "3D" | one code path, not four |
| No strip stitching, no shared-edge cracks | no vertex cache needed |
| 4 corners = 4 edge functions reused for both halves | setup stays ≈250 cycles |
| Mosaic's scene is node/role based, and nodes are rectangular | engine authoring maps 1:1 |

Degenerate quads (two coincident corners) give triangles. Lines are a separate cheap primitive for debug and are outside the budget.

### 4.2 The tier list, priced per tier

Costs are per drawn pixel, 16.16 fixed point throughout, **no floats anywhere in the pipeline**.

| Tier | Feature | Cycles/px | Cumulative | State |
|---|---|---|---|---|
| **0** | Base plane: tiles, scroll, per-scanline register writes | 10–15 | 10–15 | **Required** |
| **1** | + 4/8 bpp CLUT texturing, window/wrap/flip | +3 | 13–18 | **Required** |
| **1** | + 4 semi-transparency modes (B/2+F/2, B+F, B−F, B+F/4) | +2–3 | 15–21 | **Required** |
| **1** | + ordered 4×4 dither at write | +1 | 16–22 | **Required** |
| **1** | + set-mask / mask-test (1 bpp) | +1 | 17–23 | **Required** |
| **1** | + hardware mosaic (UV quantisation) | ~0 | 17–23 | **Required** — two instructions |
| **2** | + affine textured quad, Gouraud, vertex fog | +2–3 | 19–26 | **Desired** |
| **2** | + sprite scale/rotate | 3–5 | — | **Desired** (a degenerate quad) |
| **2** | + MJPEG FMV | free (P4 JPEG block) | — | **Desired** |
| **3** | Perspective-correct texturing | +20–30 | 40–56 | **Rejected** — 3–5× the raster budget |
| **3** | Z-buffer | +150 KB, +2–4 cyc | — | **Rejected** — §4.3 |
| **3** | Per-pixel fog / lighting | +10–15 | — | **Rejected** — vertex only |
| **3** | Supersample AA | 2–4× fill | — | **Rejected** — dither is the era's answer |

**Tier 0–1 is the machine.** Tier 2 is the increment. Tier 3 is a different console.

### 4.3 Memory: an ordering table, not a z-buffer

| | Ordering table | Z-buffer |
|---|---|---|
| SRAM | 1,024 × 4 B = **4 KB** | 320×240×16 b = **150 KB** |
| Per-pixel cost | **0** | +2–4 cyc |
| Blending | correct by construction — back-to-front *is* the order | needs special-casing |
| Correctness | intersecting geometry pops | correct |

150 KB is 23 % of the P4's usable SRAM and would not fit beside the band buffers at all. PS1 had no z-buffer; Saturn's VDP1 had none either [K]. Popping is the aesthetic, and the engine controls it by ordering nodes — which is precisely why 32-bit-era games were authored as node graphs.

Buckets key on the quad's **max-Z**, not screen Y; within a bucket, insertion order resolves. Rasterising a band walks the whole bucket list and emits spans into the band buffer; blending reads and writes that same buffer — always SRAM, always hot, ≈2 cycles.

### 4.4 Texture formats

| Format | 256×256 page | Use |
|---|---|---|
| **4 bpp CLUT** | 8 KB | the workhorse |
| **8 bpp CLUT** | 16 KB | gradients, translucent ramps |
| RGB565 | 128 KB | sparingly: title art, FMV |

Cache: 48 KB SRAM pool for the hot tileset, plus a 2-way, 32 B-line cache over PSRAM. A 32 B line holds 64 texels at 4 bpp — two 8×8 tile rows, the era's native granularity, so locality is structural rather than lucky. **No mipmaps:** era-foreign and bandwidth-positive; minification aliasing is period-correct and cheaper.

One deliberate deviation from the era: **the CLUT is pinned in SRAM, unconditionally.** Palette lookup is a dependent load that cannot be vectorised (the P4's SIMD has no gather [V]), so it must never miss.

### 4.5 The 3D gate — how tier 2 is earned

3D is not a config flag. It is enabled when a measurement clears a bar:

| Gate | Threshold | Instrument |
|---|---|---|
| Shaded pixels | ≥ 150 k/frame sustained, worst frame ≤ 16.6 ms | renderer counter, 10,000 frames |
| Quads | ≥ 750/frame sustained | dated-quad benchmark |
| Band DMA | no tear in 60 min at 60 Hz | TE counter + visual |
| Worst-frame headroom | ≥ 15 % of frame unspent | free-running cycle counter |

Until all four clear, the machine ships as tier 1 and 3D stays on a feature branch. That is the honest reading of "3D is nice to have": a measured increment, not a launch promise.

### 4.6 Performance model — 400 MHz, 6.67 M cycles/frame

| Consumer | Cycles | Share |
|---|---|---|
| Band clear + base plane fill (1.4× screen) | 0.40 M | 6 % |
| Shaded raster — 300 k px @ 12 cyc | 3.60 M | 54 % |
| Quad setup — 1,250 × 250 cyc | 0.31 M | 5 % |
| Binning (once per frame) | 0.02 M | 0.3 % |
| OT walks — 8 bands × 1,250 entries | 0.10 M | 1.5 % |
| Texture fetch from PSRAM — worst case 5 % miss | 0.90 M | 13 % |
| Present — 153.6 KB over i80 @ 40 MHz | DMA, overlaps raster | — |
| **Total** | **≈ 5.3 M** | **≈ 79 %** |

**300 k shaded px ≈ 3.9× screen coverage**, or **≈1,250 quads/frame** at 120 px average. Against the era: PS1 pushed roughly 3,000–4,000 quads/frame at 30 fps [K] — so this is about a third of PS1's geometry at twice the frame rate, ~1/6 of its polygons per second. Saturn-VDP1-class scene budget: enough for a 2.5D/3D action game, not enough for a PlayStation showpiece.

### 4.7 What the 60 fps lock means now

It was a guarantee about the display path. It becomes a **contract about content**: 300 k shaded px and 1,250 quads per frame, enforced by the frame timer. Two sanctioned degradations, both engine-side, neither a hardware mode:

1. **Half-rate 3D (30 Hz):** render 3D on every second vblank, reuse the previous buffer between. Doubles the polygon budget. Exactly what the era did — PS1 ran 3D at 30 and 2D at 60 [K] — and it should be a per-scene flag.
2. **Reduced internal resolution:** rasterise at 256×192, upscale 1.25× with the P4's PPA. 44 % fewer pixels, no CPU involvement, visibly soft. Use last.

---

## 5. Memory map (normative)

### 5.1 PPU (P4) — tier 1.5

| Region | Size | Notes |
|---|---|---|
| Band buffers ×3 (32 lines × 320 px × 2 B) | 61.4 KB | `MALLOC_CAP_INTERNAL\|MALLOC_CAP_DMA`, 64-byte aligned |
| Mask plane | 9.6 KB | 1 bpp |
| Ordering table | 4.1 KB | 1,024 buckets |
| Quad / OT arena | 48 KB | ~1,250 quads |
| Hot texture pool | 48 KB | SRAM-resident tileset |
| CLUT | 8 KB | 16 pages × 256 × 2 B |
| OAM + row descriptors | 8 KB | |
| **Subtotal** | **187.1 KB** | 24 % of the P4's SRAM |

**Constraint:** every row above is real-time. No PSRAM, no `calloc` hoping. `heap_caps_malloc(..., MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)` at boot, verify non-NULL, **fail the boot loudly** if not.

### 5.2 Console (S3) — the OS budget

| Region | Size | Notes |
|---|---|---|
| FreeRTOS kernel + IDF + drivers | ~90 KB | internal |
| Wi-Fi + lwIP + supplicant | ~60 KB | internal, core 1 only |
| BLE 5 stack | ~25 KB | internal |
| Game VM + hot game state | ~200 KB | internal |
| **Internal SRAM subtotal** | **≈375 of 512 KB** | ~135 KB headroom |
| Game snapshot (suspend/resume) | 256 KB | PSRAM |
| Cart assets, texture upload staging | remainder of 8 MB | PSRAM |
| Dual OTA partitions | 2 × 4 MB | 16 MB flash |

The suspend/resume paradigm is affordable precisely because the S3 has 8 MB of octal PSRAM: a snapshot is written at suspend and re-read at resume, with no need to keep the game resident.

---

## 6. Display interface

320×240 RGB565 over **8-bit i80 at 40 MHz** (40 MB/s, 4.3× the 9.2 MB/s a full frame needs). 2.8″ IPS, ST7789V, bonded CTP on the panel tail (FT6236/FT6336/GT911 — I²C + INT + RST).

| Interface | Throughput | 320×240@60 | Verdict |
|---|---|---|---|
| SPI @ 40 MHz | 5 MB/s | ~32 FPS max | rejected |
| **i80 8-bit @ 40 MHz** | **40 MB/s** | 4.3× headroom | **chosen** |
| i80 16-bit @ 40 MHz | 80 MB/s | 8.7× | unpopulated 0 Ω pads only |
| MIPI-DSI 2-lane | ~1.5 Gbps/lane | huge | rev B |

**What band rendering changes:** the panel's GRAM is now load-bearing — it *is* the framebuffer — and **TE becomes mandatory**. Verify the vendor brings TE out on the tail; reject a panel sample without it (R15). Window addressing pushes each band with one command; the panel's hardware scroll and rotation are no longer part of the pipeline.

Band push: 20,480 B per band → **0.51 ms per band, 4.1 ms per frame**, fully overlapped with the next band's rasterisation.

---

## 7. Input

| Input | Device | Bus | Why |
|---|---|---|---|
| 2 × EC11 stepped encoder + push | EC11-class | **PCNT**, ×4 quadrature | interrupt decoding loses edges above ~2 rev/s |
| 12 buttons + 2 encoder pushes | **2 × MCP23017** | I²C, `INTA` → console | 32 inputs, 2 pins, interrupt wake (§3.4) |
| Motion | 6-axis IMU | I²C + INT | view control |

**Encoder contract** (hardware's only obligation — the mapping belongs to the engine): absolute position survives frames and sleep; direction and velocity per frame with no coalescing; instantaneous reversal at any speed; zero CPU when idle; per-encoder push. Exposed as `ENC0_POS / ENC0_DELTA / ENC0_PUSH` plus ENC1. **Analog-stick emulation is explicitly excluded** — it discards the fidelity the hardware was chosen to provide.

**Gyro hardware requirements**, derived from the already-decided anti-drift scheme (mute near-zero readings in a deadband, never re-zero off a measurement). The hardware's job is to make a *narrow* deadband possible:

| Requirement | Value | Why |
|---|---|---|
| Zero-rate noise density | **≤ 0.01 °/s/√Hz** | a 0.3 °/s deadband must sit well above the noise floor, or the view moves in visible steps |
| Output data rate | **≥ 1 kHz** | several samples per 60 Hz frame, to integrate cleanly |
| Range | configurable to **±250 °/s** | resolution where it matters |
| Worth having | FIFO, INT, on-die temperature | drift tracks temperature; temperature is a second lever that does not touch the deadband |

**Layout:** away from speaker magnets and Class-D traces; the battery is a large metal plane and will wreck the antenna if the module is placed near it.

---

## 8. Audio

**Revised 2026-12-17.** This section replaces rev 4.0-rc1's 2 × MAX98357A with a
single digital-to-analog island. Rationale, sourcing and six open questions live in
`docs/hardware/audio-handoff-2026-12-17.md`; the superseded text is preserved there.
Submitted by the owner for consolidation on 2026-12-17.

```
S3  (I2S master: BCK, WS, DIN)                  -- one port, one endpoint --
                                                                      |
                                            PCM5102A (line-out DAC, 2.1 V RMS)
                                                                      |
                                            digipot (input attenuator, not a knob)
                                                                      |
                                            PAM8406 (Class-D, fixed 24 dB)
                                                       |            |
                                                headphone jack   2 speakers
```

| Part | Role | Sourcing |
|---|---|---|
| **PCM5102APWR** (TI, TSSOP-20) | line-out DAC, 112 dB SNR, integrated PLL | `C126392`, **Extended** — counts against the ~12-Extended cap (§12.2) |
| **PAM8406** (Diodes, SOP-16) | Class-D amp, 24 dB fixed gain, filterless, MUTE pin, **no shutdown pin** | bare chip line confirm at freeze; breakout verified on the bench |
| **Digipot** (TBD, I2C) | gain-staging divider | select at freeze (handoff Q2) |

**Why one endpoint beats three.** The obvious headphone fix — 2 × MAX98357A plus a
line-out DAC plus a headphone amp — needs three I2S endpoints and a channel demux.
One DAC into one amp gives a headphone path for free, one volume code path for
speakers and jack, and BOM parity: remove 2 × MAX98357A ($0.61), add PCM5102A
(~$1-2) + PAM8406 (~$0.50) + digipot (~$0.60). The headroom gain (about 2 W/ch into
4 ohm at 3.7 V, 3.3 W/ch on USB 5 V) is a reserve, not a target.

**Requirements — all four are load-bearing:**

1. **The digipot is a divider.** PAM8406 gain is fixed at 24 dB, so full output is
   reached at ~100-150 mV RMS while the DAC emits 2.1 V RMS — about 15x too hot.
   Size the divider so ~90 % of rotation spans silence-to-nominal listening level,
   the top ~10 % as headroom. Compute against the amp's real sensitivity at 3.7 V.
2. **Mute is clock-gating, not a pin.** The PCM5102A soft-ramps and auto-powers-down
   when LRCK/BCK stop. XSMT ties high; firmware stops the clocks at suspend.
   Escalate to a PAM8406 MUTE GPIO only if bench testing shows pops the ramp does
   not cover. Default GPIO cost: **0**.
3. **Idle current is a line in §9.1, not a discovery.** The amp has no shutdown pin;
   DAC idle + amp quiescent is always on.
4. **One analog island.** DAC and amp adjacent; the 2.1 V RMS run is millimetres
   long and guarded. Charge-pump caps and the switching node stay out of the §11.6
   antenna keep-out — same treatment as any filterless Class-D trace.

**What does not change.** Audio is still fed by the **console (S3)**, never the PPU:
the 5.8 ms synth deadline still cannot share a core with the rasteriser, and the chip
split makes that structural. Mosaic's AUDIO node (`I2S / PWM`) is unchanged — one
endpoint is simpler for the device/role model, not different. The headphone jack is a
mechanical-switch part, so speaker muting costs no GPIO and no detection logic.

**Speaker impedance is unresolved.** Rev 4.0-rc1 and the handoff size the output
filter for **4 ohm**; the bench rig still runs **8 ohm 1 W** modules. Settle it at
schematic freeze — the filter, not the amp, is what cares.

**Open (carry to rev 4.2, from the handoff).** Bench A/B against 2 × MAX98357A;
digipot selection and its address against a bus already carrying 2 × MCP23017 + GT911
+ IMU + MAX17048; jack switching; PAM8406 LCSC line; whether the MUTE GPIO is spent;
live price and stock on `C126392`.

**Still true from rev 4.0-rc1.** Class-D traces stay clear of the CTP tail (phantom
touch) and of the IMU (zero-rate shift from vibration and thermal gradient). That is
why the speakers sit in the grip zones rather than behind the panel (§10.3).

## 9. Power

### 9.1 Load, 3.85 V nominal

| Block | Two-chip (P4 PPU + S3 console) |
|---|---|
| P4 renderer | 180 mA |
| Audio — PCM5102A idle + PAM8406 quiescent, always on (no shutdown pin) | ~3-5 mA [E — measure on first article] |
| S3 console, Wi-Fi associated | 60 mA |
| Display, 50 % backlight | 70 mA |
| Audio, 2 × 1 W at typical level | 60 mA |
| IMU + 2 × MCP23017 + touch + gauge | 15 mA |
| microSD idle | 5 mA |
| **Total** | **≈ 390 mA ≈ 1.50 W** |

### 9.2 Playtime — the number that sets battery volume

| Battery | Energy | Playtime |
|---|---|---|
| 3,000 mAh | 11.4 Wh | **7.6 h** |
| 4,000 mAh | 15.2 Wh | **10.1 h** |
| 5,000 mAh | 19.0 Wh | 12.7 h |

**The second chip costs 2.3 hours at 3,000 mAh; +1,000 mAh buys it back with 0.4 h spare.** That one line is the entire power argument, and it is why chip count is a *battery volume* decision rather than a current decision. Remove Wi-Fi association load and idle drops by ~40 mA, worth another 0.8 h.

### 9.3 Rails

| Rail | Use |
|---|---|
| VSYS 3.0–4.2 V | panel logic, amplifiers, backlight boost input |
| 3V3 buck ≥ 2 A | P4 + S3 + logic (two-chip raises the ceiling from 1.5 A) |
| 1.8 V LDO | in-package PSRAM domain, if the modules require it externally |
| 12 V boost, PWM-dimmed | backlight |

Charger **BQ25895** (PowerPath) + gauge **MAX17048**, both `C80200` / verified.

---

## 10. Mechanical

### 10.1 The chain that sets the size

There is no independent mechanical decision. The chain is:

```
renderer tier  →  chip count  →  watts  →  battery volume  →  enclosure thickness
```

Nothing else drives thickness. The panel is 2.1 mm, the PCB 1.0 mm, the speakers Ø20 × 4 mm in the grips. **The battery is the only variable component**, and §9.2 sizes it.

### 10.2 Dimensions

| Dimension | Value | Origin |
|---|---|---|
| Face | **168 × 61 mm** | 61 mm fixed by the user (SNES controller face-height class) |
| Thickness Z | **~20 mm** | derived from the stack, not constrained |
| End radius | 25 mm | SNES-derived silhouette |
| Mass | ≤ 265 g | |
| Panel window | 58.6 × 44.2 mm | 2.8″ 4:3 + 0.5 mm bezel |
| Bezel | 8.4 mm top/bottom, 4.7 mm left/right | consequence of a 61 mm face |

`168 × 61 × 20 ≈ 205 cm³` gross; electronics + battery + acoustic chambers ≈ 140 cm³. Closes with room for the panel bracket and encoder shaft bosses.

### 10.3 Front face

Screen centred. Encoders at X = 26 mm and X = 142 mm, Ø15 mm knobs, shaft 8 mm proud so a thumb rolls it without the knuckle fouling the shell. D-pad and ABXY inboard of each encoder. **Speakers Ø20 mm front-firing in the grips**, flanking the panel — forced by the 8.4 mm bezel, and better anyway: ±46 mm stereo separation and a short direct path out the bezel.

**Antenna** sits at the top edge between the shoulders, in a keep-out zone (see §11.6). It is the one part of the layout the mechanical design must serve rather than the reverse.

### 10.4 Internal stack, centre section

| Layer | mm |
|---|---|
| Front shell + lens | 1.8 |
| Panel + bonded CTP | 2.1 |
| Panel bracket + air | 1.5 |
| PCB + underside components | 2.0 |
| Shield / stiffener | 0.6 |
| Battery + foam | 7.6 |
| Rear shell + grip bulge | 4.4 |
| **Total** | **≈ 20.0** |

---

## 11. Radio, certification, and the antenna — the elephant

### 11.1 The question, restated

Wi-Fi is a console feature. Given compliance is per *implementation*: if the module's IPEX output goes to a tail and an **SMA bulkhead**, is the product still compliant — or is a dedicated module the better route, especially selling kits and assembled units at volume?

### 11.2 The answer: the bulkhead is the single thing that destroys the compliance path

The operative text is in the module's own grant. For **ESP32-S3-WROOM-1, FCC ID `2AC7Z-ESPS3WROOM1`** (Single Modular Approval, DTS), the grant states verbatim [V]:

> "The integrator installing this module into their product must ensure that the final composite product complies with the FCC requirements by a technical assessment or evaluation to the FCC rules, including the transmitter operation and should refer to guidance in KDB 996369. **Separate approval is required for all other operating configurations, including portable configurations with respect to 2.1093 and different antenna configurations.**"

That sentence is the whole answer, and it fails in three independent ways:

| # | Failure | Why it is fatal to the bulkhead idea |
|---|---|---|
| 1 | **"different antenna configurations"** | FCC permissive-change guidance: *"Any new antenna type or higher gain antenna must be filed by the grantee with a Class II permissive change"* [V]; lab guidance extends this to lower-gain substitutions of a different type [V]. **You are not the grantee.** You cannot file it. So you become the applicant for a brand-new certification — the modular approval benefit is gone |
| 2 | **"portable configurations with respect to 2.1093"** | A handheld console is a portable/body-worn device. The grant's SAR numbers were measured **in a specific host** — the 2026 permissive change names the host as *BrushBot* and reports *"0.14 W/kg extremity and 0.29 W/kg body"* [V], noting *"other collocated configurations require separate evaluation."* Those numbers do not transfer to your enclosure, your battery, your hands, or your speaker grilles |
| 3 | **Antenna uniqueness (15.203)** | A device must operate only with the antenna the responsible party furnished, or be professionally installed [K]. An SMA bulkhead invites the user to fit any whip — precisely the configuration the rule exists to prevent |

And the engineering case agrees with the legal one: a bulkhead plus whip on a 168 × 61 mm handheld is a drop-damage failure point; the feed runs past the battery and the Class-D amplifiers; and the antenna's proximity to the user's hands detunes it, which **changes radiated power** — invalidating the conducted-power assumption every compliance argument rests on.

**Verdict: reject the SMA bulkhead.** Not because it is expensive, but because it converts a module you can integrate into a product you must certify from scratch, and it makes the RF configuration unknowable.

### 11.3 What the module does and does not buy you

This is the part that is usually misunderstood, and the user's instinct — *compliance is per implementation* — is exactly right:

| Layer | Covered by the module grant? |
|---|---|
| Intentional radiator (the transmitter) — same antenna, same power, same modulation | **Yes** |
| Unintentional radiator (**Part 15 Subpart B**) — your buck converters, the 40 MHz i80 bus, two Class-D amplifiers, a 12 V backlight boost | **No** — this is yours, always |
| **RF exposure for a portable device** (2.1093) — SAR or a documented exclusion calculation | **No** — host-specific, and only the *BrushBot* host was evaluated |
| EMC of the whole assembly, labels, user manual statements | **No** |

**So the module buys you one test out of four.** Budget for the other three regardless of antenna choice: an accredited-lab 15B scan plus an RF-exposure assessment is roughly **$2.5–6k and 2–4 weeks**, once, independent of volume [E — get quotes; this is the figure to sanity-check first].

### 11.4 Kits make it worse, not better

| Route | Compliance reality |
|---|---|
| **Assembled unit**, PCB antenna, module unchanged | Cleanest. Fixed geometry, testable, one 15B scan, one exposure assessment. **Recommended** |
| **Kit** where the buyer assembles the RF section | The responsible party is whoever markets the finished device — that is you, not the buyer [K]. Worse: if the buyer routes the tail, mounts the bulkhead or chooses an antenna, **you cannot know the configuration that will be operated**, so you cannot certify it |
| **Kit** where the radio-bearing PCB ships fully assembled and tested (module soldered, antenna in place, shielded), and the kit is mechanical assembly only | **This is the workable kit.** The RF article is fixed and known; the kit varies only the shell |
| **Bare module sold separately** with instructions | Shifts the RF problem to the buyer, but if you market the result as "a Wi-Fi console", marketing still attaches to you [K] |

**If kits are the business model, ship the electronics as a tested subassembly and let the kit be screws and shell.** That single decision removes an unbounded compliance risk.

### 11.5 Decision

| Option | Modular grant retained | Own 15B | Own RF exposure | Verdict |
|---|---|---|---|---|
| **Module + integrated PCB antenna, unchanged** (`-N16R8`, not `-U`) | **Yes** | Yes | Yes (calc or SAR) | **Chosen** |
| Module `-U` + short tail to an internal FPC antenna inside the shell | No — different antenna config | Yes | Yes + full new cert | Only if the antenna must be far from the module. Then you are certifying from scratch and should budget accordingly |
| Module `-U` + SMA bulkhead + external whip | No | Yes | Yes, and unbounded across user antennas | **Reject** |
| Discrete RF front end on a bare P4 | No | Yes | Yes | N/A — the P4 has no radio |

**Chosen part: `ESP32-S3-WROOM-1-N16R8` — the PCB-antenna variant.** The `-1U` variant exists (`C3013946`, $5.31 [V]) and should stay off the BOM. Keeping the antenna on the module is worth more than any placement freedom it costs.

### 11.6 Antenna placement rules (these are layout constraints, not suggestions)

1. **Top edge, centred between the shoulders.** Antenna at least **15 mm** clear of any metal, the battery, the speaker magnets, and the shield can [E — confirm against the module's integration guide].
2. The battery is the largest metal object in the device and sits directly under the PCB. **Do not place the module above the battery.** The keep-out is the reason the top edge of the shell carries no speakers.
3. **No copper, no ground pour, no trace** under the antenna area on any layer. A ground plane under a PCB antenna detunes it and can cost 6–10 dB.
4. The 40 MHz i80 bus runs on the *PPU* board, but it is the noisiest thing in the product; keep the link cable away from the antenna feed and add a ferrite at the console end.
5. **Verify with a VNA at first article** — S11 should match the module's own reference measurement. If it does not, the enclosure is detuning the antenna, and that is a compliance problem, not a cosmetic one.

### 11.7 Europe and other markets, in one table

| Market | What changes |
|---|---|
| EU/UK | **RED** instead of Part 15. Same structural logic — a radio module's conformity is only usable in the configuration assessed — plus **Article 3.3** obligations (network resilience, privacy, fraud) that apply to the *finished product*. Budget a Notified Body conversation if you ship >~1k units [E] |
| Canada | ISED; module grants usually carry a Canadian ID too, same integration caveats |
| Japan | MIC/技適 — the module's certification does not automatically cover a host; a Japanese agent is typically required |
| Australia/NZ | RCM; supplier declaration, module grant reusable with the same conditions |

**One rule for all of them:** a module certificate is a *component* certificate. The product certificate is yours, everywhere.

---

## 12. Sourcing, lifecycle, and turnkey assembly

### 12.1 The lifecycle rule this document adopts

> **No part on the BOM may be EOL, NRND, or on a last-time-buy notice, and no part may be single-sourced without a written second source or a stock buffer of six months.**

The ESP32 family is where this bites hardest, and it is worth being specific because we have already hit it twice:

| Part | Lifecycle position | Action |
|---|---|---|
| **ESP32-S3-WROOM-1-N16R8** | Current mainstream; S3 is Espressif's volume flagship. `C2913202` in JLCPCB library, **in stock**, 21,000+ at LCSC [V] | **Primary console SoC.** Multi-year horizon; no concern |
| **ESP32-P4NRW16X** (v3.2) | **Current production**, but stock **0** at Digi-Key *and* Mouser [V]. v1.0/1.1/1.3 already **EOL** (PCN202600801) | 23-week lead; order at schematic freeze and consign (§12.4); 100 pcs CT for first article; dual-S3 tier-1.0 respin as the contingency |
| ESP32-C6 | fine, but deleted from this design | — |
| ESP32-S31 | Not purchasable — 0 stock, devkit ETA May 2027 [V] | **Not designed in.** Its package is not S3-compatible, so there is nothing to reserve |
| Any v1.x P4 | **EOL** | Incoming inspection must reject non-v3.x date codes (v3.0 = `XFXX`, v3.1 = `XGXX`) |

**The lifecycle risk in this design is the P4, not the S3.** That is the opposite of the intuition, and it is worth stating because it dictates which part gets the stock buffer.

### 12.2 Turnkey rules for JLCPCB / PCBWay

| Rule | Reason |
|---|---|
| Every part must be in the assembler's library as **Basic or Preferred** where possible | Basic parts carry no feeder fee; Extended add **$3.07 each** |
| Cap Extended parts at ~12 | At 10 units a 15-Extended BOM pays $46 in feeder fees alone |
| Prefer `Standard PCBA` for the two modules and the GT911 QFN | Economic PCBA has a narrower library and a simpler reflow profile; fine for passives and SOICs, not for RF modules |
| Ship one panel of 5 for first article **before** the 100-unit run | You are paying for one stencil either way; you want the compliance-critical layout verified before scale |
| Ask for **date-code photos** on the P4 reels | §12.1: an EOL v1.x part is functionally different and will not boot your firmware |
| Keep the BOM to **one side** where possible | Double-sided assembly roughly doubles pre-reflow and inspection cost |

### 12.3 Cost

| | @1 | @10 | @100 |
|---|---|---|---|
| Electronics, rev 4.0 | $40.9 | $37.2 | $33.6 |
| Assembly | — | $5.3 | $0.9 |
| **Unit** | — | **$42.5** | **$34.5** |
| Compliance (one-time) | $2.5–6k | | |
| **Compliance per unit @100 / @1,000** | | **$25–60 / $2.5–6** | |

The $1.93 increase over rev 3.0 is the S3 at JLCPCB's actual list price ($5.44) rather than the earlier lower estimate. Compliance is a **fixed cost that only amortises with volume** — at 100 units it can rival the BOM, which is the strongest argument in this document for selling a tested subassembly rather than a kit.

---

### 12.4 P4 die availability — verified 2026-12-13, and what it forces

"In stock and on the PCB" is **not satisfiable for the PPU die from any assembler today.** Checked at the source, not inferred:

| Source | Orderable code | Stock today | Lead / ETA | Price |
|---|---|---|---|---|
| JLCPCB warehouse | `C9900269849` ESP32-P4NRW16X QFN-104 — *Extended*, Standard PCBA only | **0** | "Consign Part" / pre-order | — |
| JLCPCB warehouse — every other P4 line | `C22387510` NRW32 · `C22375751` base · `C55820335` NRW16X · `C54540373` NRW32X · `C9900140808` NRW16 | **0** | — | — |
| Digi-Key | `1965-ESP32-P4NRW16XTR-ND` (TR) / `…CT-ND` (CT) | **0 now** — 2,000 estimated **2027-05-24** | **23 weeks** std | €5.17 @1 · €3.59 @100 · €3.55 @2,000 TR |
| Mouser | `ESP32-P4NRW16X` | **0** ("notify me") | — | — |
| PCBWay | — | **no stocking catalogue at all** | 5–7 business days *after* a distributor has it | pass-through + markup |

**PCBWay cannot be the answer, by construction.** Their own sourcing page states it verbatim: *"We are not a trading company and therefore do not provide standalone component sales. All components are procured exclusively from authorized distributors on a project basis."* They will quote the line cheerfully — but the quote inherits Digi-Key's 23-week clock, so a turnkey PCBWay order returns a **May-2027 delivery date, not a stock flag**. Switching assembler does not change this: the constraint sits at the distributor, and that distributor's own page lists the part as **Active** with a 2,000-piece arrival booked.

Three consequences, in order of importance:

1. **The part is alive; the schedule is the risk.** *Active* status plus a dated 2,000-unit arrival contradicts the "discontinued" chatter on forums — one ESP32.com thread reports LCSC flagging the **NRW32**, not this variant, and LCSC's `expand` rows are literally the JLCPCB rows above. Treat it as a 23-week line item, not an EOL part.

2. **Long lead becomes a committed line item, not a BOM choice (→ R22).** Buy at schematic freeze and consign; both assemblers support it — JLCPCB labels the line *"Consign Part"*, PCBWay offers *"Kitted or Consigned: You supply all the components to us."* The absolute cost is small: 100 pcs cut tape ≈ €359 (~$390); the full 2,000 reel totals ~$7.7k but lands at **€3.55/unit — below the S3's $5.44**. The P4 is not an expensive part. Buying it one at a time is.

3. **The contingency is a respin, and it beats the lead time.** If 23 weeks does not fit, the fallback is **dual-S3 — in stock today at $5.44**, sharing the P4's 128-bit PIE SIMD and the renderer's fixed-point, IRAM-resident, band-based memory map. It is *not* footprint-compatible (module vs 104-QFN), so it is one PPU-island respin, ~4 weeks, against 23 weeks of silicon lead. What it costs is fill rate: 240 MHz against 400 MHz removes ~40 % of the shading budget → ≈225 k px/frame ≈ 2.9× screen coverage. **Tier 1.5 and tier 2 both fall off; the machine ships as tier 1.0** (2D + CLUT + four semi-transparency modes + dither + mask + mosaic). Tier 1.0 at 60 Hz is the floor this project can always deliver, on parts anyone can buy this week.

**Decision:** commit the long-lead buy now — a dated commitment costs nothing but a purchase order. Order 100 pcs cut tape for the first-article build, the reel against the production forecast. Keep the dual-S3 tier-1.0 variant as a drawn, priced, un-built contingency behind it.

## 13. Risks

| # | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|
| **R15** | **Band-scheme tearing.** GRAM is single-buffered; a band written while the beam is inside it tears | **High** | High | Tripled bands + beam chasing off TE. **TE is a hard purchase requirement**; reject a panel sample without it. Bring-up step 1 is tear-freedom |
| **R16** | Per-band OT walk costs more than modelled | Medium | Medium | 8 × 1,250 ≈ 0.1 M cycles measured, not assumed; if >3 % of frame, pre-flatten the OT once per frame |
| **R17** | PSRAM texture fetch thrashes the instruction cache (§2.5) | **High** | High | Raster inner loop + cache fill in IRAM; 48 KB SRAM texture pool; miss-rate counter from day one |
| **R18** | Two chips drift into two clock domains and the frame slips | Medium | High | Console sends exactly one present token per frame; **PPU owns the frame clock**, console adapts. Never the reverse |
| **R20** | **Compliance cost lands badly at low volume** — 15B + RF exposure is $2.5–6k regardless of units | **High** | Medium | §11.4: ship a tested subassembly; get lab quotes before committing to a kit model; one lab relationship, reuse the report |
| **R21** | Enclosure detunes the PCB antenna, reducing radiated power below the certified configuration | Medium | High | §11.6 keep-outs; VNA check at first article; treat it as a compliance gate, not a tuning exercise |
| **R2** | P4 v3.2 stock is zero | **High** | High | §12.1 |
| **R14** | Mosaic's PPU definition keeps moving and the hardware envelope chases it | Medium | High | Freeze §4.2 as an interface contract; anything above the line is a rev-B feature by definition |

---

| **R22** | **P4 die: 0 in stock anywhere, 23-week lead, 2,000 pcs booked 2027-05-24 (§12.4)** | High | Consigned long-lead order at schematic freeze; 100 pcs CT for first article; dual-S3 tier-1.0 respin (~4 weeks, in-stock parts) as the slip contingency |
## 14. Bring-up order (do not reorder)

| # | Step | Pass condition |
|---|---|---|
| 1 | Panel + i80 + TE, solid colour bands | no tear over 10 min; TE = 60.0 Hz ±0.1 |
| 2 | **Band pipeline with no rasteriser** — graded pattern per band, beam-chased | no tear, zero dropped bands |
| 3 | **Dated-quad microbenchmark** — one quad, full tier-1 pipeline, final resolution | ≤ 12 cycles/shaded px |
| 4 | Texture pool + PSRAM fetch with a miss counter | ≤ 5 % miss on the reference scene |
| 5 | Link: console → PPU register stream, one token per frame | < 1 frame slip in 60 min |
| 6 | Console OS: suspend/resume with Wi-Fi held | game restores in ≤ 1 frame; association survives suspend |
| 7 | Input: PCNT at 3 rev/s, MCP23017 INT wake, IMU at 1 kHz | 0 lost edges; wake ≤ 3 ms |
| 8 | Audio on the console core under full renderer load | 0 underruns in 60 min |
| 9 | First article **VNA check on the antenna** | S11 matches the module reference |
| 10 | Tier-2 gate (§4.5) | all four thresholds |

Step 3 decides the machine. Step 9 decides whether it can be sold.

---

## 15. Open questions

| # | Question | Current position |
|---|---|---|
| **Q1** | Launch as tier 1.5 (2D + affine, 3D gated) or push straight for tier 2 (full 3D budget)? | **Ship tier 1.5.** Both chips are populated from day one, so tier 2 is a firmware gate cleared by measurement, not a respin. This is the only sequencing that does not risk the 60 fps lock |
| **Q2** | 3,000 mAh or 4,000 mAh? | **4,000.** It is the difference between 7.6 h and 10.1 h, and it is the cheapest 2.5 hours available anywhere in this design |
| Q3 | Does the panel vendor bring out **TE**? | **Confirm before ordering panels** (R15) |
| Q4 | Which IMU part, with INT routed for wake? | QMI8658 or LSM6DSO class; verify stock at order time |
| Q5 | Is 48 KB of SRAM texture pool enough for the reference game's atlas? | Only answerable once content exists; it is the one number likely to be tuned |
| Q6 | Kit, assembled, or both? | **Assembled**, or a kit whose electronics ship tested (§11.4). This is a compliance decision as much as a business one |

---

## 16. Sources

| Claim | Source |
|---|---|
| **ESP32-S3-WROOM-1 grant:** Single Modular Approval, DTS; *"Separate approval is required for all other operating configurations, including portable configurations with respect to 2.1093 and different antenna configurations"*; 2026 C2PC evaluated SAR **for the BrushBot host only**, 0.14 W/kg extremity / 0.29 W/kg body | [FCC ID 2AC7Z-ESPS3WROOM1](https://fccid.io/2AC7Z-ESPS3WROOM1) |
| Antenna substitution: *"Any new antenna type or higher gain antenna must be filed by the grantee with a Class II permissive change"* | [FCC OET — Permissive Changes (Oct 2007)](https://transition.fcc.gov/oet/ea/presentations/files/oct07/Oct_07-Permissive_Changes.pdf) |
| Lower-gain substitutions of a different antenna type also require a Class II permissive change | Vendor application note, *Guidelines for Replacing Antennas* (retrieved as a search result, not the full document — treat as indicative) |
| FCC modular-transmitter guidance (OEM integration obligations) | [KDB 996369 — Modules, TCB training (Apr 2023)](https://www.fcc.gov/sites/default/files/36-KDB-996369-%E2%80%93-Modules-TCB_April_2023.pdf) |
| 47 CFR 15.203 / 15.204 / 15.212 (antenna uniqueness, antenna substitution, modular approval) | Cited from **[K]** — eCFR blocks programmatic access; the operative constraint in §11.2 is the grant text above, which was retrieved |
| `ESP32-S3-WROOM-1-N16R8` — `C2913202`, in stock, JLCPCB list $5.44; LCSC India 21,000+; `-1U` variant `C3013946` $5.31 | [JLCPCB part page](https://jlcpcb.com/partdetail/ESP32-S3-WROOM-1-N16R8/C2913202), [LCSC India](https://lcscindia.com/part/C2913202) |
| ESP32-C5: single-core 240 MHz, 384 KB SRAM | [ESP32-C5 datasheet](https://documentation.espressif.com/esp32-c5_datasheet_en.pdf), [ESPdocs C5](https://espdocs.cienciaembarcada.com.br/en/series/ESP32-C5) |
| ESP32-S31: 320 MHz dual RISC-V, 512 KB SRAM, i80/RGB, JPEG + PPA + 2D-DMA, Wi-Fi 6 — but **not purchasable** (0 stock, KORVO-1 ETA 2027-05-10) | [Espressif S31](https://www.espressif.com/en/products/socs/esp32-s31), [availability check](https://nexteverything.io/guides/esp32-s31-vs-esp32-s3-price-availability/), [DigiKey KORVO-1](https://www.digikey.com/en/products/detail/espressif-systems/ESP32-S31-KORVO-1/29821764) |
| P4: 768 KB HP L2MEM, 32 KB LP SRAM, dual-core 400 MHz, 128-bit vector ops | [ESP32-P4 datasheet](https://documentation.espressif.com/esp32-p4_datasheet_en.pdf) |
| **External RAM shares the cache region with external flash**; large external accesses push out cached flash | [ESP-IDF P4 External RAM guide v6.0.3](https://documentation.espressif.com/projects/esp-idf/en/v6.0.3/esp32p4/api-guides/external-ram.html) |
| P4 SIMD: 8 × 128-bit registers, no gather (hence scalar CLUT lookup) | [Espressif PIE intro](https://developer.espressif.com/blog/2024/12/pie-introduction/) |
| P4 v3.2 revision and hardware deltas; v1.x EOL | [AR2026-004](https://documentation.espressif.com/AR2026-004_Compatibility_Advisory_for_ESP32-P4_Chip_Revision_v3.2_EN.html), [Espressif PCN list](https://www.espressif.com/en/support/documents/pcns) |
| PS1 / Saturn VDP1 architecture — no z-buffer, ordering tables, affine-only mapping, four semi-transparency modes, quads as VDP1's primitive, ~3–4k quads/frame at 30 fps | **[K]** — settled 1994–96 platform history used as design precedent, not re-sourced per claim |

*End of specification.*
