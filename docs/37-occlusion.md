# 37 — Seeing, and being seen

*`ms_occ.c` (PLAT-026/030). One raycast, four callers, and one rule about what a
client is allowed to know.*

## One function, or none of it works

Four things in this engine need to answer "is there something in the way":

| caller | why |
|---|---|
| a husk deciding whether it can see the player | UB-004's whole readability contract rests on it |
| the third-person camera | how far it may sit from the body before it is inside a wall |
| the host deciding what to send a client | an unseen player's position must not leave the server |
| the renderer (PLAT-007) | a sprite column behind a wall is not drawn |

If each of those decided for itself, the husk and the host would eventually
disagree about whether a wall is a wall. That is not a cosmetic bug: a player
could be shot by something that "could not see" them, and — worse — a cheat
could subtract one rule from the other to learn through geometry.

So there is one query, `ms_occ_ray`, and everything else is a wrapper over it.

## Three shapes of world, one question

The engine has three kinds of geometry and no budget for a general BSP:

| kind | test | used by |
|---|---|---|
| **tile grid** | DDA walk cell to cell (Amanatides–Woo) | the platformer room |
| **box** | Liang–Barsky clip against four half-planes | a sprite, a door, a crate |
| **convex polygon** | the same clip against every edge | 3D world cells |

A DDA walk is exact: a wall one cell thick cannot be stepped over however thin
the ray, which a "sample the line every N pixels" loop can do. That is the
difference between a rule a player can rely on and one they can fall through.

All three are integer: `int32` world pixels in, `int64` in every intermediate,
16.16 along the segment, no libm. The only square root in the file is an integer
one, and it is used twice — for an angle and for a pixel step — never in an
inner loop.

This matters for one caller in particular. The network filter must classify a
wall the same way on the host and on the client, on different CPUs, or a client
would render a body the host thinks is hidden. Integer arithmetic makes that a
property rather than a hope.

## The rules, stated once

Everything inherits these, so they are worth being explicit about:

- **Closed.** A ray that grazes a surface counts as blocked. Erring toward
  "something is in the way" costs a camera a few pixels of pull-in and never
  leaks a position.
- **A blocker exactly at the far end does not block.** A body standing on a
  floor is not occluded by the floor it stands on. Without this rule every
  entity would be hidden from everything, because every entity touches ground.
- **The eye's own cell and the target's own cell are not occluders.** A camera
  inside a wall's own cell must not pull in to zero. A target *inside* geometry
  is a physics bug, not a sight rule.
- **Outside the grid is a wall.** You cannot see past the edge of the world, and
  a camera has no business there.
- **A corner cut is a corner cut.** A ray through the exact corner of two
  diagonally-touching cells tests neither of them. Rare, deterministic, and the
  alternative makes a diagonal wall jitter a camera.
- **A slope cell is not in the sight mask.** A slope is a ramp under your feet,
  not a wall; a one-way platform is meant to be seen through. The mask is data
  (`ms_occ_grid_t.blocks`), not a hard-coded list, so this is a per-cart choice.

## The camera (`ms_occ_pull_in`)

The camera asks a slightly different question — not "is it blocked" but "how far
may I sit". Given the wanted position, it walks back from the first blocker in
half-radius steps until a disc of `radius` fits without touching geometry. A
fixed step rather than a solver, on purpose: 2 px quantisation at worst, and a
shape that cannot oscillate between two answers on consecutive frames, which is
what a solver does at a corner.

Exact for grid and box worlds. A polygon world gets the un-inflated pull-in,
because offsetting an arbitrary convex polygon inward is a different piece of
geometry and the 3D camera will be standing in cells, not in loose polygons.

## What a client is allowed to know

This is the part that is not geometry. The host builds **one state packet per
seat**, and each packet is filtered by that seat's own line of sight:

- **visible** → the live record, unchanged;
- **seen before, hidden now** → the record *as it was when you last saw it*, with
  `MS_NET_EF_UNSEEN` set. A body behind a pillar appears frozen where it
  disappeared, which is exactly what a player would see, and reveals nothing
  about where it went;
- **never seen** → the id, and no position at all. Zeroed, marked `UNSEEN`.

There is no broadcast path any more. Not "off by default" — removed, because a
shared packet is a position leak by construction, and the next person to add a
caller would have used it.

Two consequences worth naming:

- The **simulation is unchanged**. Every client still receives every entity's
  id; only the positions are redacted, so lockstep determinism and the desync
  check are untouched.
- A body is visible if **any of five points** on its box is clear — centre and
  four corners. A shoulder poking out from behind a pillar is visible, which is
  what a player expects a hitbox to be.

What this does *not* do is stop a client from lying about what it can see — that
is a different problem (server-side authority), and the host already has it: the
host never takes a client's word for a hit.

## What was tested

`tools/occ_test.c`, 24 checks, all green:

| group | cases |
|---|---|
| grid | a wall one cell thick blocks; a gap is a gap; a ray ending on a wall is clear; the target's cell and the eye's cell are not occluders; outside is a wall |
| box | a box beside the ray misses; the same wall in grid and box form agrees both ways |
| polygon | a triangle blocks its middle and misses the corner of its own bounding box — the case a box test gets wrong; either winding answers the same |
| cone | inside yes; outside the angle, the range, or behind no; in the cone but behind a wall is not visible |
| sprite | a shoulder past a pillar is visible; a body fully behind a wall is not |
| camera | pulled in behind a wall, radius respected, and a clear camera left alone |
| **filter** | never seen → no position; own body never unseen; visible → live; hidden after being seen → the last visible position, not the current one |

The last group is the one that matters for the network: it asserts that the
position served for a hidden body is a *different number* from the one it
actually has.

## Not done

- **The renderer does not call it yet.** PLAT-007's per-column depth test is the
  same question asked per screen column, and it runs on geometry the shooter
  renderer does not have until PLAT-006 passes on hardware. The query is ready
  for it; the renderer is gated on the P4 measurement.
- **Seats 1..3 have no body**, so they inherit the player's eyes. A seat with no
  body has no privacy boundary; the one function that changes when they get
  characters is `host_view` in `ms_host.c`.
- **Per-actor sight overrides** are not a thing: the husk's range and the cone's
  half-angle are per-call arguments, not per-kind data.
