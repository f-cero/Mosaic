// SPDX-License-Identifier: Apache-2.0
// Chip envelopes. RAM is internal SRAM usable for statics; flash is the part's size,
// not the partition budget. Reserves cover bootloader, partitions, NVS, layout A/B and
// the built-in theme, so a union image check is honest rather than optimistic.
export const CHIPS = {
  esp32: {
    id: 'esp32', name: 'ESP32', cores: 2,
    ram: 520 * 1024, psram: 0, flash: 4 * 1024 * 1024,
    reserveRam: 64 * 1024, reserveFlash: 700 * 1024,
    radios: ['wifi', 'bt'],
  },
  esp32s3: {
    id: 'esp32s3', name: 'ESP32-S3', cores: 2,
    ram: 512 * 1024, psram: 8 * 1024 * 1024, flash: 8 * 1024 * 1024,
    reserveRam: 64 * 1024, reserveFlash: 700 * 1024,
    radios: ['wifi', 'bt'],
  },
  esp32c6: {
    id: 'esp32c6', name: 'ESP32-C6', cores: 2,
    ram: 512 * 1024, psram: 0, flash: 8 * 1024 * 1024,
    reserveRam: 64 * 1024, reserveFlash: 700 * 1024,
    radios: ['wifi', 'bt', '802154'],
  },
  esp32p4: {
    id: 'esp32p4', name: 'ESP32-P4', cores: 2,
    ram: 768 * 1024, psram: 32 * 1024 * 1024, flash: 16 * 1024 * 1024,
    reserveRam: 96 * 1024, reserveFlash: 900 * 1024,
    radios: [],
  },
};

export const SERVICE_KINDS = ['core', 'display', 'audio', 'input', 'storage', 'net', 'shell'];

export function transportCapacity(link) {
  if (link.transport === 'spi') return (link.spi_hz || 10000000) / 8;
  return (link.baud || 115200) / 10; // 8N1
}
