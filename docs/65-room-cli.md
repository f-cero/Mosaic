# 65 — `mosaic room`: the headless room author (PLAT-069)

PLAT-069 was "room authoring in Studio", and Studio is the only target in the
build that wants SDL2 — CMake skips `mosaic-studio` when SDL2 is not found,
which is every headless sandbox. Building the editor there would have left the
one thing a headless session needs behind a dependency it cannot install.

The item was the wrong shape. A room is **text**: a grid of at most 40x30
collision cells with two markers, parsed by `ms_room_parse` — the same function
the builder packs the cart with and the runtime spawns from. So the authoring
lives in the CLI, where a terminal, a script and an agent can all drive it, and
a Studio room tab (if one is ever written) is a shell over the same verbs
rather than a second implementation.

## Verbs

    mosaic room new    FILE [--w N] [--h N]     blank room: side walls, two-row floor, P at (2, h-3)
    mosaic room show   FILE                     print the grid as text
    mosaic room info   FILE                     size, spawn pixel, actors, cell census
    mosaic room set    FILE X Y CHAR            paint one cell: . # - / \ ^ P E
    mosaic room fill   FILE X Y W H CHAR        fill a rectangle: . # - / \ ^
    mosaic room check  FILE                     parse and refuse what would not build
    mosaic room render FILE OUT.ppm             collision view, 320x240, 8 px a cell

Coordinates are **cells**, (0,0) top-left. Limits are the format's: 8..40 wide,
8..30 tall. Every write is atomic (`FILE.tmp` then rename), so an interrupted
edit cannot truncate a room.

| verb | refuses (exit 2) | notes |
|---|---|---|
| `new` | width or height outside 8..40 / 8..30 | default 40x30 |
| `show` | a row over 40 cells, a row under 40 that is not a cell char | pads rows to the widest; identical to the file for a room the builder accepts |
| `info` | a room `ms_room_parse` refuses (under 8x8) | census is read from the parsed `ms_room_t`, not from the text |
| `set` | off the grid, not a cell char | setting `P` again moves the one spawn; the 17th `E` is refused (`MS_ROOM_MAX_ACTORS` = 16) |
| `fill` | off the grid, `P` or `E` (single cells — use `set`) | |
| `check` | exit 1: no `P`, more `E` than the table holds, or the `P` spawn inside a solid cell | parse refusals exit 1 with the reason |
| `render` | under 8x8 | grey solid, amber one-way, diagonal slopes, red hazard, green `P`, magenta `E` |

`check` is the gate that corresponds to the builder: a room that passes it is
one the builder's `ms_room_parse` call accepts.

## The MCP tool

`tools/mcp/mosaic_mcp.py` gains `ms_room` — a thin wrapper over the same CLI
(verb, file, x, y, width, height, ch, out). The server's rule is that a tool
that drifts from its CLI is a bug factory, so it runs `build/mosaic room ...`
and returns its output verbatim. `tools/mcp/README.md` lists it in the room row.

## What was verified (2026-12-24)

`tests/room_cli.py`, registered as ctest `mosaic_room_cli`:

- `mosaic room show games/unbalanced/demo/assets/room.txt` is **identical to
  the file** (30 rows, 40 cols).
- `mosaic room check` on it: `ok — 40x30 cells, spawn (20,208), 1 actor`.
- `mosaic room info` on it: `empty 930  solid 242  oneway 21  slope_r 3
  slope_l 0  hazard 4`, spawn at pixel (20, 208).
- `new`, `set`, `fill` round-trip through `show` and `info`; setting `P` again
  leaves exactly one `P`; a room with the `P` erased fails `check` with "no P
  marker"; the 17th `E` is refused with "16 actors is the table's limit".
- refusals: off-grid `set`, `fill` with `P`, a non-cell char, `new --w 6` and
  `--w 50`, an unknown verb.
- `render` writes a 320x240 P6 PPM (230 400 body bytes); the border cell samples
  as grey (118, 122, 138) and the `P` cell as green (56, 208, 120).
- the edit reaches a cart: copying the `unbalanced` demo, `fill`ing a platform
  into its room and building gives `rc 0` and a cart that differs from the
  baseline build.

## Still not here

- **No Studio room tab.** `studio/main.c` has no room code today; a tab would
  call these verbs.
- **The room is collision, not art.** The picture is `level.png`; `render` is a
  collision debug view, not the game frame.
- **Per-actor tracks are `tracks.txt`** (PLAT-027, docs/34) — not the room grid.
  The tool does not edit tracks; it edits the grid `E` markers sit in.
- **No undo stack, no brush drag.** The grid is a file; git is the undo.
