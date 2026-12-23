import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { assemble, loadModules } from '../src/assemble.js';
import { emit } from '../src/emit.js';
import { planFlash } from '../src/plan2.js';
import * as U from '../src/urgency.js';
import * as I from '../src/input.js';
import { checkTheme, packTheme, readContainer } from '../src/theme.js';
import { detectPlan } from '../src/usb.js';
import { compileExpr } from '../src/expr.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const mods = loadModules(root);
const board = JSON.parse(fs.readFileSync(path.join(root, 'boards/reference.json'), 'utf8'));
const sel = () => JSON.parse(fs.readFileSync(path.join(root, 'examples/selection-reference.json'), 'utf8'));

test('reference selection assembles', () => {
  const r = assemble(root, sel(), mods, board);
  assert.equal(r.ok, true, JSON.stringify(r.errors));
  assert.equal(r.devices.length, 2);
  const cyd = r.devices.find(d => d.id === 'cyd');
  const p4 = r.devices.find(d => d.id === 'p4');
  assert.equal(cyd.mods.some(m => m.id === 'core.vm'), false);
  // the CYD is a pure provider: the core pushes frames and audio to it, it calls nothing back
  assert.equal(cyd.remote.length, 0);
  assert.equal(p4.remote.some(x => x.svc === 'display.out' && x.provider === 'cyd'), true);
});

test('no runtime is refused', () => {
  const s = sel(); s.devices.p4 = s.devices.p4.filter(x => x !== 'core.vm');
  assert.equal(assemble(root, s, mods, board).errors.some(e => e.code === 'E_NO_CORE'), true);
});

test('two runtimes are refused', () => {
  const s = sel(); s.devices.cyd.push('core.vm');
  assert.equal(assemble(root, s, mods, board).errors.some(e => e.code === 'E_MULTI_CORE'), true);
});

test('a chip without a build for a module is refused', () => {
  const s = sel(); s.devices.cyd.push('shell.ui');
  assert.equal(assemble(root, s, mods, board).errors.some(e => e.code === 'E_CHIP_INELIGIBLE'), true);
});

test('two modules providing one service on a chip is refused', () => {
  const twin = { id: 'display.twin', version: '1.0.0', tier: 'feature', provides: ['display.out'],
    requires: ['bus.fabric'], chips: ['esp32'], memory: { flash: 1000, ram: 100 }, peripherals: [], sources: [] };
  const m2 = loadModules(root); m2.set('display.twin', twin);
  const s = sel(); s.devices.cyd.push('display.twin');
  assert.equal(assemble(root, s, m2, board).errors.some(e => e.code === 'E_DUP_PROVIDER'), true);
  const s2 = sel(); s2.devices.cyd.push('display.ppu16');
  assert.equal(assemble(root, s2, mods, board).errors.some(e => e.code === 'E_DUP'), true);
});

test('unmet requirement is refused', () => {
  const s = sel(); s.devices.p4 = ['core.vm', 'shell.ui'];
  assert.equal(assemble(root, s, mods, board).errors.some(e => e.code === 'E_REQUIRE_UNMET'), true);
});

test('third-party module slots in without touching the tool', () => {
  const s = JSON.parse(fs.readFileSync(path.join(root, 'examples/selection-weather.json'), 'utf8'));
  const r = assemble(root, s, mods, board);
  assert.equal(r.ok, true, JSON.stringify(r.errors));
  const p4 = r.devices.find(d => d.id === 'p4');
  assert.equal(p4.mods.some(m => m.id === 'sensor.bme280'), true);
  assert.equal(p4.peripherals.includes('i2c0'), true);
});

test('emit writes a project per chip with proxies only where needed', () => {
  const r = assemble(root, sel(), mods, board);
  const out = '/tmp/msbuild';
  fs.rmSync(out, { recursive: true, force: true });
  const files = emit(root, r, out);
  assert.equal(files.some(f => f.split(path.sep).join('/').includes('cyd/main/generated/ms_proxy.c')), true);
  const cydProxy = fs.readFileSync(path.join(out, 'cyd/main/generated/ms_proxy.c'), 'utf8');
  assert.match(cydProxy, /consumes nothing remote/);
  const p4Proxy = fs.readFileSync(path.join(out, 'p4/main/generated/ms_proxy.c'), 'utf8');
  assert.match(p4Proxy, /ms_proxy_display_out/);
  const cfg = fs.readFileSync(path.join(out, 'cyd/main/generated/ms_config.h'), 'utf8');
  assert.match(cfg, /MS_DEVICE_NODE\s+2/);
});

test('urgency rates follow deadlines', () => {
  assert.equal(U.rateFor(16.7), 255);
  assert.equal(U.rateFor(33.3), 128);
  assert.equal(U.rateFor(133), 32);
  assert.ok(U.rateFor(5000) <= 2);
});

test('input outranks bulk and never drops', () => {
  const log = U.simulate([
    { svc: 'fs.read', decl: { deadline_ms: 1000, droppable: true, starvable: true } },
    { svc: 'input.pad', decl: { deadline_ms: 16.7 } },
    { svc: 'audio.sink', decl: { deadline_ms: 133, droppable: true } },
  ], 3);
  const first = log.find(l => l.event === 'dispatch');
  assert.equal(first.svc, 'input.pad');
  assert.equal(log.some(l => l.svc === 'input.pad' && l.event === 'dropped'), false);
});

test('a stale bulk item is starved, not serviced first', () => {
  const q = U.makeQueue();
  U.push(q, { svc: 'fs.read', ...U.classOf({ deadline_ms: 1000, starvable: true }) });
  for (let i = 0; i < 120; i++) U.tick(q);
  assert.equal(q.items[0].u, U.U_MAX);
  assert.equal(U.arbitrate(q).item.starvable ? U.arbitrate(q).item.u : 0, U.U_MAX);
});

