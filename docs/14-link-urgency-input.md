# 14 — Link contract, urgency, input

## One shape for every service

```c
int svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap,
        ms_done_t done, void *ctx);
```

A local provider registers this as a function pointer. A remote provider gets a **generated
proxy** with the same signature that marshals over the link and completes later. The caller
cannot tell the difference, so a module written against a co-located service keeps working
when the service moves to another chip.

**Every call is asynchronous**, including ones that answer in microseconds: `done` is invoked
from the scheduler, never inline, and returning `MS_BUSY` is normal. A module that assumes a
synchronous answer will not survive being partitioned, which is the point — the contract makes
the mistake impossible rather than merely discouraged.

## Urgency, not priority

A task carries a deadline in milliseconds. Each tick its urgency is incremented by a rate
derived from that deadline, saturating at 255; the scheduler dispatches the highest score
above the dispatch floor.

| Task | Deadline | Rate | Class |
|---|---|---|---|
| `input.pad` | 16.7 ms | 255/tick | undroppable |
| `vm`, `physics` | 33.3 ms | 128 | undroppable |
| `display` | 16.7 ms | coalesce | undroppable |
| `audio` | 133 ms | 32 | droppable |
| `fs` | 1000 ms | 4 | starvable |
| `sensor` | 5000 ms | 1 | starvable |

Classes decide what happens when the deadline is already blown:

- **starvable** scores are clamped below the idle floor, so a stale poll can never outrank
  fresh input.
- **droppable** work is discarded at the ceiling instead of being dispatched late — a missed
  audio block is silence, not a delayed burst.
- **undroppable** work slips the frame and increments the slip counter, which is part of the
  replay hash. A late input is still the truth; the engine records that it was late.

## Three input signals

Every control exposes `DOWN` (edge), `LIFT` (edge) and `IS_DOWN` (level). A cart declares a
mask per control:

```json
{ "a": 4, "b": 4, "start": 4 }
```

`4` is `IS_DOWN` alone. At build time the unwired signals are deleted: their routes, their edge
storage and their slots in the event table never exist. A game that reads only levels does not
ship edge handling it will never exercise.

Events are stamped with the **sampling tick**, not the arrival tick. If input is read late,
the timestamp still says when the pad was sampled, so replay and rollback see the same sequence
the player produced.
