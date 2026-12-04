// SPDX-License-Identifier: Apache-2.0
import { crc32 } from './crc.js';
import { compileExpr } from './expr.js';
import fs from 'node:fs';
import path from 'node:path';

export const KIND = {
  BG_TILES: 1, BG_MAP: 2, PALETTE: 3, SPRITES: 4, AFFINE: 5, BANK: 6,
  MIDI: 7, PROGRAM: 8, MANIFEST: 9, ANIM: 10, MVID: 11, MATRICES: 12,
  THEME: 30,
};

const ASSET_KIND = {
  '.mid': KIND.MIDI, '.sbn': KIND.BANK, '.mvid': KIND.MVID,
  '.tiles': KIND.BG_TILES, '.map': KIND.BG_MAP, '.pal': KIND.PALETTE,
  '.spr': KIND.SPRITES, '.aff': KIND.AFFINE, '.mat': KIND.MATRICES,
  '.json': KIND.THEME,
};

const EXPR_KEYS = new Set(['x','y','w','h','scroll','matrix','scale','rot','fade','alpha','speed','phase','parallax','zoom','skew','step','offset']);
const LIMITS = { tiles: 1024, sprites: 128, themeBytes: 16 * 1024 * 1024, jsonBytes: 64 * 1024 };
const REQUIRED = ['format', 'id', 'name', 'version', 'layers', 'layout', 'motion'];

export function loadThemeDir(dir) {
  const jf = path.join(dir, 'theme.json');
  const raw = fs.readFileSync(jf, 'utf8');
  return { json: JSON.parse(raw), raw, dir };
}

export function checkTheme(dir) {
  const errors = [], warnings = [];
  const err = (code, msg) => errors.push({ code, msg });
  const warn = (code, msg) => warnings.push({ code, msg });
  let t, raw;
  try { const l = loadThemeDir(dir); t = l.json; raw = l.raw; }
  catch (e) { return { ok: false, errors: [{ code: 'E_JSON', msg: e.message }], warnings: [] }; }

  for (const k of REQUIRED) if (t[k] === undefined) err('E_FIELD', `missing '${k}'`);
  if (t.format !== 1) err('E_FORMAT', 'format must be 1');
  if (!/^[a-z0-9][a-z0-9-]{1,31}$/.test(t.id || '')) err('E_ID', 'id must be kebab-case, 2-32 chars');
  if (Buffer.byteLength(raw) > LIMITS.jsonBytes) err('E_JSON_SIZE', `theme.json ${Buffer.byteLength(raw)} B over ${LIMITS.jsonBytes}`);

  const req = t.requires || {};
  if ((req.sprites || 0) > LIMITS.sprites) err('E_SPRITES', `requires ${req.sprites} sprites, max ${LIMITS.sprites}`);
  if (!['text', 'rich', 'affine', 'affine2'].includes(req.mode || 'rich')) err('E_MODE', `unknown PPU mode '${req.mode}'`);

  const layers = Array.isArray(t.layers) ? t.layers : [];
  if (layers.length === 0) err('E_LAYERS', 'no layers');
  if (layers.length > 3) warn('W_LAYERS', `${layers.length} layers; PPU has 2 BG + sprites`);
  const types = new Set(['affine', 'tilemap', 'sprite', 'mvid']);
  for (const [i, l] of layers.entries()) {
    if (!types.has(l.type)) err('E_LAYER_TYPE', `layer ${i}: unknown type '${l.type}'`);
    if (!l.asset && !l.procedural) warn('W_LAYER_ASSET', `layer ${i} '${l.id || i}' has neither asset nor procedural fill`);
    if (l.asset) {
      const base = path.join(dir, 'assets', l.asset);
      const found = Object.keys(ASSET_KIND).some(ext => fs.existsSync(base + ext));
      if (!found) warn('W_ASSET_MISSING', `layer ${i}: asset '${l.asset}' not in assets/ yet`);
    }
    for (const [k, v] of Object.entries(l)) {
      if (!EXPR_KEYS.has(k)) continue;
      if (typeof v === 'string') tryExpr(v, `layers[${i}].${k}`, err);
      if (Array.isArray(v)) v.forEach((x, j) => { if (typeof x === 'string') tryExpr(x, `layers[${i}].${k}[${j}]`, err); });
      if (v && typeof v === 'object' && !Array.isArray(v)) for (const [k2, v2] of Object.entries(v)) {
        if (typeof v2 === 'string') tryExpr(v2, `layers[${i}].${k}.${k2}`, err);
      }
    }
  }

  const layouts = t.layout || {};
  if (!layouts.landscape) err('E_LAYOUT', 'layout.landscape is required');
  for (const [name, L] of Object.entries(layouts)) {
    const [W, H] = name === 'portrait' ? [240, 320] : [320, 240];
    for (const key of ['focus', 'strip', 'title', 'status']) {
      const r = L[key];
      if (!r) { err('E_LAYOUT', `layout.${name}.${key} missing`); continue; }
      for (const [rk, rv] of Object.entries(r)) {
        if (typeof rv === 'string' && ['x', 'y', 'w', 'h'].includes(rk)) {
          tryExpr(rv, `layout.${name}.${key}.${rk}`, err);
        }
        if (typeof rv === 'number' && ['x', 'y', 'w', 'h'].includes(rk)) {
          const lim = rk === 'x' || rk === 'w' ? W : H;
          if (rv < 0 || rv > lim) err('E_LAYOUT', `layout.${name}.${key}.${rk}=${rv} outside 0..${lim}`);
        }

      }
    }
  }

  const car = t.motion?.carousel;
  if (!car) err('E_MOTION', 'motion.carousel missing');
  else {
    if (!['spring', 'ease', 'snap'].includes(car.type)) err('E_MOTION', `unknown carousel type '${car.type}'`);
    if (car.type === 'spring' && (!(car.stiffness > 0) || !(car.damping > 0))) err('E_MOTION', 'spring needs stiffness and damping');
  }

  const fa = t.fallback || {};
  if (fa.boot_timeout_ms && fa.boot_timeout_ms > 1500) warn('W_BOOT', 'fallback.boot_timeout_ms > 1500 risks a slow cold boot');

  return { ok: errors.length === 0, errors, warnings, theme: t };
}

