# Open House — Game Design Document v0.1

**Logline:** A room you host, a character you dress, and nothing to buy.

**Status:** design draft. No code, no art, no cart. **`Open House` is a
placeholder working title**, chosen because the game's whole premise is "the
door is open, come in". It has had no clearance pass.

---

## 0 · Original brief (verbatim)

> And let's round out this batch with a fun avatar based isometric view online
> social interaction game combining dress up elements with group activities,
> like Mario Party meets Habo Hotel and games like Hello Kitty Online or
> Ragnarok Online and Maple Story, with no paid content and no "shops" or
> limited edition of anything, because rarity of an outfit isn't important,
> it's the interactions and community.

---

## 1 · What this is

An isometric, avatar-based social space with a dress-up layer and structured
group activities. The genre reference set (Habbo Hotel, Hello Kitty Online,
Ragnarok Online, MapleStory) is a *furniture and costume* tradition; the activity
layer is Mario Party's — short, rule-bound, four-player minigames with a score
at the end.

The design has exactly one commercial rule, and it is architectural rather than
editorial:

**There is no shop, no currency, no drop table, no limited edition, and no
rarity.** Every garment in the game exists at ship, is obtainable by playing,
and is obtainable by every player on the same terms. Nothing is time-gated.
Nothing is rotated. Nothing is retired.

That is not a values statement bolted onto a shop — it deletes the entire
economy subsystem, its server tables, its client UI, its support burden, and
its reason for a seasonal content treadmill. What remains is the part the brief
actually wants: **interactions and community.**

## 2 · Why "no shop" changes the architecture, not just the tone

| With an economy | Open House |
|---|---|
| Item ownership rows, currency ledger, purchase verification | Item *unlock* flags, one per avatar, set by achievement |
| Server must be trusted with money ⇒ central operator ⇒ hosting bill | No money ⇒ no central operator is required |
| Scarcity needs login-tracking, rotation timers, region rules | Acquisition is deterministic: do the thing, get the garment |
| Cosmetics must be *visible* to sell ⇒ forced LOD/showcase systems | Cosmetics are for the room, not for a storefront |

The hosting consequence is the important one. With nothing to transact, a room
can be **hosted by a player** — on the console itself over WiFi, or on any
always-on box on the same LAN — and the official project never has to run a
service, never has a bill, and never has a reason to shut a room down. This is
the same topology question `docs/23-network-topologies.md` splits in two:
**Topology A (authoritative hub)** is the room; the player who hosts it owns it.

## 3 · Core loop

```
DRESS (outfit layers, no stats, no rarity)
   ↓
SOCIALISE (rooms, emotes, proximity voice-less chat, sitting, props)
   ↓
ACTIVITY (4-player minigame, 90-180 s, score shown, no reward but the score)
   ↓
UNLOCK (a garment for having played it — deterministic, not random)
   ↓
DRESS …
```

The loop has no failure state and no grind target. Play is the point.

## 4 · Structure

- **Rooms** — isometric spaces, player-hosted, 2-8 occupants. A room is a
  cartridge-loadable scene plus a furniture set, so a player can author one in
  Mosaic Studio and host it. Room authoring is the community content engine.
- **Activities** — 16 minigames at ship, 4-player, no combat. Party-game
  vocabulary: timing, memory, cooperation, mild sabotage.
- **Wardrobe** — 8 avatar layers (body, hair, top, bottom, shoes, hat,
  accessory, held prop), 12 palettes each. Unlocks are per-achievement.
- **Common spaces** — 3 official persistent rooms shipped with the cart, usable
  offline with local avatars for players with no network.

## 5 · Content budget (platform-honest)

| Item | Budget | Note |
|---|---|---|
| Projection | Isometric, 2:1 diamond tiles, pre-rendered | No perspective maths per frame |
| Playfield | 320×240 | Room floor ≈ 10×10 tiles visible |
| Avatar | 24×32 paper-doll, 8 layers, 4 facings | Layer count × facing = OAM pressure; see §6 |
| Occupants | 8 avatars × ~10 OAM = 80 of 128 entries | Leaves 48 for furniture and effects |
| Audio | MIDI only, 16 voices, no PCM | Ambient loops are MIDI, not streamed |
| Cart | ≤ 4 MB | Effects and chat strings, not textures |

**Chat has no text input.** The console has a d-pad, four face buttons, two
shoulders, start/select and two rotary encoders — no keyboard. Chat is therefore
**phrase-based**: a radial phrase wheel driven by an encoder (the platform's own
oddity turned into a social verb), plus emotes. This is a design constraint that
turns out to be a feature: it removes the moderation surface that made Habbo's
chat a liability.

## 6 · What is blocked

- **Networking (Topology A)** — `docs/23` states plainly that no code implements
  either topology and networking is its own unscheduled project. A social game
  *is* networking. This project cannot begin in earnest before that lands.
- **Persistence** — rooms and unlock flags need save memory, unimplemented
  (`docs/07`).
- **OAM budget** — 8 avatars × 8 layers exceeds the sprite table if every layer
  is a separate entry. Requires either layer compositing into a cached avatar
  cell, or a hard cap of 4 visible layers per avatar at distance. Unresolved.
- **FR-2 (sprite track)** — needed for walk cycles and emotes.

## 7 · Milestones

| # | Milestone | Definition of done |
|---|---|---|
| M0 | Scaffold | Folder, this doc, FEATURE-REQUESTS, mountable empty cart |
| M1 | Room renderer | One isometric room, 1 local avatar walking, 60 fps |
| M2 | Paper doll | 8 layers composited, 4 facings, live outfit swap |
| M3 | Offline slice | One room + one minigame + 4 local avatars, no network |
| M4 | Hosting | Topology A room host, 2 clients, state sync at 10 Hz |
| M5 | Content | 16 minigames, wardrobe unlock table, room authoring |

## 8 · Open questions

1. **Who runs the always-on room?** Player-hosted is the only answer consistent
   with "no shop", but a handheld sleeps. Options: room lives while the host
   plays; a headless host build for a spare box; or rooms are ephemeral and the
   community coordinates out-of-band. Undecided.
2. **Moderation without text input** — phrase chat removes most abuse vectors,
   but avatar names and room names remain free-form? If so they need a filter,
   which needs a list, which is centralised. Possibly names are chosen from a
   generated dictionary — a real constraint worth prototyping.
3. **Does "no limited edition" survive contact with events?** An anniversary
   garment that everyone gets *forever* is fine. One that expires is not. Written
   down now so it cannot creep in later.

## 9 · Naming & legal flags

- `Open House` is a placeholder and collides with real-estate vocabulary; it is
  a descriptive phrase, weak as a mark.
- The brief cites Habbo Hotel, Hello Kitty Online, Ragnarok Online, MapleStory
  and Mario Party as references. Those are other companies' marks and none may
  appear in the product. The *isometric social space* and *party minigame* forms
  are not protected; specific characters, sprites and names are.

## 10 · Standing notes (added 2026-12-22)

- **Resolution:** 320×240 native; no QFA justification exists for this game.
- **Networking is Wi-Fi only.** LoRa is not used and is a poor fit — proximity
  social play is short-range and chatty, which is the opposite of what LoRa does
  well. No LoRa feature will be added here.
- **Content tier:** Green (`docs/32`) — and it must stay Green; that is the
  brief's own standard.
- **Task ledger:** `TODO.md` in this folder; platform items in `/TODO.md`.
