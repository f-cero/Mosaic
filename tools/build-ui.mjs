// Builds a single self-contained UI file: solver + manifests + layout inlined.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const read = p => fs.readFileSync(path.join(root, p), 'utf8');
const strip = s => s.replace(/^import .*$/gm, '').replace(/^export (const|function|let|class)/gm, '$1');
const solver = strip(read('packages/core/src/chips.js')) + '\n' + strip(read('packages/core/src/crc.js')) + '\n' + strip(read('packages/core/src/solver.js')) + '\n' + strip(read('packages/core/src/plan.js'));
const blocks = fs.readdirSync(path.join(root, 'blocks')).map(f => JSON.parse(read('blocks/' + f)));
const layout = JSON.parse(read('examples/layouts/reference.json'));
const html = read('apps/flash-ui/template.html')
  .replace('/*__SOLVER__*/', solver)
  .replace('/*__BLOCKS__*/', JSON.stringify(blocks))
  .replace('/*__LAYOUT__*/', JSON.stringify(layout));
fs.writeFileSync(path.join(root, 'apps/flash-ui/dist/msflash.html'), html);
console.log('wrote apps/flash-ui/dist/msflash.html', html.length, 'bytes');