function tryExpr(src, where, err) {
  try { compileExpr(src); } catch (e) { err('E_EXPR', `${where}: ${e.message}`); }
}

export function packTheme(dir, outFile) {
  const { json, raw } = loadThemeDir(dir);
  const chk = checkTheme(dir);
  if (!chk.ok) return { ok: false, errors: chk.errors, warnings: chk.warnings };
  const warnings = [...chk.warnings];
  const entries = [{ name: 'theme', kind: KIND.THEME, data: Buffer.from(raw, 'utf8') }];

  const assetsDir = path.join(dir, 'assets');
  if (fs.existsSync(assetsDir)) {
    for (const f of fs.readdirSync(assetsDir).sort()) {
      const ext = path.extname(f).toLowerCase();
      const kind = ASSET_KIND[ext];
      if (kind === undefined) { warnings.push({ code: 'W_SKIP', msg: `skipped '${f}' (no encoder for ${ext})` }); continue; }
      const data = fs.readFileSync(path.join(assetsDir, f));
      entries.push({ name: path.basename(f, ext), kind, data });
    }
  }
  entries.sort((a, b) => a.name.localeCompare(b.name));
  const buf = buildContainer(entries);
  if (buf.length > LIMITS.themeBytes) return { ok: false, errors: [{ code: 'E_THEME_SIZE', msg: `${buf.length} B` }], warnings };
  fs.writeFileSync(outFile, buf);
  const read = readContainer(fs.readFileSync(outFile));
  return { ok: read.ok, bytes: buf.length, entries: read.entries, warnings, errors: read.errors };
}

