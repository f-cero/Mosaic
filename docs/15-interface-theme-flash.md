# 15 — Interface, themes, flash

## `interface.json`

The home screen is data: a list of panels, each with a rect in PPU-16 pixels, a title, a
module id, and bindings to that module's ops. The shell renders whatever the descriptor says,
so a console with a weather module and one without differ only in the file.

## Themes in carts

A theme is cart16 kind `30` (`THEME`): palette, font atlas reference, nine-slice frames, icon
set. `ms theme check` validates it, `ms theme pack` builds the container, `ms theme from-cart`
extracts it. A cart's theme is used for that game's in-game UI by default and can be installed
as the system theme as an explicit, reversible action. **Every new game project ships the
default theme**, so "the game looks like nothing" is never the default state.

## It must boot

| Failure | Behaviour |
|---|---|
| missing or corrupt SD | built-in theme, no user media, shell fully usable |
| bad `interface.json` | previous good copy from A/B, else factory layout |
| brown-out mid-write | A/B slots with CRC; the older slot is never touched |
| bad cart CRC | cart refused with a message, shell keeps running |

The factory theme is compiled into the shell (~90 KB), so the first frame never waits on a
filesystem and lands under 400 ms.

## Detect and flash

`ms detect ports.json` enumerates USB serial ports, matches known VID/PID pairs, and probes
each one. Confidence is reported, never guessed:

- `handshake` — the board answered and identified itself; safe to target.
- `bridge` — a generic USB-serial bridge, so the chip behind it is unknown.
- `none` — blank or foreign device.

Two identical boards with `bridge` confidence produce a question, not a coin flip. The flasher
writes the same bytes the build produced, verifies the ROM id (CRC32 over the image), and
leaves a recovery image in the other A/B slot.
