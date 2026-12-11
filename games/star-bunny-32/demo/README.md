# Star Bunny 32 — Mosaic host demo

This directory is the working demo cart for the CYD/Esper target.

## Contents

- `star-bunny-32.mpj` — QFA project (160×120 encoded, doubled to 320×240 on display).
- `star-bunny-32.mcart` — built Mosaic cart (currently ~386 KB).
- `assets/opening.mvid` — 6-second, 60-fps sequence made from three Mosaic-composed 2-second plates: Seven Arms, Burning World, Calliopea.
- `assets/title.png` — Emelia wedding-dress title portrait, three empty crew slots.
- `assets/flight.png` — Calliopea vector-range chase corridor.
- `assets/ships.svg` → `.ppv` → `.png` → `ships_rgba.png` — player fighter and enemy billboards. Enemy frames are generated from the same hull with SVG perspective scaling; controls select bank/aileron-roll frames.
- `assets/radio_line.pcm` — one 4.56-second original generated voice line as PCM1, mixed from flash-resident cart data.

## Host build / run

From `X:\mosaic`:

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;C:\msys64\usr\bin;' + $env:PATH
cmake --build build -j4
build\mosaic.exe build X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mpj -o X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart
build\mosaic.exe validate X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart
build\mosaic.exe run X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart --frames 1280 --json
```

Input script mapping: A skips the opening and fires; START enters playable flight from title; arrows move the ship; B performs a short aileron roll; SELECT returns to title. Ten idle seconds on the title screen starts a live attract-mode combat sequence. The attract pass returns to title after 30 seconds.

## Current limits

- The local host-run cart has been built and exercised. CYD flashing is not yet verified: ESP-IDF is not installed and the native `mosaic-flash build` Windows backend refuses because it requires a POSIX shell. The CH340 bridge is enumerated, but identifies only as a serial bridge; it does not identify the chip. Do not treat the host `.mcart` as an ESP flash image.
- `ports/esp32/ms_port_esp32.c` is still a partial port skeleton: CYD panel initialization, touch controls, and the onboard speaker/I2S/PWM initialization need a board-specific firmware entry point. The sample/mixer path works in the host engine, but hardware audio is not yet verified.
- The available touch / four-way controls may vary by CYD revision. Verify the exact board revision and pinout before wiring a touch driver or flashing firmware.
