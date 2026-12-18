# CYD Display Subsystem — Configuration Matrix, Probe Protocol & PPU Mapping

**Status:** reference for `f-cero/Mosaic` — `ports/esp32/`, `docs/06-porting-esp32.md`, `docs/16-flash-tool.md`. Consolidated 2026-12-17; the panel this describes is the CYD-class path, which is *not* the bench rig's P4 → ILI9341 i80 path (`docs/27-breadboard-build.md`) — see `docs/hardware/consolidation-2026-12-17.md`.
**Scope:** every display configuration a Mosaic user can plausibly receive when they buy "a CYD", how to identify it automatically at flash time, and which PPU-class features the panel controller can and cannot provide.
**Controller datasheets used:** ILI9341 V1.11 (Ilitek), ST7789V V1.3 (Sitronix).
**Legend:** `[DS]` verbatim from datasheet · `[COMM]` community-established, not in datasheet · `[HW]` must be validated on real hardware before trusted · `[CALC]` derived here.

---

## 0. Direct answers to the two questions that motivated this file

### 0.1 Are 33h and 37h both vertical, or is one horizontal?

**Both are vertical. There is no horizontal scroll register on either controller.**

| Command | Name | Axis | Meaning |
|---|---|---|---|
| `33h` | `VSCRDEF` — Vertical Scrolling Definition | **Vertical only** | Defines three bands: `TFA` (top fixed area), `VSA` (scroll area height), `BFA` (bottom fixed area), in **lines** |
| `37h` | `VSCRSADD` / `VSCSAD` — Vertical Scroll Start Address | **Vertical only** | Points at the frame-memory line that becomes the first visible line of the scroll area |

`[DS]` ILI9341 §8.2.26 / §8.2.30: "This command defines the **Vertical** Scrolling Area of the display"; 37h "describes the address of the line in the Frame Memory that will be written as the first line after the last line of the Top Fixed Area".
`[DS]` ST7789V §9.1.25 / §9.1.29 — same two commands, same vertical semantics.
`[DS]` ST7789V `RDDST` (09h), bit ST14: **"Horizontal Scroll Status (Not Used)"** — the silicon itself confirms there is no horizontal scroll path.

**But horizontal pan is still available in hardware**, via axis transposition:

> Set `MADCTL` bit `MV` (D5, Row/Column Exchange) = 1. The panel's gate-scan axis is now the memory's *column* axis, so a step of `37h` moves content **left/right on the glass** instead of up/down.

`[COMM]` Bodmer (TFT_eSPI), issue #680: "Because it is a hardware function, **in landscape orientation you can only get left/right hardware scrolling**." That is exactly this mechanism — landscape = `MV`=1.

Consequences you must design around:

1. With `MV`=1, `TFA`/`VSA`/`BFA` count in **240** (the transposed axis), not 320.
2. With `MV`=1, `CASET`/`PASET` swap meaning — column addressing walks the long axis. Window helpers must branch on rotation.
3. You cannot have hardware pan on **both** axes simultaneously. `MV` picks one. The other axis is a software blit.
4. `[HW]` Validate the `MV`=1 scroll on both silicon families with the test in §7.3 — the datasheets define each register alone, not this combination, and `ML` (D4, refresh order) interacts with `TFA`/`BFA` ordering.

### 0.2 Can I get hardware zoom?

**No. Neither controller contains a scaler, resampler, or line buffer.** `[DS]` — the ILI9341 feature list contains a timing generator, oscillator, DC/DC, VCOM, gamma, inversion and CABC; no scaling block. ST7789V likewise (its `RGBCTRL`/`PORCTRL` adjust blanking, not scale).

There is also a structural reason it can never be done in-place: **GRAM is exactly one frame** (172,800 B = 240×320×18 bit). There is no second surface to read a source rectangle from, so no source→destination resample is physically expressible. Anything calling itself "hardware zoom" on this class of panel is doing pixel duplication in the host and paying SPI for it.

What you *can* do is covered in §6 — three partial wins (integer stretch by write amplification, axis-redirected stretch, free crop/letterbox) and one large architectural win (pan-after-zoom, where motion is free even though the zoom itself is not).

---

## 1. The configuration space

Every CYD-class board Mosaic may meet. The **pinout is identical across the 2.8" family** `[COMM]` — that is what makes probing tractable: only the controller, colour order, inversion and touch type vary.

| ID | Board | Controller | Touch | Backlight | Notes |
|---|---|---|---|---|---|
| `A` | ESP32-2432S028R, single USB (classic) | ILI9341 | XPT2046 (SPI) | GPIO 21 | the baseline "CYD" |
| `B` | ESP32-2432S028R / -2432S028, dual USB | ILI9341 | XPT2046 | GPIO 21 | most common current batch |
| `C` | dual USB, ILI9341, inverted | ILI9341 | XPT2046 | GPIO 21 | needs `INVON` (21h) |
| `D` | dual USB, ILI9341, RGB order | ILI9341 | XPT2046 | GPIO 21 | `MADCTL` BGR bit cleared |
| `E` | ESP32-2432S028R, ST7789 batch | ST7789V | XPT2046 | GPIO 21 | white screen under ILI9341 init |
| `F` | ST7789, alternate colour order | ST7789V | XPT2046 | GPIO 21 | RGB rather than BGR |
| `G` | ESP32-2432S028C | ILI9341 | **CST820 (I²C)** | GPIO 21 | capacitive |
| `H` | Guition JC2432W328R | ST7789V | XPT2046 | **GPIO 27** | *different board*, separate profile |

