# 46 — Settings: two homes, and no third

*2026-12-22. PLAT-024. The rule, the record, and the precedence between the
console and the game.*

## The rule

Anything that survives a power cycle lives in **one of two places**, and there is
no third:

| Home | Holds | Why there |
|---|---|---|
| **the save image** (`docs/35`) | how *this cart* feels: sensitivity per use, inverted axes, "I turned motion off in this game" | It is about the game, so it travels with the save — a memory card carried to another console keeps the feel |
| **the firmware configuration** (`device.conf`) | how *this console* behaves: `motion=off`, a global traffic-light `motion_sens=` | Comfort is about the person and the machine. A game must not be able to turn it back on |

Nothing else persists. Not a build-time constant that pretends to be a setting,
not a file next to the cart, not a static in the engine that quietly survives a
frame but not a reboot and *looks* like it does. If a value has to come back after
the power goes out, it is in one of the two rows above — and if it is in neither,
it does not persist, which is a decision and is written down as one.

The interesting case is the one the split exists for: **the two homes disagree.**
A player who feels sick playing with motion has turned it off on the console. A
cart that shipped `motion=on` in its own defaults must not win. So:

```
motion is available  =  NOT (cart prefs say off)  AND  NOT (device config says off)
sensitivity          =  the cart's save value, if it has one, else the device's
```

The cart owns feel; the console owns the veto. Either side can say off, and it
takes both saying on for motion to be on.

## The record

Sixteen bytes, version first, little-endian, and deliberately too small to grow
into an options menu:

```
0   u8   version = 1
1   u8   flags        bit0 = motion off for this cart
2   i16  sens[3]      aim, steer, fly — 256 = 1.0, 32..1024
8   i16  expo[3]      0 = keep the game's own expo
14  u8   invert_mask  bit n inverts use n
15  u8   reserved     must be 0
```

Three decisions worth stating, because each one is a bug avoided:

- **A version from the future is refused, not best-guessed.** A record whose
  version this build does not know reads as "no preferences" and the game keeps
  its defaults. Guessing is how an options screen resets itself and the player
  blames the game.
- **Reserved bytes must be zero** for the same reason, from the other direction:
  a byte with a meaning this build cannot see is not a record this build can
  honour.
- **Sensitivity scales the range, not the output.** Twice as sensitive reaches
  full lock in half the travel. Scaling the *output* would mean the last half of
  the wrist's travel does nothing, which is the feel players describe as "the
  gyro stops responding". And if a 4× setting would push full lock under the
  deadband, the deadband wins: an axis that can never leave zero is worse than
  one that is merely blunt.

Nothing here is a save game. A game that needs forty sliders stores its own body
in a slot with its own `fmt` — that is what the slot format is for — and reads
this record only for the part the console cares about.

## Where it sits in the image

`docs/35` describes the image; v3 adds one block and moves nothing else:

```
0    header (24 bytes, unchanged from v2)
24   pref[0]   32-byte preference record
56   pref[1]   32-byte preference record
88   copy[slot*2 + which], fixed stride
```

Two records, not one, for the same reason a slot has two copies: `hcrc` is the
last byte written, so a power cut during a settings write leaves the other record
authoritative and the player loses a preference, never the file. A record looks
like this:

```
0   u32  'PRF1'
4   u32  seq            newest valid record wins
8   u16  body length    <= 16
10  u16  crc16(body)
12  u16  hcrc           crc16 of bytes 0..11 — the commit word
14  u16  0
16  body[16]
```

The cost is 64 bytes of the image's 8192, taken out of the slot stride (about
eight bytes per copy), and it does not reduce the number of slots. That is the
whole trade: settings do not get a slot, because a slot belongs to the player's
progress and a settings screen that eats one of four save slots is a settings
screen nobody asked for.

## In a game

Once, at boot:

```c
ms_prefs_t prefs;
ms_prefs_default(&prefs);
uint8_t body[MS_PREFS_BYTES];
size_t   n = 0;
if (ms_save_prefs_read(&save, body, sizeof body, &n) == MS_SAVE_OK) {
    if (ms_prefs_decode(&prefs, body, n) != 0) ms_prefs_default(&prefs);
}
/* the console's own opinion, from device.conf */
ms_prefs_t dev;
ms_prefs_from_device(&device, &dev);

int motion_ok = ms_prefs_motion_on(&prefs, &dev);
```

