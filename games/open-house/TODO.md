# Open House — TODO

Atomic items. `PLAT-###` items live in the root [`TODO.md`](../../TODO.md).

Heaviest platform dependency in the batch, lightest renderer. **A social game
without a network is a dollhouse** — so this list is ordered to produce something
worth looking at offline while `docs/23` is still unstarted.

## P0 · Offline, and honest about it

- **OH-001** Isometric room at 320×240: 2:1 diamond tiles, one local avatar
  walking, 60 fps.
- **OH-002** Avatar compositing under the OAM cap: 8 layers × 8 occupants cannot
  each be a sprite entry. Resolve by cached cell or 4-layer distance LOD.
  *Done 2026-12-24 (docs/68, PLAT-068):* `ms_avatar` composites the 8 layers into
  one cached 64×64 cell = 1 OAM entry per avatar; 8 avatars on screen with
  measured sprite usage — 32 OAM entries/frame (8 avatars + 8 shadows + 16
  furniture) vs 72 naive, 5.0× fewer sprite tests; `mosaic_avatar` 19 checks.
- **OH-003** Paper doll: 8 layers, 4 facings, live outfit swap with no reload.
- **OH-004** Walk and emote animation via sprite tracks. Depends on PLAT-027.
- **OH-005** One activity: a 4-player timing minigame, 90 s, local players
  hot-seat. Proves the party layer without a network.

## P1 · Voice without a keyboard

- **OH-006** Phrase wheel on encoder 2: ≤ 24 phrases, ≤ 1.5 s to select.
  Encoder 1 is reserved for turning/aiming per `docs/33`.
- **OH-007** Emote set: 12 emotes, no text.
- **OH-008** Name generation from a dictionary, not free text — removes the
  moderation surface that makes phrase chat pointless if names are free-form.

## P2 · Rooms

- **OH-009** Room authoring in Studio: a scene plus a furniture set that exports
  as a loadable room. Depends on PLAT-029 for SVG furniture if used.
- **OH-010** Three official rooms shipped on the cart, playable offline.
- **OH-011** Persistence for unlock flags and room layout. Depends on PLAT-031.

## P3 · Online (blocked)

- **OH-012** Room host (Topology A). Blocked on PLAT-038.
- **OH-013** 2–8 clients, 10 Hz avatar state, join/leave without restart.
  Blocked on OH-012.
- **OH-014** Decide who hosts an always-on room: host device only, a headless
  build on a spare box, or ephemeral rooms. Record the decision.

## Standing constraints (never to be relaxed)

- **OH-015** **No shop, no currency, no drop table, no limited edition, no
  rotation, no retirement.** Any feature introducing scarcity is rejected at
  review, not debated. This is the brief.
- **OH-016** Rating: **Green** once PLAT-032 lands — and it must stay Green.