Universal display pinout for `A`–`G` `[COMM]`:

| Signal | GPIO | Bus |
|---|---|---|
| SCK | 14 | HSPI |
| MOSI / SDA | 13 | HSPI |
| MISO / SDO | 12 | HSPI |
| CS | 15 | HSPI |
| DC / RS | 2 | — |
| RST | *(tied to board reset)* | — |
| BL | 21 | PWM |
| Touch CLK / MOSI / MISO / CS / IRQ | 25 / 32 / 39 / 33 / 36 | separate SPI |
| Touch I²C (variant G) | SDA 27, SCL 22 | I²C |

**Unknowable-from-part-number:** controller family, colour order, inversion, and — on `G` — touch technology. These four are the entire probe target. Everything else (resolution 240×320, RGB565, 4-wire SPI, no TE pin, 320-line GRAM) is common to the whole family and can be assumed.

### 1.1 Fields the probe must emit

```json
{
  "schema": "mosaic.cyd.probe/1",
  "board": "A|B|C|D|E|F|G|H|unknown",
  "controller": "ili9341|st7789v|unknown",
  "controller_id": "009341",
  "resolution": [240, 320],
  "colmod": "rgb565",
  "colour_order": "bgr|rgb",
  "inversion": "off|on",
  "col_offset": 0,
  "row_offset": 0,
  "touch": "xpt2046|cst820|none",
  "backlight_gpio": 21,
  "spi_hz_max_verified": 40000000,
  "confidence": {"controller": "certain|probable|ambiguous", "colour_order": "..."},
  "notes": ["d3h_no_response"]
}
```

`confidence` is not decoration. Controller identity is *decidable* in software (§3). Colour order and inversion are **not** — no register reports them, and a mis-set `BGR` bit produces a perfectly valid, perfectly wrong picture. Ship them as `probable` from a per-controller default and expose a one-flag override.

---

## 2. Why probing works at all

Two properties make a flash-time probe reliable rather than a coin flip:

1. **Pins are fixed.** The probe ROM can always bring up HSPI on 14/13/12/15/2 without knowing anything. No pin hunting.
2. **The controllers answer differently to interrogative commands.** ILI9341 implements `D3h` (Read ID4), returning `00 93 41`. ST7789V's command table has no `D3h` at all — its ID path is `04h` plus `DAh/DBh/DCh` `[DS]`. A positive `D3h` reply is therefore *proof* of ILI9341; absence is only *evidence*, so a behavioural fallback is still required.

The probe does not need the panel to display correctly. It needs the panel to accept commands, and — for the decisive test — to hold a known pixel window.

---

## 3. Probe ROM — staged detection

Flash the probe as a **separate small app** (fits in a 1 MB factory partition, no PSRAM dependency). Run with Wi-Fi/BT off and CPU at 240 MHz so timing is deterministic. Emit exactly one line on UART0 at 115200 and repeat it 3× with 200 ms gaps so a resetting tool cannot miss it:

```
MOSAIC_PROBE {"schema":"mosaic.cyd.probe/1", ...}
```

### Stage 0 — bus sanity (no conclusion)

1. `SWRESET` (`01h`), wait 120 ms.
2. `SLPOUT` (`11h`), wait 120 ms.
3. `04h` `RDDID`, read 4 bytes.

If all bytes are `0x00` or all `0xFF` on three attempts → **MISO is dead or SDO unconnected**. Emit `controller:"unknown"`, `confidence.controller:"ambiguous"`, `notes:["miso_dead"]`, and stop. Do not proceed to guess: a controller that cannot be read cannot be configured reliably, and the tool should tell the user to check the board rather than ship a random init.

### Stage 1 — identity

| Test | ILI9341 | ST7789V | Weight |
|---|---|---|---|
| `D3h` Read ID4 | `xx 00 93 41` | no such command → `00`/`FF`/garbage | **decisive if positive** |
| `04h` RDDID | ID3 = `93h` | ID3 varies by module lot; often `85h`/`85`-class | corroborating |
| `DAh/DBh/DCh` | present (`RDID1..3`) | present (`RDID1..3`) | no discrimination |
| `09h` RDDST | present | present, `ST14`=0 | weak |
| `45h` GSCAN | present | present | **no discrimination** |

Note `45h` explicitly: *both* chips implement Get Scanline (ILI9341 §8.2.37, ST7789V §9.1.36), so it is a PPU asset on the whole family and never a probe signal.

```
if (d3h_third == 0x93 && d3h_fourth == 0x41)  -> controller = ili9341, certain
else                                           -> go to Stage 2
```

