# 61 · The encoder radial (PLAT-063)

The ring of choices a player picks with the aim knob: Current Conflict's squad
orders on ENC1 (CC-8, eight orders), Open House's phrase chat (OH-4, up to
twenty-four phrases). The ledger asked for: *a ring of ≤ 24 entries, rotated by
encoder DELTA, committed on a press, in ≤ 1.5 s with no menu pause … one
platform layer: a radial declares its entries as cart data, draws into a
reserved sprite layer, and reports the committed index.*

That is `core/src/ms_radial.c`, the three VM opcodes below, the `radial=`
manifest record, and two graph nodes. The widget owns the knob and the ring;
the cart owns the meaning of index *n*.

## The model

- **Open.** The cart opens the ring (`RADOPN`). The press that is down that
  frame is swallowed: it cannot also be the commit press.
- **Turn.** Each frame the ring is fed the encoder's net detents. One detent
  moves one entry, wrapping both ways; `detents=` makes an entry cost more
  than one click and keeps the leftover. A fast flick of three detents moves
  three entries — a menu does not need the aim ramp.
- **Commit**, first of these to happen:
  1. a press that is not the opening press (press, release, turn, press);
  2. the knob going still for `idle` frames (default 45 = 0.75 s) — the
     flick-and-let-go commit. The clock is stopped while the knob is held
     down, so thinking with the button down never times out.
- **No pause.** The ring is drawn over the running game; the cart keeps
  stepping its own simulation and learns the choice on the frame
  `ms_radial_step` returns an index instead of `MS_RADIAL_OPEN` (−1). A closed
  ring answers `MS_RADIAL_CLOSED` (−2).
- **Resume.** The next open starts on the last committed entry unless the cart
  names another.

Measured by `radial_test`: open, three clicks 50 ms apart, let go → committed
entry 3 at frame 49 (0.82 s), inside the 1.5 s (90 frame) budget.

## The `radial=` record (manifest)

The entries are cart data. `radial=` in the project file travels in the cart's
manifest and is parsed at load:

    radial=frames=4,5,6,7,8,9,10,11 sheet=0 radius=56 hipal=1 detents=1 idle=45

| key | unit | default | meaning |
|---|---|---|---|
| `frames` | list of frame indices | — (required) | one sprite-sheet frame per entry, 1..24 entries |
| `sheet` | sheet index | 0 | the sheet the frames live in |
| `radius` | px | 56 | ring radius |
| `hipal` | 0..15 | 1 | palette slot the lit entry is drawn in (0 = no highlight) |
| `detents` | clicks | 1 | knob detents per entry step (1..8) |
| `idle` | frames | 45 | still frames before auto-commit; 0 = a press only |
| `cx`, `cy` | px | screen centre | ring centre (−1 = centre) |
| `labels` | comma list | none | one label per entry: ≤ 15 printable ASCII chars, no spaces; fewer than entries ok, an empty item = no label |
| `lslot` | 0..6 | 0 | `pal_bg` slot for normal labels; the lit entry's label uses `lslot + 1` |

`mosaic build` refuses a bad record at build time (`mosaic: radial=: bad record
…`, project parse error −3): an unknown key, a missing `frames=`, more than 24
frames, or a value out of range. A cart that skipped the builder declares no
ring (`rad_cfg.n = 0`), and every opcode answers −1 rather than half-working.

## What the cart calls

`ms_input_t.enc_push` is the knob's push level (the edge is derived inside the
radial); `mosaic run --script` scripts it as `push=1` alongside `enc=N`.

| opcode | form | result |
|---|---|---|
| `RADOPN dst,start` | RRR, `a=dst`, `imm=start` | opens the ring; `start < 0` resumes at the last committed entry; dst = lit entry, or −1 when the cart has no `radial=` |
| `RADSTP dst` | RRR, `a=dst` | steps one frame with this frame's `enc_delta` and `enc_push`; dst = committed index (≥ 0), `MS_RADIAL_OPEN` (−1) while lit, `MS_RADIAL_CLOSED` (−2) |
| `RADIDX dst` | RRR, `a=dst` | the lit entry, or −1 when no ring is up |

All three return **plain integers**, not 16.16 (an index, not a coordinate).

| graph node | form | emits |
|---|---|---|
| `radopen start=X` | statement | `RADOPN reg, X` — default `start=-1` resumes |
| `radstep` | statement | `RADSTP reg` — steps the ring, discards the result |
| `radstp` | leaf | `RADSTP reg` — the node's value is the result (feed `setglobal` or an `if`) |
| `radidx` | leaf | `RADIDX reg` — the lit entry |

### Using it in a cart

The probe project, which is also the shape a game uses — open on a press, step
every frame, store the result:

    radial=frames=0,1,2,3,4,5,6,7
    entity g main
    node 1 update 40 40
    node 2 if 220 40
    node 3 pressed 220 150 mask=256        # L opens the ring
    node 4 radopen 400 40                   # then-branch
    node 5 setglobal 400 100 index=0        # every frame: g0 = RADSTP
    node 6 radstp 400 170                   # leaf, the value of node 5
    node 7 savewr 560 100 slot=0 count=4
    link 1.next 2.in
    link 2.cond 3.out
    link 2.then 4.in
    link 2.next 5.in
    link 5.value 6.out
    link 5.next 7.in

`radstp` as a `setglobal` value runs the step once per frame; a game would
instead hang an `if` on `ge(radstp, 0)` to act on the committed entry.

## How the engine draws it

