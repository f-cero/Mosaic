#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { solve, loadRegistry, formatDiagnostics, summary } from '../src/solver.js';
import { checkTheme, packTheme, readContainer } from '../src/theme.js';
import { planFlash, layoutCrc } from '../src/plan.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const blocksDir = path.join(root, 'blocks');

function registry() {
  const ms = fs.readdirSync(blocksDir).filter(f => f.endsWith('.json')).map(f => JSON.parse(fs.readFileSync(path.join(blocksDir, f), 'utf8')));
  return loadRegistry(ms);
}
const readJson = p => JSON.parse(fs.readFileSync(p, 'utf8'));
const [cmd, sub, ...rest] = process.argv.slice(2);

function usage() {
  console.log(`msflash — Mosaic layout and theme tooling

  validate <layout.json>         solve a layout, print routes and budgets
  plan     <layout.json> [dev]   what would be written, per device (dev = devices.json)
  theme check <dir|file>         validate a theme directory or container
  theme pack  <dir> <out.theme16>
  theme info  <file.theme16>
  blocks                          list blocks and their chips
`);
}

if (cmd === 'validate') {
  const layout = readJson(sub);
  const res = solve(layout, registry());
  console.log(summary(res));
  console.log('\nroutes:');
  for (const r of res.routes) console.log(`  ${r.service.padEnd(12)} ${r.consumer} -> ${r.provider} ${r.local ? 'local' : `${r.hops} hop`}`);
  console.log('\nlinks:');
  for (const l of res.links) console.log(`  ${l.a}<->${l.b} ${l.transport} ${Math.round(l.utilisation * 100)}% of ${Math.round(l.capacity)} B/s`);
  const diag = formatDiagnostics(res);
  if (diag) console.log(`\n${diag}`);
  console.log(res.ok ? '\nOK' : '\nFAILED');
  process.exit(res.ok ? 0 : 1);
} else if (cmd === 'plan') {
  const layout = readJson(sub);
  const res = solve(layout, registry());
  const attached = rest[0] ? readJson(rest[0]).devices : [];
  const p = planFlash(layout, res, attached);
  for (const o of p.ops) console.log(`${o.device.padEnd(6)} ${o.action.padEnd(15)} ${o.reason}`);
  console.log(`\n${p.writes} write(s), ~${p.seconds}s, layout crc ${layoutCrc(layout).toString(16).padStart(8, '0')}`);
  process.exit(res.ok ? 0 : 1);
} else if (cmd === 'theme' && sub === 'check') {
  const r = checkTheme(rest[0]);
  for (const e of r.errors) console.log(`ERROR ${e.code} ${e.msg}`);
  for (const w of r.warnings) console.log(`WARN  ${w.code} ${w.msg}`);
  console.log(r.ok ? 'OK' : 'FAILED');
  process.exit(r.ok ? 0 : 1);
} else if (cmd === 'theme' && sub === 'pack') {
  const r = packTheme(rest[0], rest[1]);
  for (const e of r.errors || []) console.log(`ERROR ${e.code} ${e.msg}`);
  for (const w of r.warnings || []) console.log(`WARN  ${w.code} ${w.msg}`);
  if (r.ok) console.log(`packed ${r.bytes} B, ${r.entries.length} entries -> ${rest[1]}`);
  process.exit(r.ok ? 0 : 1);
} else if (cmd === 'theme' && sub === 'info') {
  const r = readContainer(fs.readFileSync(rest[0]));
  for (const e of r.entries) console.log(`${String(e.kind).padStart(2)} ${e.name.padEnd(20)} ${e.size} B`);
  console.log(r.ok ? 'OK' : `FAILED: ${r.errors.map(e => e.code).join(', ')}`);
  process.exit(r.ok ? 0 : 1);
} else if (cmd === 'blocks') {
  for (const m of registry().values()) console.log(`${m.id.padEnd(16)} ${m.version.padEnd(8)} ram ${String(m.memory.ram).padStart(6)}  [${m.chips.join(', ')}]`);
} else usage();
