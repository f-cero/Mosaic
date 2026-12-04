# 30 — `interface.json` and `theme16`

The home screen is a **scene**, not an application: a declarative description of layers, layout,
motion and sound that the shell renders through the PPU register model. That keeps themes safe to
share (data cannot run code, cannot reach the network, cannot brick a console) and still lets them
use the full PPU — affine layers, per-scanline tables, windows, colour math, mosaic, palette
cycling and MVID tile video.

## 30.1 Two files, two owners

| File | Owner | Edited by |
|---|---|---|
| `/mosaic/system/interface.json` | the console's owner | hand, or the flasher's "device" tab |
| `/mosaic/themes/<id>/theme16` | the theme author | Mosaic Theme |

`interface.json` is the *device*: which theme, where games live, what the clock looks like, what to
do on boot. `theme16` is the *look*: art, layout, motion, audio. One can change without the other,
which is the point — a user who only wants their games in a folder never touches a theme.

## 30.2 `interface.json`

```json
{
  "format": 1,
  "theme": "orbit",
  "library": { "roots": ["/mosaic/carts"], "sort": "title", "recent": 8 },
  "boot": { "animation": "auto", "sound": true, "hold_ms": 0 },
  "clock": { "format": "24h", "timezone": "auto" },
  "display": { "brightness": 12, "idle_dim_s": 60, "idle_sleep_s": 300 },
  "power": { "battery_warn": 12, "battery_cutoff": 4 },
  "net": { "enabled": true, "ntp": "pool.ntp.org" },
  "overrides": [
    { "match": "starfall", "title": "Starfall", "art": "art/starfall.png", "order": 1 }
  ]
}
```

Rules: unknown keys warn, never fail (forward compatibility). Missing file = built-in defaults.
Malformed file = defaults + a one-line notice on the status bar, never a boot loop. `theme` may
name a directory or a bare `.theme16` file.

## 30.3 `theme16` is a cart16 container

This is the design's best economy: a theme uses **the same container, validator and packer as a
game cart** — the 20-byte `RT16` header, the 48-byte TOC, per-payload CRC-32, `MS_CART_F_EXT`.
`ms_cart_mount` already rejects malformed input before anything runs; the shell calls it on the
theme. One new kind:

| Kind | Name | Payload |
|---|---|---|
| 30 | `THEME` | `theme.json` (UTF-8, ≤ 64 KB) |

Everything else reuses existing kinds: `1 BG_TILES`, `2 BG_MAP`, `3 PALETTE`, `4 SPRITES`,
`6 BANK` (`.sbn`), `7 MIDI`, `11 MVID`, `12 MATRICES`. A theme is therefore inspectable with
`mosaic cart info`, hashable by CRC, and cannot contain a `PROGRAM` (kind 8 is rejected by the
theme validator — themes are not carts).

## 30.4 `theme.json`

```json
{
  "format": 1,
  "id": "orbit", "name": "Orbit", "author": "f-cero", "version": "1.0.0",
  "requires": { "ppu": 1, "mode": "rich", "sprites": 40, "mvid": true, "matrices": 2 },

  "palette": { "bg": 0, "spr": 1 },

  "layers": [
    { "id": "sky", "type": "affine", "asset": "sky", "scroll": ["t*2", "0"], "fade": 16 },
    { "id": "grid", "type": "tilemap", "asset": "grid", "scroll": ["t*8", "0"], "priority": 1 },
    { "id": "glow", "type": "sprite", "asset": "glow", "x": "160", "y": "96",
      "matrix": { "scale": "1+0.02*sin(t*0.5)", "rot": "t*0.1" }, "blend": "add" }
  ],

  "layout": {
    "landscape": {
      "focus":  { "x": 12, "y": 10, "w": 296, "h": 150 },
      "strip":  { "y": 178, "item": 56, "gap": 6, "visible": 5, "center": 160 },
      "title":  { "x": 16, "y": 164, "font": "ui", "scale": 2 },
      "status": { "x": 304, "y": 6, "align": "right" }
    },
    "portrait": { "...": "same keys, different rectangles" }
  },

  "motion": {
    "carousel": { "type": "spring", "stiffness": 170, "damping": 21, "snap": true },
    "focus": { "scale": [1.0, 0.74], "fade": [16, 10], "parallax": 0.25 },
    "launch": { "type": "mosaic", "steps": [16, 8, 4, 2, 0], "frame_ms": 40 }
  },

  "chrome": { "battery": true, "clock": true, "wifi": true, "sd": true, "cart": true },

  "sfx": { "move": "sfx/move", "confirm": "sfx/ok", "back": "sfx/back", "error": "sfx/no" },
  "music": { "menu": "music/title", "loop": true, "duck_db": -6 },

  "fallback": { "art": "sys/placeholder", "on_missing": "placeholder", "boot_timeout_ms": 900 }
}
```

