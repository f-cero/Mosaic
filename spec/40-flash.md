# 40 — Flash planning and the flasher

## 40.1 The plan is a diff

`msflash plan <layout> --devices devices.json` produces, per attached device:

| Decision | When | Cost |
|---|---|---|
| `firmware` | the chip's block union for this release differs from what is on it | 15–60 s |
| `layout` | same firmware, different `layout.bin` CRC | ~1 s |
| `none` | both match | 0 |

The tool never flashes a whole chip to change a block's host. The device reports its firmware
build id and layout CRC in a 32-byte handshake (`MS_CMD_INFO`), so the diff is exact rather than
assumed.

## 40.2 Partition tables

Per chip, one table, three layouts (4 MB CYD and 16 MB P4 differ only in sizes):

```
nvs            0x9000    24 KB     credentials, calibration, boot count
otadata        0xF000     8 KB     which app slot
phy_init       0x11000    4 KB
factory        0x20000  1.5 MB     union firmware (no OTA on the CYD)
layout_a       0x1A0000   4 KB
layout_b       0x1A1000   4 KB
assets         0x1A2000  512 KB     built-in theme, fonts, boot animation
saves          0x220000  256 KB     console-home save images
carts          0x260000  rest      game library (CYD: 2 MB)
```

P4 capacity is larger; the same names, scaled. **Carts on the CYD are a fallback**, not the
default: the SD slot is on the P4. A CYD-only build stores games in `carts`.

## 40.3 Write order

1. `erase` only the regions being replaced — never a chip erase (it would take NVS credentials).
2. Write `layout` to the **inactive** copy, verify CRC by read-back, then bump the generation.
3. Write firmware to the inactive app slot where the chip supports OTA; otherwise write in place
   with a pre-erase and accept that a cut leaves the chip in bootloader download mode (recoverable
   by holding BOOT, which is why the UI says so before starting).
4. Verify by reading back and comparing CRC-32 of the written range; report bytes, seconds, and the
   resulting layout CRC.
5. Reboot into the new layout and wait for `MS_CMD_INFO`; a device that does not answer within 5 s
   is flagged, not silently declared good.

## 40.4 Recovery ladder

| Symptom | Recovery |
|---|---|
| Layout CRC bad on both copies | factory layout boots, shell offers "Repair" |
| Firmware boot-loops | bootloader stays in download mode for 3 s after 3 resets; flasher detects and reflashes |
| Device unresponsive | hold BOOT + tap RESET → ROM download mode, always available in silicon |
| Wrong chip selected | flasher reads the chip id before writing anything and refuses mismatches |

## 40.5 Serial transparency

The flasher speaks the ESP ROM protocol (via `esptool-js` in the renderer or `esptool` in the
Node bridge) and is explicit about port ownership: one process holds the port, the UI asks the
bridge, the bridge streams progress. Auto-detect by USB VID/PID and by the `MS_CMD_INFO` handshake
on an already-flashed device; never guess between two identical boards — ask which one, with the
port path and a "blink the LED" option.

## 40.6 UI states

`no device` → `detected (unknown firmware)` → `planned (N writes, ~T s)` → `flashing (per-device
progress)` → `verifying` → `done (layout CRC)` / `failed (reason, retry)`. Drag-and-drop is only
enabled in `planned`; dropping a block during a flash queues the edit and marks the plan stale
rather than mutating the layout mid-write.
