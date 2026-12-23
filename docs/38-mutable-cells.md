# 38 — The level is data, and the cart may rewrite it

*`ms_plat_cell_set` (PLAT-034). One write, three readers, and the reason a door
is allowed to exist at all on a machine whose cartridge is read-only.*

## The copy was already there

`ms_plat_spawn` copies the whole `ms_room_t` into `ms_plat_t`, because the
runtime mutates a level constantly — actors move, the player leaves it — and the
cart's bytes must stay untouched. On hardware the room asset sits in flash, so a
door that opens **has** to live in that copy or it cannot exist.

So the RAM shadow of the level was already a fact of the architecture. PLAT-034
is not "add a shadow"; it is the licence to write to the one that is there.

## One write, or the door is a lie

Three consumers read a cell:

| reader | what it decides |
|---|---|
| `ms_room_solid` | can I stand here, walk through here, do I hurt here |
| `los_clear` → `ms_occ` | can the husk see me |
| `ms_host_world` → `ms_occ` | may this client be told where that body is |

The third one used to be the interesting problem and is now free: the network
filter's occluder world is built from `pl->room.cell`, which is the same array
this writes. Close a door and the body behind it stops being sent, with no
network code involved. That is the whole argument for one mutation point.

```c
int old = ms_plat_cell_set(&pl, 12, 9, MS_CELL_SOLID);   /* a door shuts   */
...
     ms_plat_cell_set(&pl, 12, 9, MS_CELL_EMPTY);        /* and opens      */
```

`ms_plat_cell_set_px` is the same call addressed in world pixels, for a
cartridge that collides a bullet instead of tracking the grid.

What it refuses, and why refusing is the feature:

- **Out of bounds** → `-1`, nothing written. A cart that computes a cell from a
  projectile position will eventually compute `-1`.
- **A value that is not a `MS_CELL_*`** → `-1`, nothing written. Nothing
  downstream knows how to be a wall for cell 47, so writing it would produce a
  door that is solid to the renderer and not to the physics.

Both refusals are silent on the wire and loud in return, so a cart can log one
and keep playing.

## Closing a door on somebody

Legal, and it does not kill them. If the new cell is `MS_CELL_SOLID`, every body
whose box overlaps it — the player, each live actor — is pushed out along its
shallowest axis, trying the four exits in order of penetration and taking the
first that lands somewhere free. Four candidate moves, no iteration, no solver:
the same answer on every machine, which is the only kind of answer that belongs
in a deterministic engine.

If all four exits are blocked the body stays where it is and keeps overlapping.
That is a level that has sealed somebody in, and it should look exactly as wrong
as it is; a runtime that quietly invented a crush rule would be worse.

Only `MS_CELL_SOLID` ejects. A one-way platform is passed through from below by
design, a slope is a ramp, and spikes hurt on contact rather than blocking — an
eject for those would be the engine inventing physics the cart did not ask for.

## From the cart

```
CELLSET  x, y, value      ; cell at (x, y) becomes value; result ignored
CELLGET  dst, x, y        ; dst = current cell value, or 0 outside the level
```

Both are 4-byte RRR and take fixed-point registers, so `LDI32 r0, 12288` means
cell x = 3 (12288 >> 16). A cart with no room does nothing and does not error:
there is no level to rewrite.

Boolean polarity, stated because carts get it wrong: a cell value of 0 is
**empty** (walkable, transparent), 1 is solid. "Door open" is 0.

## What was tested

`tools/plat_test.c` — the grid answers as data, in both directions:

| case | expected |
|---|---|
| wall cell → `LOS` blocked; set to empty → clear; set back → blocked again | sight follows the array, both ways |
| the same cell as an occluder for `ms_host_filter_view` | a body behind the shut door is served with no position; open it and the live position goes out |
| `ms_plat_cell_set(-1, 0, …)`, `(0, 999, …)`, and value 9 | `-1`, and the level is byte-identical afterwards |
| old value returned | `MS_CELL_EMPTY` for a fresh write, `MS_CELL_SOLID` for a second |
| a solid cell written on top of the player | the player is outside it, still alive |
| `CELLSET` driven through the VM (`LDI32` × 3 → `CELLSET` → `WAIT`) | the cell really is solid, so the opcode is wired to the runtime and not to a comment |
| `CELLGET` through the VM | reads back what `CELLSET` wrote |

## Not done

- **The visual is the cart's job.** The level's art is a background map built at
  build time, not a per-cell draw, so a cell changing does not repaint anything.
  A cart opens a door by drawing its own tile there (`BGTILE`) or by swapping a
  sprite; the runtime deliberately does not guess which of the sixteen tiles in
  that cell should change.
- **No undo, no transaction.** Two writes are two writes. A level that needs
  "open all three switches at once" composes that out of three calls.
- **No per-cell metadata.** A cell has a kind and nothing else — no timer, no
  owner, no "who else is watching this door". That is a cart's table, not the
  grid's.
