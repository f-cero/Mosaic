# Windows cart emulator: `mosaic-play`

`mosaic-play.exe` opens a Mosaic `.mcart` in a native Windows window. It links the same `mosaic_core` library used by the CLI/device path, so cart validation, VM updates, PPU output, MVID playback, MIDI synthesis and PCM1 mixing are shared—not reimplemented. The Windows shell is a thin GDI scanout, keyboard-input and `waveOut` audio adapter. It adds no third-party runtime dependency and is covered by the repository's Apache-2.0 license.

```powershell
build\mosaic-play.exe X:\mosaic\games\star-bunny-32\demo\star-bunny-32.mcart
```

The window uses nearest-neighbor scaling from the engine's 320×240 RGB565 output. Keyboard map:

| Key | Input |
|---|---|
| Arrow keys | UP/DOWN/LEFT/RIGHT |
| A or Z | A |
| B or X | B |
| Enter | START |
| Shift | SELECT |
| Space | Pause/resume |
| F12 | Save a PNG screenshot |
| Esc | Quit |

For CI and deterministic smoke tests, the GUI executable also has a noninteractive mode:

```powershell
build\mosaic-play.exe --selftest X:\mosaic\games\star-bunny-32\demo\star-bunny-32.mcart
```

It validates and loads the cart, runs 2,401 frames, checks the VM error state, and exits with a testable status. CTest runs this against the Star Bunny 32 demo on Windows. It does **not** emulate ESP32 firmware, a boot ROM, or a `.mrom`; it is a host runtime for cart assets. Device firmware/build/flash tests remain separate and require ESP-IDF plus a real board.
