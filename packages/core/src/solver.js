// SPDX-License-Identifier: Apache-2.0
import { CHIPS, transportCapacity } from './chips.js';

const KERNEL = new Set(['sched', 'log', 'link.fabric', 'time.tick', 'mem.arena', 'power']);

export function loadRegistry(manifests) {
  const map = new Map();
  for (const m of manifests) map.set(m.id, m);
  return map;
}

export function solve(layout, registry) {
  const errors = [], warnings = [], routes = [];
  const err = (code, msg, where) => errors.push({ code, severity: 'error', msg, where });
  const warn = (code, msg, where) => warnings.push({ code, severity: 'warn', msg, where });

  if (!layout || layout.format !== 1) err('E_FORMAT', 'layout.format must be 1');
  const devices = (layout.devices || []).map(d => ({ ...d }));
  if (devices.length === 0) err('E_NO_DEVICE', 'layout has no devices');

  const ids = new Set();
  for (const d of devices) {
    if (ids.has(d.id)) err('E_DEVICE_DUP', `duplicate device id '${d.id}'`, d.id);
    ids.add(d.id);
    if (!CHIPS[d.chip]) err('E_CHIP_UNKNOWN', `device '${d.id}' has unknown chip '${d.chip}'`, d.id);
  }

  const bindings = [];
  for (const d of devices) {
    const list = d.blocks || [];
    if (list.length === 0) err('E_EMPTY_DEVICE', `device '${d.id}' has no blocks`, d.id);
    const seen = new Set();
    for (const b of list) {
      const id = typeof b === 'string' ? b : b.id;
      const config = typeof b === 'string' ? {} : (b.config || {});
      if (seen.has(id)) err('E_BLOCK_DUP', `device '${d.id}' lists '${id}' twice`, d.id);
      seen.add(id);
      const m = registry.get(id);
      if (!m) { err('E_BLOCK_UNKNOWN', `unknown block '${id}'`, `${d.id}:${id}`); continue; }
      if (!(m.chips || []).includes(d.chip)) {
        err('E_CHIP_INELIGIBLE', `'${id}' cannot run on ${d.chip}`, `${d.id}:${id}`);
      }
      bindings.push({ device: d.id, chip: d.chip, block: id, manifest: m, config });
    }
  }

  const cores = bindings.filter(b => b.block === 'core.vm');
  if (cores.length === 0) err('E_NO_CORE', 'no core.vm placed');
  if (cores.length > 1) err('E_MULTI_CORE', `${cores.length} core.vm blocks placed`);

  const providers = new Map();
  for (const b of bindings) {
    for (const svc of b.manifest.provides || []) {
      if (!providers.has(svc)) providers.set(svc, []);
      providers.get(svc).push(b);
    }
  }

  // exclusivity
  const exclusive = new Set();
  for (const b of bindings) for (const s of b.manifest.exclusive || []) exclusive.add(s);
  for (const svc of exclusive) {
    const p = providers.get(svc) || [];
    if (p.length > 1) {
      err('E_EXCLUSIVE_DUP', `${p.length} providers of exclusive '${svc}': ${p.map(x => `${x.device}:${x.block}`).join(', ')}`, svc);
    }
  }

  // link graph
  const links = (layout.links || []).map((l, i) => ({ ...l, index: i }));
  for (const l of links) {
    if (!ids.has(l.a)) err('E_LINK_DEVICE', `link names unknown device '${l.a}'`, `link${l.index}`);
    if (!ids.has(l.b)) err('E_LINK_DEVICE', `link names unknown device '${l.b}'`, `link${l.index}`);
  }
  const adj = new Map();
  for (const l of links) {
    if (!adj.has(l.a)) adj.set(l.a, []);
    if (!adj.has(l.b)) adj.set(l.b, []);
    adj.get(l.a).push({ to: l.b, link: l });
    adj.get(l.b).push({ to: l.a, link: l });
  }
  const path = (from, to) => {
    if (from === to) return [];
    const q = [[from, []]], seen = new Set([from]);
    while (q.length) {
      const [cur, p] = q.shift();
      for (const e of adj.get(cur) || []) {
        if (seen.has(e.to)) continue;
        const np = [...p, e.link];
        if (e.to === to) return np;
        seen.add(e.to);
        q.push([e.to, np]);
      }
    }
    return null;
  };

  // requirement edges
  for (const b of bindings) {
    for (const svc of b.manifest.requires || []) {
      if (KERNEL.has(svc)) continue;
      const p = providers.get(svc);
      if (!p || p.length === 0) {
        err('E_REQUIRE_UNMET', `'${b.block}' requires '${svc}' but nothing provides it`, `${b.device}:${b.block}`);
        continue;
      }
      const local = p.find(x => x.device === b.device);
      const chosen = local || p[0];
      if (!local) {
        const route = path(b.device, chosen.device);
        if (!route) {
          err('E_NO_PATH', `no link path from '${b.device}' to '${chosen.device}' for '${svc}'`, `${b.device}:${b.block}`);
          continue;
        }
        routes.push({ service: svc, consumer: `${b.device}:${b.block}`, provider: `${chosen.device}:${chosen.block}`, hops: route.length, local: false });
        const rate = (chosen.manifest.link_rates || {})[svc] || 0;
        for (const l of route) l._load = (l._load || 0) + rate;
      } else {
        routes.push({ service: svc, consumer: `${b.device}:${b.block}`, provider: `${chosen.device}:${chosen.block}`, hops: 0, local: true });
      }
    }
    for (const svc of b.manifest.optional || []) {
      if (!providers.has(svc)) warnings.push({ code: 'W_OPTIONAL_MISSING', severity: 'info', msg: `'${b.block}' optional '${svc}' not provided`, where: `${b.device}:${b.block}` });
    }
  }

  // resources
  const devicesOut = devices.map(d => {
    const chip = CHIPS[d.chip];
    const mine = bindings.filter(b => b.device === d.id);
    const flash = mine.reduce((a, b) => a + (b.manifest.memory?.flash || 0), 0);
    const ram = mine.reduce((a, b) => a + (b.manifest.memory?.ram || 0), 0);
    const psram = mine.reduce((a, b) => a + (b.manifest.memory?.psram || 0), 0);
    const flashBudget = chip.flash - chip.reserveFlash;
    const ramBudget = chip.ram - chip.reserveRam;
    if (flash > flashBudget) err('E_FLASH', `${d.id}: ${flash} B code+rodata over ${flashBudget} B budget`, d.id);
    if (ram > ramBudget) err('E_RAM', `${d.id}: ${ram} B static over ${ramBudget} B budget`, d.id);
    if (psram > (d.psram_kb ? d.psram_kb * 1024 : chip.psram)) err('E_PSRAM', `${d.id}: needs ${psram} B PSRAM`, d.id);
    const claims = new Map();
    for (const b of mine) for (const p of b.manifest.peripherals || []) {
      if (claims.has(p)) err('E_PERIPHERAL', `${d.id}: '${p}' claimed by '${claims.get(p)}' and '${b.block}'`, d.id);
      else claims.set(p, b.block);
    }
    return {
      id: d.id, chip: d.chip, chipName: chip.name,
      blocks: mine.map(b => b.block),
      flash, flashBudget, ram, ramBudget, psram,
      peripherals: [...claims.keys()],
    };
  });

  for (const l of links) {
    const cap = transportCapacity(l);
    const load = l._load || 0;
    const pct = cap ? load / cap : 0;
    if (pct > 0.7) warn('W_LINK_HEADROOM', `link ${l.a}<->${l.b}: ${Math.round(load)} B/s of ${Math.round(cap)} (${Math.round(pct * 100)}%)`, `link${l.index}`);
    l.capacity = cap; l.load = load; l.utilisation = pct;
  }
  if (!providers.has('display.out')) warn('W_NO_DISPLAY', 'no display.out provider — headless build');
  const linked = new Set(links.flatMap(l => [l.a, l.b]));
  for (const d of devices) if ((d.blocks || []).length && !linked.has(d.id)) warn('W_SINGLE_NODE', `device '${d.id}' is not linked`, d.id);

  return { ok: errors.length === 0, errors, warnings, routes, devices: devicesOut, links };
}

export function formatDiagnostics(res) {
  const lines = [];
  for (const e of res.errors) lines.push(`${e.severity.toUpperCase()} ${e.code} ${e.msg}${e.where ? ` [${e.where}]` : ''}`);
  for (const w of res.warnings) lines.push(`${w.severity.toUpperCase().padEnd(5)} ${w.code} ${w.msg}${w.where ? ` [${w.where}]` : ''}`);
  return lines.join('\n');
}

export function summary(res) {
  const kb = n => `${(n / 1024).toFixed(1)} KB`;
  return res.devices.map(d => `${d.id} (${d.chipName}): ${d.blocks.length} blocks · flash ${kb(d.flash)}/${kb(d.flashBudget)} · ram ${kb(d.ram)}/${kb(d.ramBudget)}`).join('\n');
}
