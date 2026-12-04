# 20 — The link fabric

Normative for block-to-block messaging. Frames are Mosaic's MSP/1 (`ms_link.h`), unchanged:
`A5 5A | ver | type | node | seq | len LE16 | payload | crc16`. What this spec adds is **service
multiplexing, delivery classes and the tick contract** — the three things that decide whether a
game on the P4 and a scanout on the CYD are the same instrument or two computers disagreeing.

## 20.1 One physical link, many services

The `node` byte addresses a device. Service identity lives in the first two bytes of the payload:
`u16 svc | body`. Services are dense integers assigned at build time from the manifest
(`MS_SVC_*`), so a route is a `(node, svc)` pair and a 4-byte header — no string parsing at 60 Hz.

Frame classes, and what happens when one is late:

| Class | Types | Late behaviour | Retransmit |
|---|---|---|---|
| **Deadline** | `DISPLAY_DELTA` | dropped; the next frame supersedes it | never |
| **Timestamped** | `AUDIO_EV` | held one frame, then played with a late marker | never |
| **Ordered** | `INPUT_EV`, `SHELL_CTL` | queued, bounded to 4 frames of latency | on NACK |
| **Bulk** | `FS_REQ/RSP`, `NET_RSP` | fragmented, interleaved | on NACK, credit-based |

The display delta is the only traffic with a hard deadline, and 320×240 with two layers plus
sprites compresses to ~420 B/frame (Mosaic's own measurement on `libpokegear`). At 60 Hz that is
25.2 kB/s. A 2 Mbaud UART carries 200 kB/s, so display is 13 % of the wire and nothing else can
starve it as long as the scheduler is class-aware.

## 20.2 The tick contract

There is exactly one clock: the core's frame counter. Every message that affects presentation
carries the tick it belongs to.

- **Display**: `DISPLAY_DELTA { tick, ops[] }`. The receiver applies the newest tick it has; if two
  frames arrive between scanouts it applies the later and drops the earlier without a NACK. A
  display that is one frame behind is correct; a display that *interpolates* is not, because
  determinism is the sync contract.
- **Audio**: events carry `{ tick, sample_offset }`. The audio node converts on its own PLL-free
  clock and holds a two-tick ring. This is why audio can move hosts without resynchronising a game
  (Mosaic D1) — the contract is timing, not co-location.
- **Input**: the *sampling* tick is stamped where the pad is read, not where the core receives it.
  The core applies an event at the first tick greater than its stamp and never at "arrival time".
  Without that quantisation, the same physical play produces different frame hashes and the
  rollback/suspend contract dies. **This is the single most important rule in this document.**
  Pad sampling runs at 500 Hz on the node that owns the expander; edges are coalesced to one
  event per tick with a final state, so a 60 Hz consumer sees at most one press per button per frame.

## 20.3 Framing and flow control

- MTU 4096 (Mosaic's `MS_LINK_MTU`); bulk payloads fragment at 256 B so a 4 KB filesystem read
  cannot occupy the wire for 2 ms ahead of a display frame. At 2 Mbaud a 256 B fragment is 1.3 ms;
  a display frame is 2.2 ms. Worst case queueing is therefore one fragment, not one transfer.
- Credits: bulk senders hold a window of 8 fragments per peer. `ACK` carries the next expected
  fragment and the free window. A sender that exhausts credits waits; it never spins.
- Sequence numbers are per `(node, class)`; a gap in a deadline class is normal, a gap in ordered
  is a NACK after 2 frames (~33 ms).
- CRC is per frame, not per message; a corrupt fragment fails the message and only ordered/bulk
  retry.

## 20.4 Budget, with the numbers we actually have

| Traffic | Bytes/s | Share of 2 Mbaud |
|---|---|---|
| Display delta, 60 Hz | 25,700 | 12.9 % |
| Audio events (16 voices, dense) | 2,400 | 1.2 % |
| Input, 8 buttons, 500 Hz sampled / 60 Hz sent | 900 | 0.5 % |
| Shell/UI control | 400 | 0.2 % |
| **Reserved** | **29,400** | **14.8 %** |
| Bulk left for FS and net | ~140,000 | 70 % |

A 64 MB cart over this link is 4.5 minutes — which is why games are loaded from SD on the core and
the *cartridge* is read by the core, not streamed to the display. Bulk is for assets, thumbnails,
screenshots and saves, where a second is irrelevant.

**Transport abstraction.** `ms_xport_t` has `send`, `recv`, `poll`, `stats`. UART (2 Mbaud,
IO22/IO35 on the CYD per D7) is the reference; SPI is a drop-in with the same frame format for
future boards; USB CDC is the host/debug transport. Nothing above the transport knows which one is
under it.

## 20.5 Failure behaviour

| Fault | Behaviour |
|---|---|
| Link silent for 250 ms | display keeps the last frame; core shows a "display offline" overlay on next connect; game keeps simulating (audio may continue locally if co-located) |
| Display node reboots | it re-HELLOs, receives a keyframe (full register state + OAM + palettes, ~3 KB), resumes in ≤ 3 frames |
| Core reboots mid-game | display clears to the boot animation; the game is gone — cart saves are on SD and the shell offers resume only if a snapshot exists |
| CRC storm (>5 % for 1 s) | link downgrades to a lower baud (1 Mbaud, 460800) and logs it; never silently drops to a lower frame rate |
| Layout/route mismatch | hard stop at boot with a readable error on the display, because a version skew between block and consumer is otherwise a two-hour debug |

## 20.6 Keyframe and state

`MS_LINK_KEYFRAME` carries the full PPU register state, palette banks, all claimed layers and all
live OAM entries. It is generated from the same serialiser as the delta, not by a second code path
— the delta is literally the diff of two keyframes, and a test asserts `keyframe ⊕ deltas == keyframe`.
