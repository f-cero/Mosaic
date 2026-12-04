// SPDX-License-Identifier: Apache-2.0
import { crc32 } from './crc.js';

// A generated ROM is identified by board id + device + the exact module set.
export function romId(res, d) {
  const canon = JSON.stringify({
    board: res.board.id, device: d.id, chip: d.chip,
    modules: d.mods.map(m => `${m.id}@${m.version}`).sort(),
  });
  return crc32(Buffer.from(canon, 'utf8'));
}

// Diff a built plan against what a device reports. A ROM is either the one we
// built or it is not; there is no partial state to repair.
export function planFlash(res, attached = []) {
  const ops = res.devices.map(d => {
    const rom = romId(res, d);
    const a = attached.find(x => x.id === d.id || x.device === d.id);
    if (!a) return { device: d.id, action: 'build+flash', rom, reason: 'no device attached', seconds: 45 };
    if (a.rom_crc !== rom) return { device: d.id, action: 'flash', rom, reason: `device has ${(a.rom_crc ?? 0).toString(16)}`, seconds: 30 };
    return { device: d.id, action: 'ok', rom, reason: 'matches', seconds: 0 };
  });
  return { ops, writes: ops.filter(o => o.action !== 'ok').length, seconds: ops.reduce((a, o) => a + o.seconds, 0) };
}
