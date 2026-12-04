// SPDX-License-Identifier: Apache-2.0
// Three signals per control, and a build-time decision about which of them exist.
// DOWN and LIFT are edges (one tick), IS_DOWN is a level. The engine always has all
// three; a shipped game declares which it wires, and everything unwired is removed
// from the cart's event table rather than shipped and ignored.
export const SIG = { DOWN: 1, LIFT: 2, LEVEL: 4, ALL: 7 };
export const SIG_NAME = { 1: 'down', 2: 'lift', 4: 'is_down' };

export const CONTROL_ORDER = ['up', 'down', 'left', 'right', 'a', 'b', 'x', 'y', 'start', 'select', 'l1', 'r1', 'home'];

// mask: { a: 4, b: 7, ... } or a single number applied to every control
export function resolveWiring(mask, controls = CONTROL_ORDER) {
  const out = {}, dropped = [];
  for (const c of controls) {
    const m = (typeof mask === 'number' ? mask : mask[c] ?? 0) & SIG.ALL;
    out[c] = m;
    for (const bit of [1, 2, 4]) if (!(m & bit)) dropped.push({ control: c, signal: SIG_NAME[bit] });
  }
  return { wiring: out, dropped };
}

// The table a cart compiler emits: only wired (control, signal) pairs exist.
export function emitEventTable(mask, controls = CONTROL_ORDER) {
  const rows = [];
  for (const c of controls) {
    const m = (typeof mask === 'number' ? mask : mask[c] ?? 0) & SIG.ALL;
    if (!m) continue;
    let kind = 0;
    if (m & SIG.DOWN) kind |= 1;
    if (m & SIG.LIFT) kind |= 2;
    if (m & SIG.LEVEL) kind |= 4;
    rows.push({ control: c, kind, slots: popcount(kind) });
  }
  return { rows, slots: rows.reduce((a, r) => a + r.slots, 0) };
}

function popcount(n) { let c = 0; while (n) { c += n & 1; n >>= 1; } return c; }

// Decode a frame of raw pad state into the events a cart subscribed to.
export function decode(prev, next, wiring) {
  const ev = [];
  for (const c of Object.keys(wiring)) {
    const m = wiring[c] || 0;
    if (!m) continue;
    const was = !!(prev && prev[c]), is = !!(next && next[c]);
    if ((m & SIG.DOWN) && is && !was) ev.push({ control: c, signal: 'down' });
    if ((m & SIG.LIFT) && !is && was) ev.push({ control: c, signal: 'lift' });
    if (m & SIG.LEVEL) ev.push({ control: c, signal: 'is_down', value: is });
  }
  return ev;
}

// Sampling rule: the stamp is the tick the pad was read on, never the arrival tick.
export function stamp(sample, tickAtSample) {
  return { ...sample, tick: tickAtSample };
}

export function applyAt(tickNow, event) {
  return tickNow > event.tick ? event : null;
}
