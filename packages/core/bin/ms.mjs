#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { assemble, loadModules, report, formatIssues } from '../src/assemble.js';
import { emit } from '../src/emit.js';
import { checkTheme, packTheme, readContainer, extractTheme } from '../src/theme.js';
import { classOf, simulate, rateFor } from '../src/urgency.js';
import { resolveWiring, emitEventTable } from '../src/input.js';
import { detectPlan } from '../src/usb.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const j = p => JSON.parse(fs.readFileSync(p, 'utf8'));
const [cmd, ...rest] = process.argv.slice(2);
const flags = Object.fromEntries(rest.filter(a => a.startsWith('--')).map(a => { const [k, v] = a.slice(2).split('='); return [k, v ?? true]; }));
const args = rest.filter(a => !a.startsWith('--'));

function load(selPath) {
  const sel = j(selPath);
  const modules = loadModules(root, (flags['module-dir'] || '').split(':').filter(Boolean));
  const board = j(path.join(root, sel.board));
  return { sel, board, modules, res: assemble(root, sel, modules, board) };
}

switch (cmd) {
  case 'cc': { // CC every ESP in the system
    const { res } = load(args[0]);
    console.log(report(res));
    const issues = formatIssues(res);
    if (issues) console.log('\n' + issues);
    console.log(res.ok ? '\nOK' : '\nFAILED');
    process.exit(res.ok ? 0 : 1);
    break;
  }
  case 'build': {
    const { res } = load(args[0]);
    if (!res.ok) { console.error(formatIssues(res)); process.exit(1); }
    const out = args[1] || 'build';
    for (const f of emit(root, res, path.join(root, out))) console.log('  ' + f);
    console.log(`\n${res.devices.length} ROM project(s) in ${out}/`);
    break;
  }
  case 'detect': {
    // ports.json: [{path, vid, pid}], replies.json: {path: {...handshake}}
    const ports = j(args[0] || '/dev/null').ports || [];
    const replies = args[1] ? j(args[1]) : {};
    const p = detectPlan(ports, replies);
    if (p.empty) console.log('no serial ports found');
    for (const f of p.found) console.log(`${f.path.padEnd(18)} ${f.vid}:${f.pid}  ${f.bridge.padEnd(28)} ${String(f.chip || '?').padEnd(9)} ${f.state.padEnd(16)} ${f.confidence}`);
    for (const a of p.ambiguous) console.log(`ambiguous: ${a.paths.length} boards look like ${a.chip} — ask which`);
    break;
  }
  case 'theme': {
    const [sub, a, b] = args;
    if (sub === 'check') { const r = checkTheme(a); console.log(formatIssues({ errors: r.errors, warnings: r.warnings }) || 'OK'); process.exit(r.ok ? 0 : 1); }
    if (sub === 'pack') { const r = packTheme(a, b); if (!r.ok) { console.log(formatIssues({ errors: r.errors, warnings: r.warnings })); process.exit(1); } console.log(`packed ${r.bytes} B`); }
    if (sub === 'info') { const r = readContainer(fs.readFileSync(a)); for (const e of r.entries) console.log(`${String(e.kind).padStart(2)} ${e.name.padEnd(18)} ${e.size} B`); }
    if (sub === 'from-cart') { const r = extractTheme(fs.readFileSync(a)); console.log(r.ok ? `theme '${r.entry.name}' ${r.entry.size} B` : r.errors.map(e => e.msg).join(', ')); }
    break;
  }
  case 'urgency': {
    const decls = args.length ? args.map(s => { const [svc, ms, ...f] = s.split(':'); const d = { deadline_ms: Number(ms) }; for (const x of f) d[x] = true; return { svc, decl: d }; })
      : [{ svc: 'input.pad', decl: { deadline_ms: 16.7 } }, { svc: 'audio.sink', decl: { deadline_ms: 133, droppable: true } }, { svc: 'fs.read', decl: { deadline_ms: 1000, droppable: true, starvable: true } }];
    for (const { svc, decl } of decls) { const c = classOf(decl); console.log(`${svc.padEnd(14)} ${String(c.rate).padStart(3)}/tick  ${c.ticks} ticks  ${decl.droppable ? 'droppable ' : ''}${decl.coalesce ? 'coalesce ' : ''}${decl.starvable ? 'starvable' : ''}`); }
    console.log('\ntrace:');
    for (const e of simulate(decls, 10)) console.log(`  t${String(e.t).padStart(2)} ${e.event.padEnd(9)} ${e.svc.padEnd(12)} u=${e.u}`);
    break;
  }
  case 'inputs': {
    const mask = args[0] ? JSON.parse(args[0]) : 7;
    const w = resolveWiring(mask), t = emitEventTable(mask);
    console.log(`${w.dropped.length} unwired signal(s) removed; ${t.slots} event slot(s) shipped`);
    for (const r of t.rows) console.log(`  ${r.control.padEnd(8)} kind ${r.kind} (${r.slots})`);
    break;
  }
  default:
    console.log(`mosaic suite — ms

  ms cc <selection.json>              assemble and check every chip
  ms build <selection.json> [dir]     write one ESP-IDF project per chip
  ms detect <ports.json> [replies]    enumerate attached boards
  ms theme check|pack|info|from-cart
  ms urgency [svc:deadline_ms[:flags]] print rates and a trace
  ms inputs [mask-json]               show which signals a build ships
`);
}