### Stage 2 — behavioural proof (the fallback that always works)

Run the same experiment under each candidate init, and let the GRAM tell you which one took.

For each candidate `C ∈ {ili9341, st7789v}`:

1. Apply `C`'s minimal init: `SLPOUT`, `COLMOD=0x55`, `MADCTL=0x00`, `DISPON`. Nothing else — no gamma, no power table. This is deliberately minimal so an unknown power block cannot stall the test.
2. Set window `CASET 0..3 / PASET 0..1` (a 4×2 patch at the origin).
3. `RAMWR` 8 pixels: `0xF800` red, `0x07E0` green, `0x001F` blue, `0xFFFF` white, then `0x0000` ×4.
4. Read back with `2Eh` `RAMRD` (first byte dummy) and compare against what was written, allowing per-channel tolerance of ±2 LSB in 5/6/6.
5. Verify `0Bh` Read MADCTL returns the `0x00` you wrote (proves the command set is coherent), and `0Ah` Read Pixel Format returns `0x55`.

```
readback matches            -> that controller is correct, certain
readback fails both times   -> controller = st7789v (probable), notes:["no_gram_read"]
```

The last branch is deliberate: **many ST7789 modules do not populate SDO / do not support `2Eh`**, so "cannot read back" is itself weakly diagnostic of ST7789. It is also why Stage 2 must never be the *only* test — pair it with Stage 3.

### Stage 3 — visible tiebreak (operator-assisted, last resort)

When Stages 1–2 are ambiguous, paint three full-screen fields in sequence — pure red, pure green, pure blue, 700 ms each — and print:

```
MOSAIC_PROBE_ASK Which field order did you see? [rgb|bgr|none]
```

* Field appears red-then-green-then-blue → `colour_order = rgb`.
* Fields appear blue-then-green-then-red → `colour_order = bgr`.
* Fields are wrong-but-consistent in a different way → `inversion = on`.
* No change / white / black → controller init failed; report `unknown`.

This is the only step that costs a human 5 seconds, and it is only reached when the board is genuinely unusual — a good trade.

### Stage 4 — touch and memory

Independent of display, and both auto-detectable:

* **CST820:** scan I²C (SDA 27 / SCL 22) for address `0x15` `[COMM]`. ACK → `touch:"cst820"`, board `G`. Read its firmware/version register to confirm it is not a random device at that address.
* **XPT2046:** on its own bus (25/32/39/33), issue `0xD0`/`0x90` and read; expect a plausible 12-bit value in 200..3900, not `0x0000`/`0x0FFF`. Also assert `CS` and sample `PENIRQ` (36) — it idles high, pulls low on touch.
* **PSRAM:** `heap_caps_get_total_size(MALLOC_CAP_SPIRAM)` → 0 means WROOM, non-zero means WROVER. `[COMM]` most CYDs are WROOM/4 MB.
* **Flash:** `esp_flash_get_size` — 4 MB typical, 8/16 MB on some lots.

### Stage 5 — SPI speed grading

Panels differ in how much overclock they tolerate, and this materially changes Mosaic's frame budget. Grade rather than assume:

```
for hz in [80M, 60M, 40M, 26M]:
    init at hz
    write a 240x320 pseudorandom RGB565 test frame (seeded LCG, regenerable)
    read back 64 sample windows
    if all match -> spi_hz_max_verified = hz; break
```

`[HW]` On modules without `2Eh`, this degrades to "40 MHz unless the user says otherwise". Never silently pick 80 MHz — it is out of spec on both datasheets (ILI9341 `twc` ≥ 100 ns write / ≥ 150 ns read; ST7789V similarly conservative) and marginal boards produce sporadic single-pixel noise that reads as a Mosaic bug.

### Stage 6 — persist

Write the JSON to NVS under `mosaic.cyd.probe` with a `probe_version` field, plus a CRC. On boot:

```
if (nvs has valid record && probe_version == firmware's) use it
else re-probe
```

Re-probing every boot is 300–800 ms and looks like a hang. Cache it, and add `mosaic run --reprobe` for when a user swaps boards.

### 3.1 Reference implementation sketch (ESP-IDF, raw SPI, no esp_lcd)

Deliberately avoids `esp_lcd` so it runs before a controller identity exists.

