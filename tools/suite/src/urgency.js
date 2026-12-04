// SPDX-License-Identifier: Apache-2.0
// Urgency, not priority. Each queued item carries a saturating counter that grows
// every tick; the rate is derived from the item's deadline, so the number means
// "how far past its patience this is" rather than an arbitrary rank.
export const TICK_MS = 1000 / 60;
export const U_MAX = 255;
export const DISPATCH_FLOOR = 160;   // dispatch when at least this urgent
export const IDLE_FLOOR = 64;        // ...or when nothing else is above this

export function ticksFor(deadlineMs) { return Math.max(1, Math.round(deadlineMs / TICK_MS)); }
export function rateFor(deadlineMs) {
  return Math.max(1, Math.min(U_MAX, Math.round(U_MAX / ticksFor(deadlineMs))));
}

// Slide classes: what happens when the deadline is already blown.
//   droppable  — may be discarded (audio event, stale sensor read)
//   coalesce   — may be replaced by a newer item on the same key (draw state)
//   starvable  — may sit at the bottom indefinitely (bulk I/O)
//   (neither)  — never dropped; the frame slips instead, which is visible and honest
export function classOf(decl) {
  return {
    droppable: !!decl.droppable,
    coalesce: !!decl.coalesce,
    starvable: !!decl.starvable,
    rate: rateFor(decl.deadline_ms),
    ticks: ticksFor(decl.deadline_ms),
  };
}

export function makeQueue() { return { items: [], seq: 0 }; }

export function push(q, item) {
  const it = { u: 0, born: 0, seq: q.seq++, blown: 0, ...item };
  if (it.coalesce) {
    const key = it.key || it.svc;
    const prev = q.items.findIndex(x => x.coalesce && (x.key || x.svc) === key);
    if (prev >= 0) {
      it.u = Math.max(it.u, q.items[prev].u);
      q.items.splice(prev, 1);
      it.replaced = true;
    }
  }
  q.items.push(it);
  return it;
}

export function tick(q) {
  for (const it of q.items) {
    const before = it.u;
    it.u = Math.min(U_MAX, it.u + it.rate);
    if (before === U_MAX) it.age_blown = (it.age_blown || 0) + 1;
  }
  // starvable items never outrank anything that is trying to be on time
  return q;
}

export function arbitrate(q) {
  let best = -1, bestU = -1;
  for (let i = 0; i < q.items.length; i++) {
    const it = q.items[i];
    const u = it.starvable ? Math.min(it.u, IDLE_FLOOR - 1) : it.u;
    if (u > bestU) { bestU = u; best = i; }
  }
  if (best < 0) return null;
  const it = q.items[best];
  const others = q.items.filter((_, i) => i !== best);
  const maxOther = others.reduce((a, x) => Math.max(a, x.starvable ? Math.min(x.u, IDLE_FLOOR - 1) : x.u), 0);
  const threshold = others.length === 0 ? 0 : maxOther >= DISPATCH_FLOOR ? DISPATCH_FLOOR : IDLE_FLOOR;
  if (it.u < threshold && !(it.starvable && others.length === 0)) return null;
  return { item: it, index: best };
}

export function retire(q, index, dropped) {
  const [it] = q.items.splice(index, 1);
  return { ...it, dropped: !!dropped };
}

export function step(q) {
  tick(q);
  // coalesce/drop anything that has already blown its deadline
  const dropped = [];
  for (let i = q.items.length - 1; i >= 0; i--) {
    const it = q.items[i];
    if (it.u >= U_MAX && it.droppable) dropped.push(retire(q, i, true));
  }
  const pick = arbitrate(q);
  if (!pick) return { dispatched: null, dropped };
  return { dispatched: retire(q, pick.index, false), dropped };
}

// A tiny reference trace for docs and tests.
export function simulate(items, ticks) {
  const q = makeQueue();
  for (const it of items) push(q, { ...classOf(it.decl || {}), svc: it.svc, key: it.key });
  const log = [];
  for (let t = 0; t < ticks; t++) {
    const r = step(q);
    for (const d of r.dropped) log.push({ t, svc: d.svc, event: 'dropped', u: d.u });
    if (r.dispatched) log.push({ t, svc: r.dispatched.svc, event: 'dispatch', u: r.dispatched.u });
  }
  return log;
}
