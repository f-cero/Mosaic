/* generated — every entry is either a local function pointer or a proxy */
#include "ms_route.h"
#include "ms_proxy.h"

extern int ms_display_ppu16_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);
extern int ms_audio_midicore_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);
extern int ms_net_wifi_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);

const ms_route_t ms_routes[] = {
  { "display.out", 0, 2, ms_display_ppu16_svc },
  { "display.caps", 0, 2, ms_display_ppu16_svc },
  { "audio.sink", 0, 2, ms_audio_midicore_svc },
  { "audio.synth", 0, 2, ms_audio_midicore_svc },
  { "net.link", 0, 2, ms_net_wifi_svc },
  { "net.time", 0, 2, ms_net_wifi_svc },
};
const unsigned ms_route_count = 6;