```c
#include "driver/spi_master.h"
#include "driver/uart.h"

#define PIN_SCK 14
#define PIN_MOSI 13
#define PIN_MISO 12
#define PIN_CS  15
#define PIN_DC   2
#define PIN_BL  21

static spi_device_handle_t s_dev;

static void lcd_cmd(uint8_t c) {
    gpio_set_level(PIN_DC, 0);
    spi_transaction_t t = { .length = 8, .tx_buffer = &c };
    spi_device_polling_transmit(s_dev, &t);
}
static void lcd_data(const uint8_t *d, size_t n) {
    gpio_set_level(PIN_DC, 1);
    spi_transaction_t t = { .length = n * 8, .tx_buffer = d };
    spi_device_polling_transmit(s_dev, &t);
}
static void lcd_read(uint8_t *out, size_t n) {
    gpio_set_level(PIN_DC, 1);
    spi_transaction_t t = { .length = n * 8, .rx_buffer = out };
    spi_device_polling_transmit(s_dev, &t);
}

/* D3h: dummy, version, 0x93, 0x41 on ILI9341 */
static bool probe_id4(uint8_t *buf) {
    lcd_cmd(0xD3);
    lcd_read(buf, 4);
    return buf[2] == 0x93 && buf[3] == 0x41;
}

static void minimal_init(void) {
    lcd_cmd(0x01); vTaskDelay(pdMS_TO_TICKS(120));      /* SWRESET */
    lcd_cmd(0x11); vTaskDelay(pdMS_TO_TICKS(120));      /* SLPOUT  */
    lcd_cmd(0x3A); { uint8_t p = 0x55; lcd_data(&p, 1); } /* COLMOD rgb565 */
    lcd_cmd(0x36); { uint8_t p = 0x00; lcd_data(&p, 1); } /* MADCTL  */
    lcd_cmd(0x29);                                       /* DISPON  */
}

/* Stage 2: 4x2 patch, write then read back */
static bool gram_roundtrip(void) {
    const uint16_t pat[8] = {0xF800,0x07E0,0x001F,0xFFFF,0,0,0,0};
    uint8_t w[16]; for (int i = 0; i < 8; i++) { w[2*i] = pat[i] >> 8; w[2*i+1] = pat[i] & 0xFF; }
    lcd_cmd(0x2A); { uint8_t p[4] = {0,0,0,3}; lcd_data(p,4); }
    lcd_cmd(0x2B); { uint8_t p[4] = {0,0,0,1}; lcd_data(p,4); }
    lcd_cmd(0x2C); lcd_data(w, 16);

    uint8_t r[18];
    lcd_cmd(0x2A); { uint8_t p[4] = {0,0,0,3}; lcd_data(p,4); }
    lcd_cmd(0x2B); { uint8_t p[4] = {0,0,0,1}; lcd_data(p,4); }
    lcd_cmd(0x2E); lcd_read(r, 18);           /* 2 dummy + 16 data */

    for (int i = 0; i < 8; i++) {
        uint16_t v = (r[2+2*i] << 8) | r[3+2*i];
        if ((v >> 11) != (pat[i] >> 11)) return false;   /* compare R channel */
    }
    return true;
}
```

Wire-up:

```c
spi_bus_config_t bus = {
    .mosi_io_num = PIN_MOSI, .miso_io_num = PIN_MISO,
    .sclk_io_num = PIN_SCK,
    .quadwp_io_num = -1, .quadhd_io_num = -1,
    .max_transfer_sz = 4092,          /* ESP32 DMA ceiling */
};
spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
spi_device_interface_config_t dev = { .clock_speed_hz = 10000000, .mode = 0,
                                     .spics_io_num = PIN_CS, .queue_size = 1 };
spi_bus_add_device(SPI2_HOST, &dev, &s_dev);
gpio_set_direction(PIN_DC, GPIO_MODE_OUTPUT);
gpio_set_direction(PIN_BL, GPIO_MODE_OUTPUT);
gpio_set_level(PIN_BL, 1);
```

`[DS]/[COMM]` Start at **10 MHz for probing** (the datasheet-legal rate) and only grade upward in Stage 5. `[COMM]` GPIO12 is the ESP32 `MTDI` strapping pin; `CS` idles high so the panel does not drive it at boot — do not defeat that, and do not add a pull-up on 12.

---

## 4. Flash-tool integration

`mosaic-flash` gains one subcommand. The whole point is that the ROM is built *after* the hardware is known, so `display.ppu16` is compiled against a concrete profile instead of runtime-branching on every pixel write.

```
mosaic-flash probe --port /dev/ttyACM0
    → flash build/probe.bin @ 0x10000
    → reset, read lines until /^MOSAIC_PROBE (\{.*\})$/ (10 s timeout, 3 retries)
    → parse JSON, write .mosaic/boards/<port>.json
    → print resolved profile + confidence

mosaic-flash build -o game.mrom --chip esp32 --modules core.vm,display.ppu16 \
                   --display-profile auto        # reads the cached probe
mosaic-flash go --board kitchen
```

Rules for the tool:

1. **Never build a ROM for an unresolved controller.** `--display-profile auto` with no cached probe must fail loudly, not default to ILI9341.
2. **Always provide `--display-profile ili9341|st7789v|...` as an explicit override**, and record the override in the ROM header so a support ticket can see it.
3. **Stamp the profile into the ROM**, not just the build. A cart moved to a second board should be able to report "this ROM was built for st7789v, but this panel is ili9341" rather than drawing garbage.
4. **Keep the probe image in the release artifacts** so a user on an unknown board has a one-command path.
5. `--display-profile ask` runs Stage 3 interactively and writes the answer back to the cache.

Suggested cache location next to the existing board records: `.mosaic/boards/<name>.json`, merged rather than overwritten so re-probing one field is possible.

---

## 5. Register map you can rely on across the family

