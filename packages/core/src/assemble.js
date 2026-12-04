// SPDX-License-Identifier: Apache-2.0
import fs from 'node:fs';
import path from 'node:path';
import { CHIPS } from './chips.js';
import { classOf } from './urgency.js';

export function loadModules(root, extraDirs = []) {
  const dirs = [
    ...fs.readdirSync(path.join(root, 'modules')).map(d => path.join(root, 'modules', d)),
    ...extraDirs,
  ];
  const map = new Map();
  for (const d of dirs) {
    const f = path.join(d, 'module.json');
    if (!fs.existsSync(f)) continue;
    const m = JSON.parse(fs.readFileSync(f, 'utf8'));
    m.dir = d;
    if (map.has(m.id)) throw new Error(`duplicate module id '${m.id}' (${map.get(m.id).dir} and ${d})`);
    map.set(m.id, m);
  }
  return map;
}

export function nodeIds(board) {
  const m = new Map();
  board.devices.forEach((d, i) => m.set(d.id, i + 1));
  return m;
}

export function assemble(root, selection, modules, board) {
  const errors = [], warnings = [];
  const err = (code, msg, where) => errors.push({ code, msg, where });
  const warn = (code, msg, where) => warnings.push({ code, msg, where });
  const nodes = nodeIds(board);

  const devices = board.devices.map(d => {
    const chip = CHIPS[d.chip];
    if (!chip) err('E_CHIP_UNKNOWN', `unknown chip '${d.chip}'`, d.id);
    const ids = selection.devices[d.id];
    if (!ids) { err('E_DEVICE_UNLISTED', `device '${d.id}' has no module list`, d.id); return null; }
    const mods = [];
    const seen = new Set();
    for (const id of ids) {
      if (seen.has(id)) { err('E_DUP', `'${id}' listed twice`, d.id); continue; }
      seen.add(id);
      const m = modules.get(id);
      if (!m) { err('E_UNKNOWN_MODULE', `unknown module '${id}'`, `${d.id}:${id}`); continue; }
      if (!(m.chips || []).includes(d.chip)) err('E_CHIP_INELIGIBLE', `'${id}' has no ${d.chip} build`, `${d.id}:${id}`);
      mods.push(m);
    }
    return { id: d.id, chip: d.chip, chipName: chip.name, def: d, mods, node: nodes.get(d.id) };
  }).filter(Boolean);

  // exactly one exec provider on the console
  const execs = devices.flatMap(d => d.mods.filter(m => (m.provides || []).includes('exec.tick')).map(m => ({ d, m })));
  if (execs.length === 0) err('E_NO_CORE', 'nothing provides exec.tick — no game runtime on this console');
  if (execs.length > 1) err('E_MULTI_CORE', `${execs.length} providers of exec.tick: ${execs.map(x => `${x.d.id}:${x.m.id}`).join(', ')}`);

  // provider index
  const providers = new Map();
  for (const d of devices) for (const m of d.mods) for (const s of m.provides || []) {
    if (!providers.has(s)) providers.set(s, []);
    providers.get(s).push({ device: d.id, mod: m });
  }

  // link graph
  const adj = new Map(devices.map(d => [d.id, []]));
  for (const a of devices) for (const b of devices) {
    if (a === b) continue;
    if (a.def.link && b.def.link) {
      const ha = a.def.link.uart || a.def.link.spi, hb = b.def.link.uart || b.def.link.spi;
      if (ha && hb) { adj.get(a.id).push(b.id); }
    }
  }
  const pathTo = (from, to) => {
    if (from === to) return [];
    const q = [[from, []]], seen = new Set([from]);
    while (q.length) {
      const [cur, p] = q.shift();
      for (const n of adj.get(cur) || []) {
        if (seen.has(n)) continue;
        if (n === to) return [...p, n];
        seen.add(n); q.push([n, [...p, n]]);
      }
    }
    return null;
  };

  const routes = [];
  for (const d of devices) {
    d.remote = []; d.local = new Map(); d.requires = [];
    for (const m of d.mods) for (const s of m.provides || []) d.local.set(s, m.id);
    for (const m of d.mods) {
      for (const s of m.requires || []) {
        d.requires.push({ svc: s, from: m.id });
        if (KERNEL_SERVICES.has(s)) { routes.push({ svc: s, from: `${d.id}:${m.id}`, to: `${d.id}:kernel`, hops: 0, local: true, node: d.node, kernel: true }); continue; }
        if (d.local.has(s)) { routes.push({ svc: s, from: `${d.id}:${m.id}`, to: `${d.id}:${d.local.get(s)}`, hops: 0, local: true, node: d.node }); continue; }
        const p = providers.get(s);
        if (!p || !p.length) { err('E_REQUIRE_UNMET', `'${m.id}' needs '${s}' and nothing provides it`, `${d.id}:${m.id}`); continue; }
        const target = p[0];
        const hops = pathTo(d.id, target.device);
        if (hops === null) { err('E_NO_PATH', `'${m.id}' needs '${s}' on '${target.device}' with no link between them`, `${d.id}:${m.id}`); continue; }
        const rate = (target.mod.urgency || {})[s] ? classOf(target.mod.urgency[s]).rate : 16;
        d.remote.push({ svc: s, provider: target.device, providerModule: target.mod.id, node: nodes.get(target.device), hops: hops.length, rate });
        routes.push({ svc: s, from: `${d.id}:${m.id}`, to: `${target.device}:${target.mod.id}`, hops: hops.length, local: false, node: nodes.get(target.device) });
      }
      for (const s of m.optional || []) if (!providers.has(s)) warnings.push({ code: 'W_OPTIONAL', severity: 'info', msg: `'${m.id}' optional '${s}' absent`, where: d.id });
    }
    // Two modules on one chip providing the same service is ambiguous, not clever.
    const localCount = new Map();
    for (const m of d.mods) for (const s of m.provides || []) localCount.set(s, (localCount.get(s) || 0) + 1);
    for (const [s, n] of localCount) if (n > 1) err('E_DUP_PROVIDER', `${n} modules on '${d.id}' provide '${s}'`, d.id);

    // resources
    const chip = CHIPS[d.chip];
    const flash = d.mods.reduce((a, m) => a + (m.memory?.flash || 0), 0) + KERNEL_FLASH;
    const ram = d.mods.reduce((a, m) => a + (m.memory?.ram || 0), 0) + KERNEL_RAM;
    const psramNeed = d.mods.reduce((a, m) => a + (m.memory?.psram || 0), 0);
    const flashBudget = (d.def.flash_mb ? d.def.flash_mb * 1024 * 1024 : chip.flash) - chip.reserveFlash;
    const ramBudget = chip.ram - chip.reserveRam;
    if (flash > flashBudget) err('E_FLASH', `${d.id}: ${kb(flash)} over ${kb(flashBudget)}`, d.id);
    if (ram > ramBudget) err('E_RAM', `${d.id}: ${kb(ram)} static over ${kb(ramBudget)}`, d.id);
    if (psramNeed > (d.def.psram_mb ? d.def.psram_mb * 1024 * 1024 : chip.psram)) err('E_PSRAM', `${d.id}: ${kb(psramNeed)} PSRAM`, d.id);

    // peripherals must be declared by the board
    // Buses are shared by design (two I2C devices on one bus is normal); a
    // chip-select, a DMA channel or a radio is exclusive. The prefix decides.
    const shared = p => /^(i2c|spi\d?$)/.test(p);
    const claimed = new Map();
    for (const m of d.mods) for (const p of m.peripherals || []) {
      if (claimed.has(p) && !shared(p)) err('E_PERIPHERAL', `${p} claimed by '${claimed.get(p)}' and '${m.id}'`, d.id);
      if (!claimed.has(p)) claimed.set(p, m.id);
      if (d.def.peripherals && !(p in d.def.peripherals)) {
        warn('W_NO_PINMAP', `'${m.id}' claims '${p}' which the board does not map`, d.id);
      }
    }
    if (d.mods.length === 0) err('E_EMPTY_DEVICE', `'${d.id}' has no modules`, d.id);
    d.flash = flash; d.flashBudget = flashBudget; d.ram = ram; d.ramBudget = ramBudget; d.psram = psramNeed;
    d.peripherals = [...claimed.keys()];
    d.urgency = {};
    for (const m of d.mods) for (const [svc, decl] of Object.entries(m.urgency || {})) d.urgency[svc] = classOf(decl);
  }

  // a device with modules but no route at all is a console that cannot talk
  for (const d of devices) {
    if (devices.length > 1 && !adj.get(d.id).length) warn('W_ORPHAN_DEVICE', `'${d.id}' has no link to the rest`, d.id);
  }
  if (devices.length > 1 && !devices.some(d => d.remote.length)) {
    warn('W_NO_TRAFFIC', 'no cross-chip service is used — is the split earning its complexity?');
  }

  return { ok: errors.length === 0, errors, warnings, board, devices, routes };
}

