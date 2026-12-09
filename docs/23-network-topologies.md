# 23 — Networking is two topologies, not one feature

**Status: unstarted project. No schedule. No code implements either topology
correctly.** This document exists because `docs/12-server.md` and `ROADMAP §3`
describe a design produced from a misunderstanding, and a future reader must not
mistake that record for intent. Nothing here is a protocol proposal; it is the
statement of what the two systems are, and what was conflated.

## What was built, and why it is wrong

The shipped design — `mosaic serve` running a cartridge headlessly and streaming
PPU registers, `mosaic play` mounting the same cartridge as a thin display —
blends two systems with opposite trust models into one verb family:

* it takes the **hub-and-spoke shape** of an authoritative server,
* borrows the **loss-tolerance vocabulary** of a mesh (`seq`/`NACK`, per-frame
  state hashes),
* and ships it **as a cart ROM**, so the cartridge is simultaneously game content
  and a server binary, and the "server" is simultaneously an endpoint that
  carries game data.

The result serves neither use case. A player wanting to host a match gets a
cartridge that must be duplicated and treated as infrastructure; a player wanting
proximity play between two handhelds gets a TCP hub that no handheld in the field
can be, with no route discovery, no churn handling and no trust boundary.

## Topology A — authoritative hub and spoke

One authority per session. Clients do not simulate; they send input and receive
state.

| property | value |
|---|---|
| authority | exactly one server per session |
| client sends | input state (pads, touch, timing) |
| client receives | state changes the server decided to tell it |
| who applies game rules | the server — line-of-sight occlusion, proximity, turn order, anything the individual game defines |
| trust boundary | the client's input; the server is trusted by definition |
| failure mode | server loss ends the session; clients reconnect to a keyframe |
| transport | ordered and reliable is defensible; correctness beats latency here |
| endpoint artifact | a **server program** that loads a cart — not a cart |

The point of A is *adjudication*: one machine decides what is true, so two
players cannot disagree about whether a shot landed. What the server must not do
is ship the game's data as its own binary, or require the cart to contain server
code. The cart is content and rules; the server is a host that loads it.

## Topology B — ad-hoc, zero-trust, nearest neighbour

No hub, no session owner. Peers find their neighbours, route state across
whichever path survives, and tolerate loss and churn as the normal case.

| property | value |
|---|---|
| authority | none; every peer validates what it receives |
| peers route | to nearest neighbours, not to a centre |
| state | time-coded, so a stale state is visibly stale |
| authentication | round-trip timing signed and validated per packet; state that fails is rejected, not repaired |
| loss | expected and legal; the network is lossy by construction |
| trust boundary | every packet, from every peer |
| endpoint artifact | the handheld itself; there is no separate server binary to deploy |

The point of B is *survivability without a centre*: two handhelds in a room, no
infrastructure, no agreement about who is in charge, and no way for a third party
to inject state that looks current.

## Why a single flag cannot span them

| question | topology A | topology B |
|---|---|---|
| who is authoritative | one server | nobody |
| what is trusted | the server | no peer, ever |
| clock | server frame counter | signed time code per state |
| loss handling | retransmit, resync from keyframe | tolerate, supersede, drop stale |
| who applies game rules | server | each peer, locally, from replicated state |
| what is deployed | server binary + cart | nothing extra; the console is the node |
| failure that matters | authority loss | spoofing and replay |

The last row is the reason this cannot be one feature: A's correctness property
is *agreement*, B's is *non-forgeability*. An implementation tuned for one is
wrong for the other in ways that do not show up until it is attacked or until a
peer leaves mid-session.

## The deployment defect, stated plainly

The current system deploys a cart ROM as a server. That is the mistake in its
most visible form:

* **carts carry server code** that is extraneous to every player who never hosts,
* **servers carry game data** that is extraneous to a host that only adjudicates,
* and the trust model is whatever the cart happened to compile in.

Correct split, for whichever topology is chosen:

* the **cart** is game content plus game rules; it is the thing a player owns;
* the **server**, if A, is a host runtime that loads a cart and is deployed
  separately from it;
* if B, there is **no server artifact at all** — the console is the node.

## Open questions, to be answered before any code

1. **Which topology first.** They are separate projects. A proximity-play
   handheld experience is B; a hosted match with adjudicated rules is A.
2. **Does A need B's transport?** If A ever runs between handhelds rather than a
   host, it inherits B's loss and churn, and the "TCP first" reasoning in
   `docs/12-server.md` evaporates.
3. **Where game rules live in A.** Content-authored (data the cart carries) or
   host-authored (code the server carries)? This decides whether a server can be
   operated without shipping the game.
4. **Key distribution in B.** Round-trip signing needs a root both peers accept.
   Nothing in this repo decides where that comes from.
5. **Clock authority in B.** Time-coded state needs a bound on clock skew between
   peers before "stale" means anything.
6. **What the existing `ms_link` framing is worth.** It is a CRC'd frame codec,
   not a network. Any topology above has to state whether it is reused or
   replaced — the current drift between `tools/net.h` and `ms_link.h` is what
   happens when that is left implicit.

## What this supersedes

* `docs/12-server.md` — marked withdrawn; retained as a record.
* `docs/ROADMAP.md §3` — no longer a work item with an acceptance test; it was
  scoped against the conflated design.
* `tests/docs_unwired.txt` — `mosaic serve` / `mosaic play` stay listed as
  documented-but-unbuilt debt until the topology decision is made.