test('three signals decode and unwired ones vanish', () => {
  const w = I.resolveWiring({ a: 4, b: 7 });
  assert.equal(w.wiring.a, 4);
  assert.equal(w.dropped.filter(d => d.control === 'a').length, 2);
  const ev = I.decode({ a: false }, { a: true }, w.wiring);
  assert.deepEqual(ev, [{ control: 'a', signal: 'is_down', value: true }, { control: 'b', signal: 'is_down', value: false }]);
  const only = I.decode({ a: false }, { a: true }, I.resolveWiring({ a: 4 }).wiring);
  assert.deepEqual(only, [{ control: 'a', signal: 'is_down', value: true }]);
  const t = I.emitEventTable({ a: 4, b: 7 });
  assert.equal(t.rows.length, 2);
  assert.equal(t.slots, 1 + 3);
});

test('an input event is applied on the sampling tick, not on arrival', () => {
  const e = I.stamp({ a: true }, 41);
  assert.equal(I.applyAt(41, e), null);
  assert.equal(I.applyAt(42, e).tick, 41);
});

test('default theme validates and a game can carry it', () => {
  const d = path.join(root, 'themes/default');
  const chk = checkTheme(d);
  assert.equal(chk.ok, true, JSON.stringify(chk.errors));
  const out = '/tmp/default.theme16';
  assert.equal(packTheme(d, out).ok, true);
  const c = readContainer(fs.readFileSync(out));
  assert.equal(c.entries[0].kind, 30);
});

test('theme in a cart is extracted for in-game UI', async () => {
  const { extractTheme } = await import('../src/theme.js');
  const out = '/tmp/default2.theme16';
  packTheme(path.join(root, 'themes/default'), out);
  const r = extractTheme(fs.readFileSync(out));
  assert.equal(r.ok, true);
  assert.equal(r.entry.kind, 30);
});

test('expressions stay total', () => {
  assert.ok(compileExpr('t*8+sin(t*0.5)').length > 2);
  assert.throws(() => compileExpr('os.exec("x")'));
});

test('detection reports confidence rather than guessing', () => {
  const p = detectPlan([
    { path: '/dev/ttyACM0', vid: 0x303a, pid: 0x1001 },
    { path: '/dev/ttyUSB0', vid: 0xdead, pid: 0xbeef },
  ], { '/dev/ttyACM0': { chip: 'esp32p4', device: 'p4', build: 'b1', layout_crc: 7, blocks: ['core.vm'] } });
  assert.equal(p.found[0].state, 'mosaic');
  assert.equal(p.found[0].confidence, 'handshake');
  assert.equal(p.found[1].state, 'unknown');
  assert.equal(p.found[1].chip, null);
  assert.equal(p.ambiguous.length, 0);
});

test('a stand-in is declared, marked, and refused at shipping', async (t) => {
  const { spawnSync } = await import('node:child_process');
  const os = await import('node:os');
  const bin = path.join(root, 'build/mosaic');
  if (!fs.existsSync(bin)) return t.skip('no C build; run cmake --build build first');
  const run = (cwd, ...args) => spawnSync(bin, args, { cwd, encoding: 'utf8' });

  // A copy of the one cart that ships no stand-ins, with its music marked.
  const base = path.join(root, 'games/star-bunny-32/demo');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'mosaic-standin-'));
  fs.cpSync(path.join(base, 'assets'), path.join(tmp, 'assets'), { recursive: true });
  fs.renameSync(path.join(tmp, 'assets/theme.mid'), path.join(tmp, 'assets/theme.placeholder.mid'));
  fs.writeFileSync(path.join(tmp, 'demo.mpj'),
    fs.readFileSync(path.join(base, 'star-bunny-32.mpj'), 'utf8')
      .replace('assets/theme.mid', 'assets/theme.placeholder.mid'));

  const b = run(tmp, 'build', 'demo.mpj', '-o', 'demo.mcart');
  assert.equal(b.status, 0, b.stderr);
  assert.match(b.stderr, /music is a stand-in/);

  const insp = run(tmp, 'inspect', 'demo.mcart');
  assert.equal(insp.status, 0);
  assert.match(insp.stdout, /music\s+kind=7 size=\d+\s+\[stand-in\]/);
  const marks = (insp.stdout.match(/\[stand-in\]/g) || []).length;
  assert.ok(marks >= 1);
  assert.match(insp.stdout, new RegExp(`${marks} of \\d+ assets are stand-ins`));

  assert.equal(run(tmp, 'validate', 'demo.mcart').status, 0);          // advisory
  assert.equal(run(tmp, 'validate', 'demo.mcart', '--shipping').status, 4);

  // The shipped corpus obeys the same rule: --shipping refuses exactly the carts
  // whose inspect reports a stand-in, and passes the ones that report none.
  const carts = fs.readdirSync(path.join(root, 'games'), { withFileTypes: true })
    .filter(d => d.isDirectory())
    .map(d => path.join(root, 'games', d.name, 'demo', `${d.name}.mcart`))
    .filter(f => fs.existsSync(f));
  assert.ok(carts.length >= 6);
  for (const cart of carts) {
    const marks = (run(root, 'inspect', cart).stdout.match(/\[stand-in\]/g) || []).length;
    const code = run(root, 'validate', cart, '--shipping').status;
    assert.equal(code, marks ? 4 : 0, `${path.basename(cart)}: ${marks} stand-ins`);
  }

  fs.rmSync(tmp, { recursive: true, force: true });
});
