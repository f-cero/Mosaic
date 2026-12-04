/* generated */
#include "ms_module.h"
#include "ms_config.h"

extern int ms_display_ppu16_init(ms_ctx_t *);
extern void ms_display_ppu16_tick(ms_ctx_t *, uint32_t);
extern int ms_display_ppu16_msg(ms_ctx_t *, const ms_msg_t *);
extern int ms_audio_midicore_init(ms_ctx_t *);
extern void ms_audio_midicore_tick(ms_ctx_t *, uint32_t);
extern int ms_audio_midicore_msg(ms_ctx_t *, const ms_msg_t *);
extern int ms_net_wifi_init(ms_ctx_t *);
extern void ms_net_wifi_tick(ms_ctx_t *, uint32_t);
extern int ms_net_wifi_msg(ms_ctx_t *, const ms_msg_t *);

const ms_module_t ms_modules[] = {
  { "display.ppu16", "1.0.0", ms_display_ppu16_init, ms_display_ppu16_tick, ms_display_ppu16_msg, 7900 },
  { "audio.midicore", "1.0.0", ms_audio_midicore_init, ms_audio_midicore_tick, ms_audio_midicore_msg, 2400 },
  { "net.wifi", "1.0.0", ms_net_wifi_init, ms_net_wifi_tick, ms_net_wifi_msg, 40000 },
};
const unsigned ms_module_count = 3;