// A cart may carry a theme for in-game UI, and optionally install it as the
// system theme. The firmware reads kind 30 out of any mounted cart and offers it.
export function extractTheme(cartBuf) {
  const c = readContainer(cartBuf);
  if (!c.ok) return { ok: false, errors: c.errors };
  const hit = c.entries.find(e => e.kind === KIND.THEME);
  if (!hit) return { ok: false, errors: [{ code: 'E_NO_THEME', msg: 'cart carries no theme' }] };
  const off = c.offsets?.[hit.name];
  return { ok: true, entry: hit };
}

export function buildContainer(entries) {
  const tocOff = 20;
  const tocLen = entries.length * 48;
  let off = tocOff + tocLen;
  const toc = Buffer.alloc(tocLen);
  const payloads = [];
  entries.forEach((e, i) => {
    const base = i * 48;
    Buffer.from(e.name.slice(0, 31), 'ascii').copy(toc, base);
    toc.writeUInt32LE(e.kind, base + 32);
    toc.writeUInt32LE(off, base + 36);
    toc.writeUInt32LE(e.data.length, base + 40);
    toc.writeUInt32LE(crc32(e.data), base + 44);
    payloads.push(e.data);
    off += e.data.length;
  });
  const head = Buffer.alloc(20);
  head.write('RT16', 0, 'ascii');
  head.writeUInt16LE(2, 4);
  head.writeUInt16LE(1, 6); // MS_CART_F_EXT
  head.writeUInt32LE(entries.length, 8);
  head.writeUInt32LE(tocOff, 12);
  head.writeUInt32LE(crc32(toc), 16);
  return Buffer.concat([head, toc, ...payloads]);
}

export function readContainer(buf) {
  const errors = [];
  if (buf.length < 20) return { ok: false, errors: [{ code: 'E_HEADER', msg: 'short file' }], entries: [] };
  if (buf.toString('ascii', 0, 4) !== 'RT16') return { ok: false, errors: [{ code: 'E_MAGIC', msg: 'not a cart16/theme16 container' }], entries: [] };
  const ver = buf.readUInt16LE(4);
  const flags = buf.readUInt16LE(6);
  const count = buf.readUInt32LE(8);
  const tocOff = buf.readUInt32LE(12);
  if (ver !== 2) errors.push({ code: 'E_VER', msg: `version ${ver}` });
  if (tocOff !== 20) errors.push({ code: 'E_TOC', msg: `toc_off ${tocOff}` });
  if (count === 0 || count > 64) errors.push({ code: 'E_COUNT', msg: `count ${count}` });
  if (buf.length < tocOff + count * 48) return { ok: false, errors: [...errors, { code: 'E_TRUNC', msg: 'TOC truncated' }], entries: [] };
  const toc = buf.subarray(tocOff, tocOff + count * 48);
  if (crc32(toc) !== buf.readUInt32LE(16)) errors.push({ code: 'E_TOC_CRC', msg: 'TOC CRC mismatch' });
  if (!(flags & 1)) errors.push({ code: 'E_EXT', msg: 'MS_CART_F_EXT not set' });
  const entries = [];
  for (let i = 0; i < count; i++) {
    const b = i * 48;
    const name = toc.toString('ascii', b, b + 32).replace(/\0+$/, '');
    const kind = toc.readUInt32LE(b + 32);
    const off = toc.readUInt32LE(b + 36);
    const size = toc.readUInt32LE(b + 40);
    const crc = toc.readUInt32LE(b + 44);
    if (off + size > buf.length) { errors.push({ code: 'E_RANGE', msg: `${name} out of range` }); continue; }
    if (kind === KIND.PROGRAM) errors.push({ code: 'E_CODE_IN_THEME', msg: `${name}: PROGRAM kind is not allowed in a theme` });
    const data = buf.subarray(off, off + size);
    if (crc32(data) !== crc) errors.push({ code: 'E_CRC', msg: `${name} payload CRC` });
    entries.push({ name, kind, size, off, crc });
  }
  return { ok: errors.length === 0, errors, entries, header: { ver, flags, count } };
}
