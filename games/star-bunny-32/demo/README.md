# Star Bunny 32 — Mosaic host demo

This directory is the working demo cart for the CYD/Esper target.

## Contents

- `star-bunny-32.mpj` — QFA project (160×120 encoded, doubled to 320×240 on display).
- `star-bunny-32.mcart` — built Mosaic cart (~1.08 MB, below the 4 MB cart budget).
- `assets/opening_30s.mvid` — exactly 30 seconds (1,800 frames at 60 fps), QFA 160×120, 8bpp; a 17-shot `.mvj` screenplay cut: three idents, dove wipe, colony/wedding, strike, Hamilton's reaction, run/pod, kiss, separation, fighter-bay reveal, sobbing, unwrap, lone fighter and title. It uses reviewed still masters and Mosaic PPU pan/fade; actor actions are still storyboard holds rather than layered animated sprites.
- Verified browser preview: `output_30s/opening_30s.html`; decoded contact sheets are `output_30s/screenplay_contact_8bpp_1.png` through `_3.png`.

## 30-second cue sheet

| Time | Beat |
|---|---|
| 0–4 s | Seven Arms ident; Burning World ident |
| 4–5 s | Black beat; dove wipe |
| 5–8 s | Calliopea vista; wedding and ceremonial flyover |
| 8–11.5 s | Emelia's forced smile; wrong-color strike |
| 11.5–14.5 s | Hamilton realizes; run toward pod |
| 14.5–19 s | Goodbye kiss; pod separates; fighter-bay whiplash |
| 19–26.5 s | Emelia sobs; six-second colony unwrap climax |
| 26.5–30 s | Lone hostile fighter; title and empty crew slots |
- `assets/title.png` — Emelia wedding-dress title portrait, three empty crew slots.
- `assets/flight.png` — Calliopea vector-range chase corridor.
- `assets/ships.svg` → `.ppv` → `.png` → `ships_rgba.png` — player fighter and enemy billboards. Enemy frames are generated from the same hull with SVG perspective scaling; controls select bank/aileron-roll frames.
- `assets/radio_line.pcm` — one 4.56-second original generated voice line as PCM1, mixed from flash-resident cart data.

## Host build / run

On Windows the native `build\mosaic-play.exe` emulator can open this cart directly:

```powershell
build\mosaic-play.exe X:\mosaic\games\star-bunny-32\demo\star-bunny-32.mcart
```

Controls: arrows move, A/Z fire, B/X aileron roll, Enter START, Shift SELECT,
Space pauses, F12 saves a screenshot, Esc quits. The emulator uses Mosaic's real
core and QFA rendering; it emulates the `.mcart`, not ESP32 firmware.

From `X:\mosaic`:

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;C:\msys64\usr\bin;' + $env:PATH
cmake --build build -j4
build\mosaic.exe build X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mpj -o X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart
build\mosaic.exe validate X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart
build\mosaic.exe run X:/mosaic/games/star-bunny-32/demo/star-bunny-32.mcart --frames 2401 --json --shot 1799=X:/mosaic/games/star-bunny-32/demo/output_30s/end_intro.png --shot 1850=X:/mosaic/games/star-bunny-32/demo/output_30s/title_idle.png --shot 2399=X:/mosaic/games/star-bunny-32/demo/output_30s/attract.png
```

Input script mapping: A skips the opening and fires; START enters playable flight from title; arrows move the ship; B performs a short aileron roll; SELECT returns to title. Ten idle seconds on the title screen starts a live attract-mode combat sequence. The attract pass returns to title after 30 seconds.

## Current limits

- The local host-run cart has been built and exercised. The Windows `mosaic-flash build` path is now native (`cmd.exe` + ESP-IDF `export.bat`/`idf.py`); the Windows fake-IDF integration test validates module refusal, `flash_args` offsets, `.mrom`, metadata sidecar, and byte-identical rebuilds. A real IDF build and CYD flash remain unverified because ESP-IDF is not installed. The CH340 bridge is enumerated but only identifies as a serial bridge; it does not identify the chip. Do not treat the host `.mcart` as an ESP flash image.
- `ports/esp32/ms_port_esp32.c` is still a partial port skeleton: CYD panel initialization, touch controls, and the onboard speaker/I2S/PWM initialization need a board-specific firmware entry point. The sample/mixer path works in the host engine, but hardware audio is not yet verified.
- The available touch / four-way controls may vary by CYD revision. Verify the exact board revision and pinout before wiring a touch driver or flashing firmware.
