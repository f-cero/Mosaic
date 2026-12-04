import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { solve, loadRegistry } from '../src/solver.js';
import { checkTheme, packTheme, readContainer } from '../src/theme.js';
import { planFlash, layoutCrc } from '../src/plan.js';
import { compileExpr } from '../src/expr.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const reg = loadRegistry(fs.readdirSync(path.join(root, 'blocks')).map(f => JSON.parse(fs.readFileSync(path.join(root, 'blocks', f), 'utf8'))));
const layout = () => JSON.parse(fs.readFileSync(path.join(root, 'examples/layouts/reference.json'), 'utf8'));

test('reference layout solves clean', () => {
  const r = solve(layout(), reg);
  assert.equal(r.ok, true, JSON.stringify(r.errors));
  assert.equal(r.routes.find(x => x.service === 'display.out').local, false);
  assert.equal(r.links[0].utilisation > 0, true);
});

test('no core is an error', () => {
  const l = layout();
  l.devices[0].blocks = ['shell.ui', 'storage.sd'];
  assert.equal(solve(l, reg).errors.some(e => e.code === 'E_NO_CORE'), true);
});

test('two displays are an exclusivity error', () => {
  const l = layout();
  l.devices[0].blocks.push('display.ppu16');
  assert.equal(solve(l, reg).errors.some(e => e.code === 'E_EXCLUSIVE_DUP'), true);
});

test('chip eligibility is enforced', () => {
  const l = layout();
  l.devices[1].blocks.push('shell.ui'); // shell has no esp32 build
  assert.equal(solve(l, reg).errors.some(e => e.code === 'E_CHIP_INELIGIBLE'), true);
});

test('a block over the RAM envelope is refused', () => {
  const heavy = { id: 'test.hog', version: '1.0.0', provides: ['x'], requires: [], chips: ['esp32'], memory: { flash: 1000, ram: 600 * 1024, psram: 0 }, peripherals: [] };
  const r = loadRegistry([...reg.values(), heavy]);
  const l = { format: 1, devices: [{ id: 'c', chip: 'esp32', blocks: ['core.vm', 'test.hog'] }], links: [] };
  assert.equal(solve(l, r).errors.some(e => e.code === 'E_RAM'), true);
});

test('slow link warns on headroom', () => {
  const l = layout();
  l.links[0].baud = 115200;
  assert.equal(solve(l, reg).warnings.some(w => w.code === 'W_LINK_HEADROOM'), true);
});

test('expression language is total', () => {
  assert.equal(compileExpr('t*8+sin(t*0.5)').length > 2, true);
  assert.throws(() => compileExpr('x=1'));
  assert.throws(() => compileExpr('system("rm")'));
  assert.throws(() => compileExpr('t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t+t*t'));
});

test('orbit theme validates', () => {
  const r = checkTheme(path.join(root, 'examples/themes/orbit'));
  assert.equal(r.ok, true, JSON.stringify(r.errors));
});

test('theme packs and reads back', () => {
  const out = '/tmp/orbit.theme16';
  const r = packTheme(path.join(root, 'examples/themes/orbit'), out);
  assert.equal(r.ok, true, JSON.stringify(r.errors));
  const c = readContainer(fs.readFileSync(out));
  assert.equal(c.ok, true);
  assert.equal(c.entries[0].kind, 30);
});

test('plan writes only layout when firmware matches', () => {
  const l = layout();
  const r = solve(l, reg);
  const attached = l.devices.map(d => ({ id: d.id, firmware_build: l.firmware_build, layout_crc: layoutCrc(l) }));
  const p = planFlash(l, r, attached);
  assert.equal(p.writes, 0);
  attached[0].layout_crc = 0;
  assert.equal(planFlash(l, r, attached).ops[0].action, 'layout');
});

test('bad layout rect is rejected', () => {
  const dir = '/tmp/bad-theme';
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  const t = JSON.parse(fs.readFileSync(path.join(root, 'examples/themes/orbit/theme.json'), 'utf8'));
  t.layout.landscape.focus.w = 900;
  fs.writeFileSync(path.join(dir, 'theme.json'), JSON.stringify(t));
  assert.equal(checkTheme(dir).ok, false);
});