Per use, when the game has already picked its preset:

```c
ms_axis_cfg_t steer;
ms_motion_preset(&steer, MS_USE_STEER);
ms_prefs_apply(&prefs, MS_USE_STEER, &steer);          /* player's range + invert */
int32_t axis = ms_motion_tilt_axis(&motion, &steer, 1);
```

`ms_prefs_apply` only touches the fields a player owns — full range, expo,
invert. Deadband and axis choice stay the game's, because "which wrist motion
steers" is design and "how far I have to bank" is comfort.

## From the shell

```
mosaic save prefs FILE                                # print what is stored
mosaic save prefs FILE --motion off                   # this cart, this player
mosaic save prefs FILE --sens steer=384 --sens fly=320
mosaic save prefs FILE --expo steer=128
mosaic save prefs FILE --invert fly                    # toggles
```

and on the console side, in `device.conf`:

```
motion=off          # this machine: motion unavailable, every cart
motion_sens=320     # this player's default range multiplier
```

`mosaic run CART --save FILE` reads the record before the first frame, prints it,
and honours `motion off` by not feeding the sensor at all — which is exactly what
the hardware does when the player flips the switch, so the scripted path and the
device path agree.

## Migration

A v2 image still opens, still reads and writes its slots, and answers
`MS_SAVE_E_PREFVER` — "save predates preferences (v3); re-init it to upgrade" —
for prefs. It is refused rather than written through a layout it does not have.
`mosaic save init` rewrites the image from the identity the caller supplies,
which is the only place that identity is known; `docs/35` says the same about v1
promotion, for the same reason: a half-migrated save is worse than an old one.

## Measured

`tools/prefs_test.c`, nine checks, all quoted from its own output:

| Claim | Number |
|---|---|
| a record round-trips, and nonsense is clamped not refused | `sens 5000 -> 1024`, `1 -> 32`, `999` stays `999`, invert mask `0xFF -> 0x07` |
| a version from the future, or a non-zero reserved byte, is refused | both decode `-1` |
| prefs live in the save image and survive a power cycle | image `v3`, header `88`, `sens steer 384`, `flags 01`, `invert 02` read back through a fresh handle |
| a prefs write cut at every byte is old-or-new | `24 offsets from +56, 0 unreadable` |
| sensitivity moves full lock, not the deadband | `512 -> 16000` mdeg, `128 -> 64000`, deadband `4000` unchanged; 4× on a 5° range gives `4001` (deadband + 1) |
| invert and expo are per use | `invert aim 0 fly 1`, `steer expo 128` |
| either side can veto motion | device off `0`, cart off `0`, neither `1`, device `motion_sens=384` reaches the record |
| a v2 image opens but will not take preferences | `open 0 (v2)`, `read -15`, `write -15` |
| an inspection handle cannot write | `-12` (`save was opened read-only`) |

The image grows by 64 bytes of header and keeps four slots: `mosaic save info`
on a v3 file reports `stride 1013, max body 973` (v2 was 1021 / 981).

End to end through the CLI, with the record set to motion off:

```
$ mosaic save prefs /tmp/p.msav --motion off --sens steer=384 --invert fly
/tmp/p.msav: prefs updated
/tmp/p.msav: motion off, sens aim 256 steer 384 fly 256, invert --f
$ mosaic run star-bunny-32.mcart --frames 120 --script bank.txt --save /tmp/p.msav
prefs: motion off, sens aim 256 steer 384 fly 256, invert --f
ran 120 frames, 1 entities (max 1), audio energy 0
```

No `motion:` line: the script fed the sensor and the player's record made the
run ignore it, which is what the hardware does when the switch is off.

## What is not done

- **No in-game options screen.** The record and the CLI exist; the UI that edits
  it with a d-pad is a shell feature, and the shell is not written.
- **`device.conf` is edited by hand or by the flashing tool.** There is no
  settings storage in the firmware config beyond the text file itself.
- **Preferences are per save id, not per slot.** Four save slots on one cart
  share one set of preferences, which is what a player means by "my settings".
- **Only motion settings are here.** Volume, screen brightness and the rest are
  the shell's business and would be a second record of the same shape, not a
  wider first one.