Both controllers share this subset; code written against it runs on `A`–`H` unchanged.

| Cmd | Name | Mosaic use |
|---|---|---|
| `01h` | SWRESET | probe + recovery |
| `10h`/`11h` | SLPIN / SLPOUT | idle power; 120 ms wake before `29h` `[DS]` |
| `04h`,`DAh`–`DCh` | RDDID / RDID1-3 | probe corroboration |
| `09h` | RDDST | scroll-state check |
| `0Ah` | RDCOLMOD | verify pixel format |
| `0Bh` | RDMADCTL | verify rotation write |
| `12h`/`13h` | PTLON / NORON | partial-area mode |
| `20h`/`21h` | DINVOFF / DINVON | **fixes negative-image panels** |
| `2Ah`/`2Bh`/`2Ch` | CASET / PASET / RAMWR | windowed blits — the workhorse |
| `2Eh` | RAMRD | probe only; unreliable on ST7789 modules |
| `30h` | PTLAR | partial area rows |
| `33h`/`37h` | VSCRDEF / VSCRSADD | **hardware pan** |
| `34h`/`35h` | TEOFF / TEON | unusable on CYD — TE not routed |
| `36h` | MADCTL | rotation, mirror, BGR, **`MV` axis swap** |
| `3Ah` | COLMOD | `0x55` = RGB565 |

### 5.1 MADCTL values (Adafruit / TFT_eSPI convention) `[COMM]`

| Rotation | ILI9341 | ST7789V | Scroll axis on glass |
|---|---|---|---|
| 0 (portrait) | `0x48` | `0x00` | vertical |
| 1 (landscape) | `0x28` | `0x60` | **horizontal** (`MV`=1) |
| 2 (portrait inv) | `0x88` | `0xC0` | vertical |
| 3 (landscape inv) | `0xE8` | `0xA0` | **horizontal** (`MV`=1) |

`0x28`/`0xE8` set `MV`; that single bit is what turns `37h` into a horizontal pan and is the entire mechanism behind §0.1. Values assume **BGR** panels — clear bit D3 for RGB panels (profile `D`/`F`), which is exactly the mistake the probe cannot catch and `--display-profile` exists to fix.

---

## 6. PPU feature mapping

Mosaic's design rule #2 ("registers, not framebuffers") is the right instinct for this hardware, and the controller has more to offer than it first appears — but it has **no layers and no scaler**, so every pixel of every sprite crosses SPI.

| PPU feature | Hardware support | Where it must live |
|---|---|---|
| Nametable **vertical** scroll | **Yes — free.** `33h`+`37h` | controller |
| Nametable **horizontal** scroll | **Yes — free, via `MV`=1** | controller |
| Wrap-around scrolling (ring) | **Yes** — `TFA=BFA=0`, `VSA`=full | controller |
| Split-screen / raster parallax | **Partial** — poll `45h`, write `37h` mid-frame | hybrid, measure |
| Sprites / OAM / layer priority | **No** — no overlay, no second surface | band compositor |
| Palette / CLUT / indexed colour | **No** — `39h` idle mode is 8 colours, not a palette | software |
| Affine / scaling / rotation of a layer | **No** — no scaler | tile blitter (16.16) |
| Window / clipping / scissor | **Yes** — `CASET`/`PASET` | controller |
| Letterbox / partial display | **Yes** — `12h`/`30h` | controller |
| HBlank / VBlank interrupt | **No pin.** TE not routed | poll `45h` |
| Brightness / fade | **Partial** — `51h`/`53h` CABC, **not** the backlight | GPIO 21 PWM + CABC |
| Tear-free output | **No TE line** | `45h` polling, or accept tearing |

### 6.1 The free-scroll engine (this is the important one)

With `TFA=0, BFA=0, VSA=320` the scroll area is the whole GRAM and wraps. GRAM becomes a **320-line ring buffer of the world's vertical column** — structurally a NES nametable, except 240×320 RGB565 rather than tiles+palette.

Pan by one line: `37h` with the new start address. **One 3-byte command. Zero pixel bandwidth.** Motion is genuinely free; only *newly exposed* content costs SPI.

```c
/* world line W lives at GRAM line (W % 320) */
static uint16_t g_world_y;

static inline void pan_to(uint16_t world_y) {
    g_world_y = world_y;
    uint16_t start = world_y % 320;
    lcd_cmd(0x37);
    uint8_t p[2] = { start >> 8, start & 0xFF };
    lcd_data(p, 2);                 /* 3 bytes total, ~0.6 us @40 MHz */
}

/* after panning, refresh only the strip that entered the view */
static void pan_by(int16_t dy) {
    uint16_t old = g_world_y;
    pan_to(g_world_y + dy);
    int n = dy < 0 ? -dy : dy;                 /* lines newly exposed */
    if (n <= 0) return;
    uint16_t base = (dy > 0 ? old + 320 : g_world_y) % 320;
    for (int i = 0; i < n; i++)
        blit_line_to_gram((base + i) % 320, world_line(old + (dy > 0 ? 320 - n : 0) + i));
}
```