// Every ROM links these itself: they are the bridge, not modules you can move.
export const KERNEL_SERVICES = new Set(['bus.fabric', 'sched', 'time.tick', 'mem.arena', 'log', 'power', 'panic']);
const KERNEL_FLASH = 26000;
const KERNEL_RAM = 6144;
export const kb = n => `${(n / 1024).toFixed(1)} KB`;

export function formatIssues(res) {
  return [...res.errors, ...res.warnings]
    .map(e => `${(e.severity || 'error').toUpperCase().padEnd(5)} ${e.code.padEnd(18)} ${e.msg}${e.where ? ` [${e.where}]` : ''}`)
    .join('\n');
}

export function report(res) {
  const lines = [];
  for (const d of res.devices) {
    lines.push(`${d.id} (${d.chipName}, node ${d.node}) — ${d.mods.length} modules, flash ${kb(d.flash)}/${kb(d.flashBudget)}, ram ${kb(d.ram)}/${kb(d.ramBudget)}`);
    for (const m of d.mods) lines.push(`    + ${m.id.padEnd(16)} ${kb(m.memory?.flash || 0).padStart(8)} code  ${kb(m.memory?.ram || 0).padStart(7)} ram`);
    for (const r of d.remote) lines.push(`    > ${r.svc.padEnd(14)} -> node ${r.node} (${r.provider}) ${r.hops} hop, urgency ${r.rate}/tick`);
  }
  return lines.join('\n');
}
