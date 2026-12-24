# 64 — Multi-layer parallax (PLAT-028)

A scrolling game with depth needs more than one plane moving at the camera's
speed: a far ridge, a mid layer, the playfield. PLAT-028 is the cheapest of the
graphics items — the PPU already drew two tile layers, so what was missing was
a way to say *how fast* each one scrolls and a way to author a second one.

## The idea: the cart scrolls the camera, the PPU scales it

Nothing in the sprite path changed. A layer carries a **rate** and the PPU
applies it when it samples the layer:

| field | meaning |
|---|---|
| `par_x`, `par_y` | scroll scale in 8.8 fixed point: 256 = 1.0, 128 = half, 64 = quarter, 0 = fixed |
| `par_on` | 0 = `scroll_x/y` used exactly as written (the old behaviour, and the default of a reset PPU); 1 = scaled by `par_x/y` |

In `bg_scanline`:

    scroll_x = bg->scroll_x; scroll_y = bg->scroll_y;
    if (bg->par_on) { scroll_x = scroll_x * par_x >> 8; scroll_y = scroll_y * par_y >> 8; }

So a cart (or the platformer camera) writes **one** scroll value and every
layer scales it. The canvas keeps its own number of layers (`MS_MAX_BG` = 2 in
the text and rich modes): layer 0 is the playfield, layer 1 the far one.
`par_on` is a separate flag so a `ms_bg_t` that was zeroed — every cart built
before this record, every test fixture — scrolls exactly as it did; the rate is
opt-in, not a default that shifts old pictures.

The rate costs one multiply per layer per scanline; with two layers at 240
lines that is 480 multiplies a frame, far below the cost of the tiles it
samples.

## The record: `parallax=`

    parallax=1.0,0.5          # layer 0 at camera speed, layer 1 at half
    parallax=1.0,0.25         # quarter speed
    parallax=1.0:0,0.5:0      # x only (y rate 0 = the layer never moves vertically)
    parallax=1:0.5            # one layer, x 1.0, y 0.5

- One rate per BG layer, in layer order, comma-separated, at most `MS_MAX_BG`
  (2) items. An item is `x` (both axes) or `x:y`.
- Values 0..4.0, up to four decimal places, converted to 8.8 fixed by rounding
  (`0.5` -> 128, `0.25` -> 64, `0.125` -> 32, `4.0` -> 1024).
- Refused, with the reason printed: more layers than the PPU has, junk
  (`parallax=x`), a rate above 4.0, a trailing comma, five decimals, an empty
  record, an empty `y` after the colon.

`ms_manifest_parse` fills `man.par_x/par_y/n_par`; `ms_parallax_parse` is the
same function the builder calls on the project's `parallax=` line, so a project
and a cart can never disagree about what the record means.

## Authoring a far layer: `back=` and `bg[1]`

A project can supply the second layer as one more image, converted like the
level:

    back=assets/ridge.png 4      # the PNG and its bpp (4 default)
    parallax=1.0,0.5

The builder converts it to `back_tiles` / `back_map` (the same `MS_A_BG_TILES` /
`MS_A_BG_MAP` shapes as the level), the game loads them as `bg[1]` with
priority 3 (behind `bg[0]`, priority 2) and leaves the palette shared: the far
layer draws out of `pal_bg` like the playfield. Putting the back conversion
after the level block in `ms_build.c` keeps `level_tiles` the first BG tileset
in the cart, so `ms_cart_find_kind(MS_A_BG_TILES)` still finds the playfield.

`game_select_scene` re-applies the rates every time a scene is picked, because
it recopies `bg[0]` from `title_bg`/`flight_bg`.

## What was verified (2026-12-24)

`tools/parallax_test.c` (`mosaic_parallax`, 11 checks) — through the real PPU:

| # | check | evidence |
|---|---|---|
| 1 | rate 256 (1:1) renders identically to `par_on=0` | memcmp of two 320x240 frames, equal |
| 2 | a large scroll at 1:1 is unscaled | scroll 100, rate 256 vs `par_on=0`, equal — no rounding drift |
| 3 | rate 0.5 halves the scroll | rate 128 scroll 100 vs raw scroll 50, equal |
| 4 | rate 0 is a fixed layer | rate 0 scroll 100 vs raw scroll 0, equal |
| 5 | the vertical rate is independent | `par_y` 64, `scroll_y` 80 vs raw 20 (x 9 both), equal |
| 6 | two layers scroll at different rates from one value | `bg[1]` 100@0.5 + `bg[0]` 100@1.0 vs raw 50 + raw 100, equal |
| 7 | a reset PPU leaves the rate off | `par_on` 0 on both layers |
| 8 | `parallax=1.0,0.5` parses | 256, 128; y follows x |
| 9 | 0.25, x:y, 0, 4.0 | 64; 256:128; 0; 1024 |
| 10 | bad records refused | 8 of 8: 3 layers, junk, 5, trailing comma, `0.5x`, five decimals, empty, empty y |
| 11 | no record | `n_par` 0, manifest still parses |

`ctest` 28/28. Demo: `./build/parallax_demo /tmp/parframes 240` — two 64x32-tile
layers, far ridge and clouds at 0.5, ground/trees/floating block at 1.0, one
camera value 0..478 px; contact sheet taken at frames 0/80/160/239.

## Still open

- **Two layers is what the PPU has.** `MS_MAX_BG` is 2 in the text and rich
  modes; a third layer is a mode change, not another record entry.
- **The far layer shares `pal_bg`.** A layer with its own bank works through
  `pal_slot` (PLAT-036) but there is no `back_pal` asset yet.
- **Affine modes** scale the same `scroll_x/y`, so the rate applies there too;
  no cart uses it yet.
- **Horizontal wrapping only.** Both layers wrap on the map's power-of-two
  width; a layer taller than the screen wraps in y as before.
