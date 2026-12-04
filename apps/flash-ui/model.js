// SPDX-License-Identifier: Apache-2.0
// Browser model for the flasher: the same rules as packages/core, trimmed to
// what a UI needs and free of Node imports. Kept in step by the shared tests.
const CHIPS = {
  esp32:   { name: 'ESP32',     ram: 520*1024, psram: 0, flash: 4*1024*1024, reserveRam: 64*1024, reserveFlash: 700*1024 },
  esp32s3: { name: 'ESP32-S3',  ram: 512*1024, psram: 8*1024*1024, flash: 8*1024*1024, reserveRam: 64*1024, reserveFlash: 700*1024 },
  esp32c6: { name: 'ESP32-C6',  ram: 512*1024, psram: 0, flash: 8*1024*1024, reserveRam: 64*1024, reserveFlash: 700*1024 },
  esp32p4: { name: 'ESP32-P4',  ram: 768*1024, psram: 32*1024*1024, flash: 16*1024*1024, reserveRam: 96*1024, reserveFlash: 900*1024 },
};
const KERNEL = { flash: 26000, ram: 6144 };
const KERNEL_SERVICES = new Set(['bus.fabric', 'sched', 'time.tick', 'mem.arena', 'log', 'power', 'panic']);
const TICK_MS = 1000 / 60;

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  return t;
})();
function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function ticksFor(ms) { return Math.max(1, Math.round(ms / TICK_MS)); }
function rateFor(ms) { return Math.max(1, Math.min(255, Math.round(255 / ticksFor(ms)))); }
function classOf(d) {
  return { rate: rateFor(d.deadline_ms), ticks: ticksFor(d.deadline_ms),
    droppable: !!d.droppable, coalesce: !!d.coalesce, starvable: !!d.starvable };
}

function assemble(selection, modules, board) {
  const errors = [], warnings = [];
  const err = (code, msg, where) => errors.push({ code, msg, where, severity: 'error' });
  const nodes = new Map(board.devices.map((d, i) => [d.id, i + 1]));
  const devices = board.devices.map(bd => {
    const ids = selection.devices[bd.id] || [];
    const mods = ids.map(id => modules.get(id)).filter(Boolean);
    for (const id of ids) if (!modules.has(id)) err('E_UNKNOWN_MODULE', `unknown module '${id}'`, bd.id);
    return { id: bd.id, chip: bd.chip, chipName: (CHIPS[bd.chip] || {}).name || bd.chip, def: bd, mods, node: nodes.get(bd.id) };
  });
  const provides = new Map();
  for (const d of devices) for (const m of d.mods) for (const s of m.provides || []) {
    if (!provides.has(s)) provides.set(s, []);
    provides.get(s).push({ device: d.id, mod: m });
  }
  const execs = [];
  for (const d of devices) for (const m of d.mods) if ((m.provides || []).includes('exec.tick')) execs.push(`${d.id}:${m.id}`);
  if (!execs.length) err('E_NO_CORE', 'nothing provides exec.tick — no game runtime');
  if (execs.length > 1) err('E_MULTI_CORE', `${execs.length} game runtimes: ${execs.join(', ')}`);

  const routes = [];
  for (const d of devices) {
    d.local = new Map(); d.remote = [];
    for (const m of d.mods) for (const s of m.provides || []) {
      if (d.local.has(s)) err('E_DUP_PROVIDER', `two modules on '${d.id}' provide '${s}'`, d.id);
      d.local.set(s, m.id);
    }
    for (const m of d.mods) {
      if (!(m.chips || []).includes(d.chip)) err('E_CHIP_INELIGIBLE', `'${m.id}' has no ${d.chip} build`, `${d.id}:${m.id}`);
      for (const s of m.requires || []) {
        if (KERNEL_SERVICES.has(s)) { routes.push({ svc: s, local: true, kernel: true, from: `${d.id}:${m.id}`, to: `${d.id}:kernel` }); continue; }
        if (d.local.has(s)) { routes.push({ svc: s, local: true, from: `${d.id}:${m.id}`, to: `${d.id}:${d.local.get(s)}` }); continue; }
        const p = provides.get(s);
        if (!p || !p.length) { err('E_REQUIRE_UNMET', `'${m.id}' needs '${s}' and nothing provides it`, `${d.id}:${m.id}`); continue; }
        const t = p[0];
        const rate = (t.mod.urgency && t.mod.urgency[s]) ? classOf(t.mod.urgency[s]).rate : 16;
        d.remote.push({ svc: s, provider: t.device, providerModule: t.mod.id, node: nodes.get(t.device), hops: 1, rate });
        routes.push({ svc: s, local: false, from: `${d.id}:${m.id}`, to: `${t.device}:${t.mod.id}`, hops: 1 });
      }
      for (const s of m.optional || []) if (!provides.has(s)) warnings.push({ code: 'W_OPTIONAL', msg: `'${m.id}' optional '${s}' absent`, where: d.id, severity: 'info' });
    }
    const chip = CHIPS[d.chip];
    const flash = d.mods.reduce((a, m) => a + ((m.memory && m.memory.flash) || 0), 0) + KERNEL.flash;
    const ram = d.mods.reduce((a, m) => a + ((m.memory && m.memory.ram) || 0), 0) + KERNEL.ram;
    d.flash = flash; d.ram = ram;
    d.flashBudget = (bd_flash(d.def) || chip.flash) - chip.reserveFlash;
    d.ramBudget = chip.ram - chip.reserveRam;
    if (flash > d.flashBudget) err('E_FLASH', `${d.id}: ${(flash/1024).toFixed(0)} KB over ${(d.flashBudget/1024).toFixed(0)} KB`, d.id);
    if (ram > d.ramBudget) err('E_RAM', `${d.id}: ${(ram/1024).toFixed(0)} KB static over ${(d.ramBudget/1024).toFixed(0)} KB`, d.id);
  }
  return { ok: !errors.length, errors, warnings, devices, routes };
}
function bd_flash(d) { return d && d.flash_mb ? d.flash_mb * 1024 * 1024 : 0; }
