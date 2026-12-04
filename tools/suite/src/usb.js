// SPDX-License-Identifier: Apache-2.0
// Detection. The flasher's "Detect" button enumerates USB serial ports, matches
// known ESP USB bridges/VID-PIDs, then asks each candidate for MS_CMD_INFO.
// Nothing is guessed: an unknown port is listed as unknown, never assumed.
export const VID_PID = [
  { vid: 0x303a, pid: 0x1001, name: 'Espressif USB-JTAG/serial', chips: ['esp32s3', 'esp32c6', 'esp32p4'] },
  { vid: 0x303a, pid: 0x0002, name: 'Espressif USB CDC (ROM loader)', chips: ['esp32s3', 'esp32c6', 'esp32p4'] },
  { vid: 0x10c4, pid: 0xea60, name: 'CP2102 (ESP32 dev boards)', chips: ['esp32'] },
  { vid: 0x1a86, pid: 0x7523, name: 'CH340', chips: ['esp32'] },
  { vid: 0x1a86, pid: 0x55d4, name: 'CH9102', chips: ['esp32', 'esp32s3'] },
  { vid: 0x0403, pid: 0x6001, name: 'FTDI FT232', chips: ['esp32'] },
];

export function matchPort(p) {
  const hit = VID_PID.find(v => v.vid === p.vid && v.pid === p.pid);
  return hit ? { ...hit, known: true } : { known: false, name: `${hex(p.vid)}:${hex(p.pid)}`, chips: [] };
}

const hex = n => '0x' + (n ?? 0).toString(16).padStart(4, '0');

// Given enumerated ports and optional handshake replies, build the chip list.
// reply: { build: '2026.12-draft1', layout_crc, device: 'p4', chip: 'esp32p4', blocks: [...] }
export function detectPlan(ports, replies = {}) {
  const found = ports.map(p => {
    const m = matchPort(p);
    const r = replies[p.path];
    return {
      path: p.path,
      vid: hex(p.vid), pid: hex(p.pid),
      bridge: m.name,
      chip: r?.chip || (m.chips.length === 1 ? m.chips[0] : null),
      chipGuess: !!r ? false : m.chips.length === 1,
      device: r?.device || null,
      build: r?.build || null,
      layoutCrc: r?.layout_crc ?? null,
      modules: r?.blocks || null,
      state: r ? 'mosaic' : m.known ? 'blank-or-foreign' : 'unknown',
      confidence: r ? 'handshake' : m.chips.length === 1 ? 'bridge' : 'none',
    };
  });
  const byChip = {};
  for (const f of found) if (f.chip) (byChip[f.chip] ||= []).push(f.path);
  return {
    found,
    byChip,
    ambiguous: Object.entries(byChip).filter(([, v]) => v.length > 1).map(([chip, paths]) => ({ chip, paths })),
    empty: found.length === 0,
  };
}
