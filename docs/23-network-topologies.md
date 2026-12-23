# 23 — Networking is two topologies, not one feature

**Status: Topology A runs (2026-12-22) — netcore, host runtime and a UDP
transport, with `mosaic host` as its endpoint. Topology B is still unstarted.** This document exists because `docs/12-server.md` and
`ROADMAP §3` describe a design produced from a misunderstanding, and a future
reader must not mistake that record for intent.

The netcore in `core/src/ms_net.c` is the part of A that needs no socket: wire
format, session state, and every rejection rule. It takes bytes and returns bytes,
so it is tested against a link that drops, duplicates, reorders and corrupts —
which is the only honest way to test netcode before a network exists. See
"The decisions this code forced" below for the answers taken, and
`tools/net_test.c` for the thirteen checks.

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

## The decisions this code forced

Six questions above had to be answered to write the first line, and each answer is
in the code rather than in someone's head:

1. **A first.** B is a research project with a trust model that needs a root both
   peers accept (question 4), and nothing in this repo can decide where that comes
   from. A can be built and tested to completion without that decision. A is also
   what three of the five games asked for.
2. **A does not need B's transport.** The core is transport-agnostic: ordered and
   reliable is the assumption, because A's correctness property is agreement, not
   survivability. A gap is never papered over — it sets a desync flag and the
   client asks for a keyframe.
3. **Rules live in the cart, never in the host.** The host sends state and accepts
   input; it does not know what a shot is. That is what lets one server runtime
   host any cartridge, and it is the direct fix for the deployment defect: the
   server is a host that loads content, not content that compiles into a server.
4. **Key distribution in B: still open**, and deliberately out of scope until B
   starts. Nothing here decides it.
5. **Clock authority in B: still open.** A needs no shared clock — the server's
   frame counter is the only time that exists.
6. **`ms_link` is kept and not reused.** It is a CRC'd frame codec for a cable,
   not a network: it has no session, no addressing and no keyframe. The netcore
   defines its own 8-byte header plus a trailing CRC, and `ms_link` keeps its job
   as the wired transport a Topology A shell can carry packets over.

### What the netcore refuses, and why each refusal is a test

| Refusal | Why it has to exist |
|---|---|
| bad magic / version | a version mismatch that half-works is worse than a clean drop |
| CRC mismatch | a corrupted input can otherwise become a real, authoritative input |
| unknown kind | silent ignorance hides protocol drift between host and client |
| wrong length for the kind | the classic parser defect; nothing is read before length is checked |
| entity count out of range | count is attacker-controlled even when the CRC is good |
| slot not issued by this host | a slot is an address, not an identity — see below |
| stale or replayed seq | a replayed input must not move a client backwards |

**The trust boundary, stated plainly.** A slot number in a header is trivially
forgeable, so the netcore treats it as an address the host issued and nothing
more. Anything that needs to know *who* sent a packet belongs to the transport
(TLS, or a pre-shared key per session). This is exactly the split A's table asks
for — the client's input is the untrusted part, the server is trusted by
definition — and pretending a slot is an identity would be the mesh's mistake
imported into the hub.

## The host runtime

`mosaic host game.mcart` is the endpoint artifact this document asks for: a
**server program that loads a cart**, not a cart that pretends to be a server.

```
mosaic host game.mcart --port 7800 [--clients 4] [--frames N] [--fast]
mosaic host game.mcart --selftest [--frames 600] [--clients 4]
```

| layer | file | knows |
|---|---|---|
| wire + session | `core/src/ms_net.c` | packet meaning, slots, seq, keyframes |
| frame loop | `core/src/ms_host.c` | one cart, one sim, remote pads → local pads |
| transport | `tools/net_udp.c` | who is at which address |
| pacing + CLI | `tools/host_main.c` | 60 Hz wall clock, sockets, `--selftest` |

Three rules the split enforces, each because the old design broke it:

1. **The host holds no game rules.** It publishes entities (player, actors) and
   accepts pads. What a slot *means* is the cart's decision — today the
   platformer gives seat 0 the player body and leaves seats 1–3 empty, and the
   host does not invent bodies to fill them.
2. **The simulation does not start without a player.** No seats means no frames,
   so a late joiner does not enter a match already in progress without them.
3. **Identity lives in the transport.** An INPUT whose source address does not
   own the seat it names is dropped before the netcore parses it. That is the
   addressing check docs/23 insists on, and it is counted in the host summary as
   `spoofed`.

`--selftest` runs the host and N clients **in one process over real loopback
UDP**: join, 30 Hz input, 10 Hz state, a client that walks right to prove its
input reached the sim and came back, and a per-seat comparison of the final
entity set against the host's. It exists because "the socket code is obviously
fine" is not evidence.

The old `tools/server.c`, `tools/client.c`, `tools/net_io.c` and `tools/net.h`
were deleted on 2026-12-22. They were the conflated design described above and
had stopped compiling once `ms_net.h` became the Topology A netcore — a tree
holding a broken implementation of the wrong idea is worse than a tree holding
none.

## What this supersedes

* `docs/12-server.md` — marked withdrawn; retained as a record.
* `docs/ROADMAP.md §3` — no longer a work item with an acceptance test; it was
  scoped against the conflated design.
* `tests/docs_unwired.txt` — `mosaic serve` / `mosaic play` stay listed as
  documented-but-unbuilt debt until the topology decision is made.
