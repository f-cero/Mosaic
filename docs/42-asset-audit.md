# 42 — Asset audit: what is real and what is a stand-in

*PLAT-005, 2026-12-22. Six carts, every asset, one verdict each.*

## Why this exists

A cart cannot currently say "this sprite is temporary". Nothing in the manifest,
nothing in `mosaic inspect`, nothing in the build warns that a game's art is a
stand-in — so a stand-in survives every review that only looks at whether the
cart runs. It always runs. PLAT-005 is the audit that makes the stand-ins
visible, and it deliberately produces ledger items rather than silent fixes: the
replacement art is a game-design decision, not a platform one.

## Method

Three measurements, all of them things a reviewer can re-run:

- **`md5sum` on every asset.** Identical hashes in different carts mean one
  file copied, not two assets authored. This is the finding that matters most,
  and it is invisible from the file listing alone (the sizes are the same, but
  so are the sizes of two different 320×240 images).
- **Unique colour count per image.** A 320×240 placeholder is 9–13 colours; an
  authored 16-colour background is 16. The count under-states authored art
  badly, but a *low* count is good evidence of a flat stand-in.
- **Asset counts and sizes from `mosaic inspect`**, because that is the view a
  player-adjacent tool has of a cart.

## What the numbers say

| asset | carts carrying it | md5 | verdict |
|---|---|---|---|
| `theme.mid`, 154 B | **all six** | `1a7fcb4c…` | one stub loop, copied six times |
| `level.png`, 320×240, 9 colours | full-send, lambda, open-house | `1a1a29e1…` | **one file, three games** |
| `player.png`, 32×16, 6 colours | full-send, lambda, open-house | `430a7ff2…` | **one file, three games** — 2 frames of 16×16 |
| `level.png`, 320×240, 13 colours | current-conflict | `07814c10…` | its own stand-in, still 13 colours |
| `player.png`, 32×16, 7 colours | current-conflict | `34a6cd40…` | its own stand-in, 2 frames |
| `player.png`, 208×16, 16 colours | unbalanced | `7fe5cbc7…` | **authored**: 13 frames, one per animation slot |
| `room.txt`, 1217 B | unbalanced | `85f190ac…` | **authored**: hand-built level, parsed to a 40×30 grid |
| `opening` MVID, 772 KiB | star-bunny-32 | — | **authored** |
| `radio_voice` PCM, 292 KiB | star-bunny-32 | — | **authored** |
| three 256×192 backgrounds, 16 colours | star-bunny-32 | — | **authored** |

Two carts out of six have art made for them: `unbalanced` (the platformer, whose
player sheet has one frame per animation slot the runtime can ask for) and
`star-bunny-32` (whose opening and radio voice are the real thing). The other
four carry a starter cart.

## The four offenders, precisely

**full-send, lambda-of-doom-tournament, open-house — one shared starter cart.**
The level, the player sheet and the music are byte-identical across all three.
Only the manifest differs: title, rating, and which GDD claims the build. Full
Send is a racing game whose cart contains a 2-frame 16×16 walker on a single
screen of 9 colours; Lambda is a first-person shooter whose cart contains the
same file; Open House is an isometric social space whose cart contains the same
file again. None of the three cart documents says the build is a stand-in — the
`demo/` folder is the only hint, and it is a convention, not a statement.

**current-conflict — its own stand-in.** Different art from the three above
(hash and colour count both differ), so somebody made it deliberately, but it is
still one screen at 13 colours and a 2-frame player. Its `VERTICAL-SLICE.md`
says in prose that the cart is "a placeholder baseline"; the cart itself does
not, which is exactly the gap this audit exists to close.

**And the music is one file.** All six carts play the same 154-byte MIDI. That
includes `star-bunny-32`, whose other media is real — so its soundtrack is the
one stand-in in an otherwise authored cart, and it is the easiest single fix on
this list.

## What this is not

It is not a judgement that the demos are bad. A demo whose job is to prove the
runtime works should be cheap; `unbalanced` proves it and *is* authored, which
is the intended shape. The defect being recorded is narrower and entirely
factual: **a player, or a reviewer, cannot tell a stand-in from a finished asset
by looking at the cart**, and four carts make that indistinguishable.

## Opened

Six ledger items (PLAT-047…052): one per cart still carrying a stand-in, and one
for the underlying gap — that the format has no way to say "this asset is
temporary", so the next audit has to re-derive it from hashes.

The cross-cutting one is the interesting one. A `stand_in=1` manifest field
would be a declaration the build could surface in `mosaic inspect` and that a
shipping check could refuse; the alternative is a naming convention
(`player.placeholder.png`) that the build strips and `inspect` marks. Either is
a small change. What is not acceptable is the current state, where the honest
answer to "is this finished?" requires `md5sum` and a memory of which files look
familiar.