Cost of motion, measured in bytes on the wire:

| Pan amount | Pixel bytes | vs. full redraw (153,600) |
|---|---|---|
| 1 line | 480 | 0.3 % |
| 8 lines | 3,840 | 2.5 % |
| 32 lines | 15,360 | 10 % |
| 60 lines (1 s @60 fps) | 28,800 | 18.75 % |

`[CALC]` At 40 MHz (5.0 MB/s) a 60-line scroll is 5.8 ms/frame — comfortably inside a 16.7 ms frame budget, leaving ~11 ms for sprites and logic. **This is the single highest-leverage optimisation available on a CYD**, and it is why Mosaic should expose scroll as a first-class PPU primitive rather than a renderer detail.

Two hard constraints to respect:

* **The ring is exactly one screen tall.** You can pan anywhere in a 320-line world at zero cost, but a 1000-line level still needs streaming for every new strip. Hardware removes the *redraw* cost, never the *new content* cost. Document this so game designers do not assume infinite scroll.
* **The seam tears if you pan before the strip lands.** Poll `45h`; pan and refill inside V-blank. If you must pan mid-frame, pan in the same direction the gate scan runs (`ML`) so the exposed edge trails the beam.

### 6.2 Horizontal pan

Identical code with `MV`=1, `VSA` = 240, and `CASET`/`PASET` transposed. Add to the port:

```c
typedef struct { bool mv; uint16_t scroll_extent; } pan_axis_t;
/* mv == true  -> scroll_extent = 240, CASET addresses the long axis */
/* mv == false -> scroll_extent = 320 */
```

`[HW]` Verify on both chips (§7.3) before shipping: `MV`=1 changes what `TFA`/`BFA` and `ML` mean relative to the glass, and the datasheets do not describe the combination.

Because only one axis can have `MV`, choose per-game: a vertically-scrolling shooter wants `MV`=0; a side-scroller wants `MV`=1. Make it a build-time constant in the display profile so the band renderer can be compiled with the right axis rather than branching per line.

### 6.3 Raster effects without a TE pin

`45h` Get Scanline returns the current gate line `[DS]` (ILI9341 §8.2.37, ST7789V §9.1.36). That substitutes for the missing TE signal:

```c
static uint16_t scanline_now(void) {
    lcd_cmd(0x45);
    uint8_t r[3];                 /* 1 dummy + 2 data */
    lcd_read(r, 3);
    return ((r[1] & 0x01) << 8) | r[2];
}
/* wait for V-blank: line wraps to 0 */
static void wait_vblank(void) {
    uint16_t prev = scanline_now();
    for (int i = 0; i < 4000; i++) {
        uint16_t now = scanline_now();
        if (now < prev) return;
        prev = now;
    }
}
```

Each poll is a 1-byte command plus a 3-byte read — roughly 1 µs at 40 MHz, so a poll loop can run inside a frame but not hundreds of times. Budget **2–4 mid-frame `37h` writes per frame** for split-screen/parallax; per-scanline effects are not achievable over SPI. `[HW]` Validate that `GSCAN` keeps counting during `RAMWR` on your panel — some lots freeze it while a write is in flight.

This is also the honest answer to "tear-free": poll `45h`, then push the frame in the blanking window. It costs a few microseconds per frame and removes the horizontal tear band that otherwise appears at the top of a CYD when a frame straddles the refresh.

---

## 7. Zoom, concretely

No scaler (§0.2), so "zoom" splits into one free operation and three that cost bandwidth. Rank them by cost per unit of visible effect.

### 7.1 Free: crop and letterbox

`CASET`/`PASET` select a sub-rectangle of GRAM and `12h`/`30h` restrict which rows scan. So *zooming out into a window* (show 160×120 of the world at 1:1, centred, rest black) is free — but it is a crop, not a scale: fewer world pixels, same pixel size.

