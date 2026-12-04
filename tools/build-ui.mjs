// Builds one self-contained UI file: model code + module data + board + selection.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const read = p => fs.readFileSync(path.join(root, p), 'utf8');
const strip = s => s.replace(/^import .*$/gm, '').replace(/^export (const|function|let|class)/gm, '$1');
const model = read('apps/flash-ui/model.js').replace(/^export /gm, '');
const modules = fs.readdirSync(path.join(root, 'modules')).map(d => {
  const f = path.join(root, 'modules', d, 'module.json');
  return fs.existsSync(f) ? JSON.parse(fs.readFileSync(f, 'utf8')) : null;
}).filter(Boolean);
const board = JSON.parse(read('boards/reference.json'));
const selection = JSON.parse(read('examples/selection-reference.json'));
const html = read('apps/flash-ui/template.html')
  .replace('/*__MODEL__*/', () => model)
  .replace('/*__DATA__*/', () => `const MODULES = ${JSON.stringify(modules)};\nconst BOARD = ${JSON.stringify(board)};\nconst SELECTION = ${JSON.stringify(selection)};`);
fs.writeFileSync(path.join(root, 'apps/flash-ui/dist/msflash.html'), html);
console.log('wrote apps/flash-ui/dist/msflash.html', html.length, 'bytes');