`ms_radial_draw` (called by `ms_game_update`'s frame, and directly by
`tools/radial_demo.c`) lays out the ring with `ms_radial_xy`: entry 0 at the
top, entries clockwise, `x = cx + r·sin(t)`, `y = cy − r·cos(t)` with
`ms_sin/ms_cos` (turns in 16.16, result Q15 — the product is shifted back 15
and rounded so a quarter turn is exactly `+r`). Each entry is one OAM sprite,
centred on its point, from `frames[i]` of the cart's `sheet`; the lit entry is
drawn with `pal_slot = hipal` so one sheet can carry a normal and a highlight
variant of every icon.

**The reserved layer:** while the ring is up, the cart's own sprites are capped
at `MS_MAX_SPRITES − n` in the entity loop, so the ring's `n` sprites always fit
in the top of the OAM table regardless of how busy the scene is. A closed ring
draws nothing.

## Labels (wired 2026-12-24)

`labels=` + `lslot=` on the record draw each entry's text with the text system
(docs/63): the nearest face to 8 px in the cart's font (the engine font when
the cart has none), drop shadow when the face has one, one label per entry
centred under its icon.

    radial=frames=0,1,2,3 labels=ATTACK,DEFEND,HOLD,WAIT lslot=2

- **The ring's own plane.** Labels never go into the cart's text plane: the
  PPU has a second text plane (`ppu->text_top`, `ms_text_bind_overlay` /
  `ms_text_sync_overlay`) that composites after the sprites at priority 0 —
  it wins ties and sits on top of everything, the ring icons included. The
  cart's HUD, its slots and its cursor are untouched. `ms_game_update` rebuilds
  the plane (`ms_radial_labels`) every frame the ring is up and clears it the
  frame it closes; a closed ring costs nothing (disabled plane).
- **Layout** (`ms_radial_labels(t, r, c, sheet, sw, sh)`): clears the plane,
  then for each entry that has a label measures it in the font's cells,
  centres it on the entry's point and puts its top `icon_h/2 + 2` px below the
  centre (`icon_h` from the entry's frame, 16 when no sheet is passed),
  converts to cells and clamps: column to `0 … 40 − w`, row to `0 … 30 − ht`.
  A label at the screen edge is pushed back inside and never wraps. Returns
  the number of labels written.
- **Colour** comes from the text plane's palette slots: normal labels in slot
  `lslot`, the lit entry's label in slot `lslot + 1` (ink `slot*4 + 1`,
  shadow `+2`, outline `+3`). The lit label is written last, so where labels
  overlap it is the one on top. `lslot` is 0..6 so the pair fits the 8 slots.
- **Limits**: comma-separated, ≤ 15 printable ASCII characters, no spaces (the
  record is space-separated), at most one per entry, fewer is fine, an empty
  item means "no label". `mosaic build` refuses more labels than entries, a
  longer label, a non-printable character and `lslot` > 6. The raw record
  buffer grew 192 → 512 bytes (and the manifest parser's scratch 128 → 640).

Tests (`radial_test`, 7 new checks): `labels=`/`lslot=` parse and the four
refusals; geometry exact for four entries at radius 56 (EAST's first cell
(25,16) in slot 3, NORTH's (17,9) in slot 2, shadow glyphs); edge clamping
(cx=4, radius 8 → column 0, no wrap); a closed ring writes nothing and leaves
the plane off; the PPU seam — the cart's plane holds `HUD`, the overlay holds
the labels, a priority-0 sprite sits on the lit label: every pixel of the
label's cell is the label's ink/shadow or else the sprite (0 mismatches, 30
ink pixels), and the cart's `HUD` renders unchanged in slot 0.

## What was verified (2026-12-24)

`tools/radial_test.c` (`mosaic_radial`, 37 checks) — record parse
full/partial/refusals; open/turn/wrap; `detents=2` with leftover; the opening
press never commits; a later press commits; resume-last; the still clock (44
frames after release = 45 since the release frame), reset on movement, held
knob never times out; `idle=0` = press only; the 0.82 s selection; determinism
over 200 scripted frames; geometry exactly (160,64) (216,120) (160,176)
(104,120) for radius 56; OAM draw (4 sprites, lit one `pal_slot=1`, own frame
tiles); and the VM seam (`RADOPN` → 0 + ring open; `RADSTP` → −1 lit 1,
`RADIDX` → 1, press → 1, then −2).

Cart probe (`radial=frames=0,1,2,3,4,5,6,7` with the graph above, script `0 L`,
`1..3 enc=1`, `4 enc=-1`, `6 push=1`):
7 frames end on the commit frame → save slot 0 word 0 = **2**; an 8th frame →
**−2** (0xFFFFFFFE, closed).

Demo: `./build/radial_demo /tmp/radframes 330` (docs 61 artifact
`radial-demo.mp4`): 8 entries radius 64 with labels (ATTACK…WAIT, lslot 2) on the overlay plane; f10 open lit 0, three clicks → lit 3,
f62 back → lit 2, f78 push commit **2**; f130 reopen at last committed → lit 2,
f150/f158 → lit 4, still knob → f203 auto-commit **4**; f240 reopen at top,
f250 → lit 2, f262 −3 wraps → lit 7, f290 push commit **7**.

## What is not done

- **Pointer/touch** selection — the knob and its push are the whole input.
- **Haptics / a click sound** on each detent: the shell's business; nothing
  here emits one.
- **Simultaneous rings** — one per game (the last `RADOPN` wins).
