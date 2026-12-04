// SPDX-License-Identifier: Apache-2.0
import { crc32 } from './crc.js';

// What has to be written, per device, to make a physical console match a layout.
export function planFlash(layout, solved, attached = []) {
  const ops = [];
  for (const d of layout.devices) {
    const info = attached.find(a => a.id === d.id) || {};
    const want = layoutCrc(layout);
    const firmwareTarget = d.firmware_build || layout.firmware_build || 'dev';
    const dev = solved.devices.find(x => x.id === d.id);
    let action = 'ok', reason = '';
    if (info.firmware_build === undefined) { action = 'firmware+layout'; reason = 'unflashed or unknown firmware'; }
    else if (info.firmware_build !== firmwareTarget) { action = 'firmware+layout'; reason = `firmware ${info.firmware_build} -> ${firmwareTarget}`; }
    else if (info.layout_crc !== want) { action = 'layout'; reason = 'layout differs'; }
    ops.push({
      device: d.id, chip: d.chip, action, reason,
      layoutCrc: want, firmwareBuild: firmwareTarget,
      bytes: action === 'layout' ? 4096 : (dev ? dev.flash + 4096 : 0),
      seconds: action === 'layout' ? 1 : action === 'ok' ? 0 : 25,
    });
  }
  const seconds = ops.reduce((a, o) => a + o.seconds, 0);
  const writes = ops.filter(o => o.action !== 'ok').length;
  return { ops, writes, seconds, needs: solved.ok ? 'flash' : 'blocked' };
}

export function layoutCrc(layout) {
  const canon = layout.devices.map(d => ({
    id: d.id,
    chip: d.chip,
    blocks: (d.blocks || []).map(b => (typeof b === 'string' ? b : b.id)).sort(),
  })).sort((a, b) => a.id.localeCompare(b.id));
  return crc32(Buffer.from(JSON.stringify(canon), 'utf8'));
}