### Layers

`affine` (one Mode-7-class plane, per-line table optional), `tilemap` (BG0/BG1 with per-line
scroll), `sprite` (a decorative sprite, affine by default), `mvid` (tile video; pans cost 16 B per
frame, fades 0 — the cheapest motion the hardware has). Layer `fade` is the PPU brightness register
0–16; `blend` maps to colour math add/sub/half.

### Layout rectangles

All values in native pixels (320×240 landscape, 240×320 portrait). The shell derives everything
else: item pitch = `item + gap`, visible count from `w`, focus scale from the distance to centre.
A theme that omits `portrait` uses `landscape` letterboxed — never an error.

### Motion

`spring` is integrated in 16.16 fixed point at 60 Hz; the theme gives stiffness and damping and the
shell clamps to a maximum of one item per 90 ms so a fast flick cannot skip the input queue. `snap`
rounds the resting position to item pitch. Transitions run as PPU state changes, not as framebuffer
blends, so they cost nothing extra.

## 30.5 The expression language

Values like `"t*8"` are compiled by the theme packer into a 4-byte opcode stream, not parsed at
runtime. Grammar is deliberately tiny:

- numbers, `t` (seconds, 16.16), `f` (frame), `i` (item index), `d` (signed distance from focus),
  `w`, `h`
- `+ - * /`, `sin cos abs min max clamp floor`, parentheses
- no variables, no assignment, no loops, no strings, no I/O, no memory beyond 8 slots
- bounded to 64 ops per expression; the compiler rejects anything longer

That is enough for parallax, breathing, rotation, palette cycling and per-line wobble, and it is
provably total: every expression halts in bounded time and cannot touch anything but the PPU
registers it is bound to.

## 30.6 Boot and fallback

Cold boot must not wait for the SD card (Mosaic D21: the shell renders in under a second).

1. Kernel starts `shell.ui` with the **built-in theme** — compiled into firmware, ~90 KB of
   tiles, no SD access. First frame on glass in < 400 ms.
2. SD mounts asynchronously; `interface.json` is read and validated.
3. If the named theme mounts and validates, the shell crossfades over 250 ms (palette fade + layer
   swap); if not, it keeps the built-in theme and shows a one-line reason on the status bar.
4. Library scan happens after first paint, in chunks, sorted as items arrive; the strip animates in
   rather than blocking.

A theme can therefore never produce a black screen or a boot loop. That is a hard requirement: the
home screen is the recovery surface, so it must be the most robust code in the console.

## 30.7 Budgets

| Resource | Limit | Note |
|---|---|---|
| Tiles per sheet | 1024 | 64 KB at 8 bpp |
| Palettes | 2 banks × 256 | BG and sprite |
| Sprites | 128 OAM | theme declares what it needs in `requires.sprites` |
| MVID clips | 4 MB total | shares the cart budget |
| Theme file | 16 MB | larger than a game cart is a smell |
| Theme JSON | 64 KB | packed, no whitespace |

## 30.8 Threats a theme cannot pose

No code (kind 8 rejected), no network (no API), no filesystem path outside its own package
(loader resolves asset names against the mounted TOC only), no unbounded loops (expression limit),
no OAM overflow (validator counts declared sprites), no palette overflow. A theme is untrusted
input by default because people will download them.