Use it for: minimap insets, debug camera, letterboxed QFA (already in Mosaic's spec) — but do not call it zoom.

### 7.2 Vertical integer stretch — cheapest real zoom

Duplicating a written line N times costs exactly N× pixel bytes and **no extra CPU**: the line buffer is transmitted twice.

```c
/* 2x vertical stretch while blitting: send each source line twice */
for (int y = 0; y < src_h; y++) {
    window_set(0, y * 2, w - 1, y * 2 + 1);
    push_pixels(line, w);
    push_pixels(line, w);
}
```

At 40 MHz a 2× stretch of 160 source lines is 160 × 240 × 2 B × 2 = 76.8 KB ≈ 15 ms/frame — a whole frame budget. Only viable for a *static* zoom (set the scale, paint once, then pan for free per §6.1). That combination — **scale once, pan forever** — is the correct architecture for this hardware and should be the documented idiom.

### 7.3 Horizontal integer stretch — via axis redirection

The costly direction is horizontal, because it needs per-pixel duplication. Redirect the axis instead: with `MV`=1 the *vertical* stretch routine becomes a *horizontal* stretch on the glass, and you write one line per duplicated column. Same byte count, same zero extra CPU — you pay in transposed band rendering, which the PPU already does per band.

`[HW]` This is the trick that most needs bench validation: it depends on `MV`=1 scroll and window semantics behaving as §0.1 predicts. Provide `make bench-zoom` producing a 3×3 chrome/albedo grid so a wrong axis is obvious in one glance.

### 7.4 Fractional zoom — software only

1.5×, 1.25× etc. need resampling with a 16.16 step, which fits Mosaic's fixed-point rule but has no hardware path. Do it in the tile blitter, into the band buffer, and accept that output quality is nearest-neighbour unless you add a small precomputed filter bank.

### 7.5 What to tell game authors

| Effect | Cost | Verdict |
|---|---|---|
| Scroll a 320-line world | ~free | use freely |
| Scroll, then redraw only the exposed strip | 0.3–19 % of a frame | the default idiom |
| Static zoom (integer, either axis) | one full frame | fine at scene change |
| Zoom + scroll | zoom cost once, scroll free | **the recommended pattern** |
| Animated zoom (per frame) | full frame each frame | not viable at 240×320 |
| Sprite scaling / rotation | software, per pixel | keep sprite counts low |

---

## 8. Bandwidth budget

`[CALC]` RGB565, 240×320 = **153,600 B/frame**.

| SPI clock | Bytes/ms | Full frame | Ceiling fps | Realistic fps (30 % overhead) |
|---|---|---|---|---|
| 10 MHz `[DS]`-legal | 1,250 | 123 ms | 8.1 | ~6 |
| 26 MHz | 3,250 | 47 ms | 21 | ~15 |
| 40 MHz (CYD default) | 5,000 | 30.7 ms | 32 | ~23 |
| 60 MHz | 7,500 | 20.5 ms | 48 | ~34 |
| 80 MHz `[COMM]` overclock | 10,000 | 15.4 ms | 65 | ~45 |

Three facts that constrain the design more than the clock does:

1. **ESP32 has no RGB/parallel LCD peripheral** (unlike S2/S3), so SPI is the only path and every pixel crosses the wire. `[COMM]`
2. **SPI DMA caps a single transaction at 4092 B** on ESP32 (`max_transfer_sz` defaults to 4092) `[COMM]`. A 240-px RGB565 line is 480 B; a 8-line band is 3,840 B — one descriptor. A full frame must be chunked into ≥38 transfers.
3. **GRAM is one frame**, so there is no off-screen compose surface; the band buffer must live in internal SRAM and be small (Mosaic's QFA 160×120 = 38.4 KB is a sensible ceiling against 520 KB shared with Wi-Fi).

Interaction with Mosaic's link: rule #2 says a full frame is 9.2 MB/s at 60 Hz and will not fit a 40 MHz link — correct, and the scroll engine is the strongest argument for the register-delta model, since motion becomes 3 bytes instead of 153,600.

---

## 9. Build-time profile struct

Rather than branching per pixel, compile one profile per target. Suggested shape for `ports/esp32/include/ms_port_esp32.h`:

```c
typedef enum { MS_PAN_ILI9341, MS_PAN_ST7789V, MS_PAN_UNKNOWN } ms_panel_ctrl;
typedef enum { MS_TOUCH_NONE, MS_TOUCH_XPT2046, MS_TOUCH_CST820 } ms_touch_kind;
typedef enum { MS_ORDER_BGR, MS_ORDER_RGB } ms_colour_order;

typedef struct {
    ms_panel_ctrl  ctrl;
    ms_touch_kind  touch;
    ms_colour_order order;
    bool           invert;
    uint16_t       col_offset, row_offset;     /* 0 for every CYD profile seen so far */
    uint8_t        madctl[4];                  /* per rotation */
    uint32_t       spi_hz;                     /* verified in Stage 5 */
    int8_t         bl_gpio;                    /* 21, or 27 for profile H */
    const uint8_t *init_seq;  uint16_t init_len;
} ms_display_profile;

extern const ms_display_profile ms_prof_ili9341;
extern const ms_display_profile ms_prof_st7789v;
extern const ms_display_profile ms_prof_cst820;   /* profile G, ILI9341 + I2C touch */
extern const ms_display_profile ms_prof_guition;  /* profile H, BL on 27 */
```

Profile tables, not `if` chains. The probe selects a table at flash time; the ROM carries the pointer.

---

## 10. Bench validation checklist

Nothing below is verified by reading a datasheet — run it on hardware before trusting any of it. `[HW]`

| # | Test | Pass condition |
|---|---|---|
| 1 | `D3h` on a known ILI9341 | bytes 3–4 = `93 41` |
| 2 | `D3h` on a known ST7789 | does **not** return `93 41` |
| 3 | Stage 2 roundtrip on both | written patch reads back, `0Bh` echoes `MADCTL` |
| 4 | `MV`=1 + `37h` | content moves **left/right**, not up/down |
| 5 | `MV`=1 scroll extent | `VSA`=240 pans the full width, no gap |
| 6 | `TFA=BFA=0, VSA=320` `37h` wrap | seam position matches `world_y % 320`, no black band |
| 7 | `45h` during `RAMWR` | scanline keeps advancing (else §6.3 is unusable) |
| 8 | `45h` at 40 MHz | < 2 µs per poll |
| 9 | Inversion | `21h` fixes a negative image; `20h` restores |
| 10 | BGR/RGB | `MADCTL` D3 toggles red↔blue as expected |
| 11 | Speed grading | 80/60/40 MHz recorded per board, no pixel noise at the chosen rate |
| 12 | CST820 probe | I²C `0x15` ACKs on profile G only |
| 13 | XPT2046 probe | plausible 12-bit values, `PENIRQ` toggles |
| 14 | NVS cache | second boot skips probe; `--reprobe` forces it |

---

## 11. Recommendations, ranked

1. **Make scroll a PPU primitive.** `33h`/`37h` turns motion into 3 bytes. It is the largest available win and it costs one register write.
2. **Probe at flash time, cache in NVS, stamp into the ROM.** Never build for an unresolved controller; always offer `--display-profile` as an override.
3. **Treat colour order and inversion as user-confirmable, not detected.** No register reports them; a 5-second Stage 3 is cheaper than a support ticket about a blue tomato.
4. **Compile per profile, don't branch per pixel.** Profile tables in `ms_display_profile`.
5. **Document the ring-buffer limit.** Pan is free within one screen height; anything larger streams. Game authors will otherwise assume infinite scroll.
6. **Use `45h` as the TE substitute.** It is present on both chips and it is the only way to get a clean frame edge on a CYD.
7. **Do not advertise zoom as a hardware feature.** Scale-once-then-pan is the honest idiom; per-frame zoom is not viable at this bandwidth.

---

## Appendix A — Sources

| Claim | Source |
|---|---|
| ILI9341 240×320, 262K, 720/320 drivers, 172,800 B GRAM, 3-/4-line SPI, `D3h`=`00 93 41` | [ILI9341 V1.11 datasheet](https://cdn-shop.adafruit.com/datasheets/ILI9341.pdf) §1–2, §8.2.26, §8.2.30, §8.2.37, §18 |
| ILI9341 electrical limits, `twc` 100 ns write / 150 ns read, −40…+85 °C | same, §18.1–18.3.4 |
| ST7789V 240×320, 262K, 720/320, SPI, `VSCRDEF`/`VSCSAD`, `GSCAN`, `ST14` "Horizontal Scroll Status (Not Used)" | [ST7789V V1.3 datasheet](https://newhavendisplay.com/content/datasheets/ST7789V.pdf) §9.1.25, §9.1.29, §9.1.36, §9.2 |
| CYD pinout, HSPI display bus, backlight on 21, XPT2046 on separate SPI | [witnessmenow/ESP32-Cheap-Yellow-Display PINS.md](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/PINS.md) |
| CYD variants, ILI9341 vs ST7789 batches, CST820 capacitive, Guition BL on 27 | [LCD Wizard: CYD ST7789](https://lcdwizard.com/boards/cyd-2432s028r-st7789), [CYD two-USB ILI9341](https://lcdwizard.com/boards/cyd-2432s028-2usb-ili9341) |
| Landscape ⇒ left/right hardware scroll only (`MV` transposition) | [Bodmer/TFT_eSPI issue #680](https://github.com/Bodmer/TFT_eSPI/issues/680) |
| ESP32 SPI DMA `max_transfer_sz` default 4092 B | [ESP-IDF SPI Master driver docs](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/spi_master.html) |
| ILI9341 module 65K colour, 230/190 cd·m⁻², 4-wire SPI | [LCDWiki MSP2807](https://www.lcdwiki.com/2.8inch_SPI_Module_ILI9341_SKU:MSP2807) |
| Mosaic architecture, link budget, QFA, design rules | [f-cero/Mosaic README](https://github.com/f-cero/Mosaic) |

## Appendix B — Register quick reference

```
Pan (vertical, MV=0)                 Pan (horizontal, MV=1)
  33h  TFA_hi TFA_lo  (0,0)            33h  TFA=VSA=BFA transposed
       VSA_hi VSA_lo  (01 40 = 320)         VSA = 00 F0 (240)
       BFA_hi BFA_lo  (0,0)
  37h  VSP_hi VSP_lo                   37h  VSP = world_x % 240

Init essentials                       Probe
  01h SWRESET   +120 ms                 D3h → 4 bytes, expect 00 93 41 (ILI9341)
  11h SLPOUT    +120 ms                 04h → 4 bytes, RDDID
  3Ah 55h  RGB565                       0Bh → MADCTL echo
  36h <rot>  MADCTL                     45h → scanline (1 dummy + 2)
  29h DISPON
  21h/20h INVON/DINVOFF (per panel)

Window                                 Effects
  2Ah  XS_hi XS_lo XE_hi XE_lo          12h PTLON   30h PTLAR  (partial area)
  2Bh  YS_hi YS_lo YE_hi YE_lo          51h/53h      CABC brightness
  2Ch  <pixels>                         44h          STE (needs TE pin — not on CYD)
```
