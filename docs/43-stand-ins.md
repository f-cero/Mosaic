# 43 — Stand-ins: how a cart says "this art is temporary"

*PLAT-047, 2026-12-22. Closes the root gap the asset audit (docs/42) found.*

## The problem, precisely

The audit needed `md5sum` to answer "is this finished?", because a cart had no
way to say that an asset was a stand-in. Four games shipped the same starter
cart and the only hints were a `demo/` folder name and prose in a design doc.
That is a review process that depends on memory, and it fails silently: the
cart runs, so every check that only asks "does it mount" passes.

## The mechanism

**The convention is the declaration.** An asset whose source path contains
`.placeholder.` is a stand-in:

```
assets/player.placeholder.png      -> asset "player" is a stand-in
assets/level.png                   -> asset "level_tiles" etc. are not
```

The build does three things with that, and nothing else:

1. **It keeps building.** No refusal, no rebuild needed when art arrives — the
   same marker stops being true the moment the file is replaced by its real
   name. A stand-in must be cheap to carry, or people stop using the word.
2. **It says so on stderr**, once per asset:
   `warning: player is a stand-in (assets/player.placeholder.png)`. A build that
   quietly absorbs a placeholder is how the audit got needed.
3. **It records the fact in the cart**, in the manifest's `stand_in=` line:
   `stand_in=player,level_tiles`. This is what travels with the binary, so no
   tool downstream needs to know the naming convention — only the list.

Then the readers:

```
$ mosaic inspect game.mcart
OK: "Full Send", 7 assets, 9191 bytes, flags=0x0001
  player           kind=4 size=298  [stand-in]
  level_tiles      kind=1 size=3907
  ...
1 of 7 assets are stand-ins — this cart must not ship

$ mosaic validate game.mcart --shipping
SHIPPING REFUSED: 1 stand-in asset          # exit 4
```

`mosaic validate` without `--shipping` stays advisory — it prints and exits 0,
the same posture as `rating=` (a red default that never fails a build; these are
statements about the work, not gates on a commit). `--shipping` is the
deliberate act, and it refuses two things: any stand-in, and `qfa=1`.

## Why not a manifest field the author ticks

`stand_in=1` was the obvious alternative, and it is worse for exactly the reason
the audit was needed: **it is a second place to remember**. The field can say
"finished" while the art is a five-colour rectangle, and nothing detects the
lie. A filename cannot drift from the art it names — replacing the art means
replacing the file, and the marker leaves with it. The declaration and the thing
declared are the same object.

It is also cart-wide where the problem is per-asset. A cart with one real
soundtrack and four stand-in sprites would either hide the sprites (field off) or
condemn the finished music (field on). The list is per-asset and costs 20 bytes.

The naming convention is not a security boundary. Anyone can rename a file to
hide a placeholder — but anyone can delete a field too, and this way the lie is
`mv`, in the diff, visible.

## What is not covered

- **A stand-in that is not marked is still invisible.** This is a declaration
  mechanism, not a detection mechanism. What it buys is that the *honest* state
  is now the easy state: one `mv` and the cart tells the truth for free.
- **Post-build hand-editing.** If a cart is rewritten after the build, the
  `stand_in=` line is whatever the rewriter left. The line is inside the
  manifest and covered by the record CRC, so it cannot be corrupted silently —
  only deliberately.
- **The marker names the file, not the quality.** A `player.placeholder.png`
  that is beautiful is still declared temporary. That is the point: the name is
  a statement of intent, and intent is the thing that was missing.

## Recipe

Making a new cart with temporary art:

```
cp -r games/full-send/demo /tmp/mygame
cd /tmp/mygame
mv assets/level.png   assets/level.placeholder.png
mv assets/player.png  assets/player.placeholder.png
mv assets/theme.mid   assets/theme.placeholder.mid
sed -i 's#assets/level.png#assets/level.placeholder.png#; \
        s#assets/player.png#assets/player.placeholder.png#; \
        s#assets/theme.mid#assets/theme.placeholder.mid#' mygame.mpj
mosaic build mygame.mpj -o mygame.mcart     # three warnings, exit 0
mosaic inspect mygame.mcart                 # three [stand-in] marks
mosaic validate mygame.mcart --shipping     # SHIPPING REFUSED, exit 4
```

Replacing the art later is the same `mv` in reverse plus a rebuild: the marker
disappears from the manifest because it disappears from the filename.

One caveat for the `music` asset: it is named `music` in the cart and the
manifest line carries `music`, so the marker must be on the path in the `.mpj`
(`music=assets/theme.placeholder.mid`), not on the cart asset name.
