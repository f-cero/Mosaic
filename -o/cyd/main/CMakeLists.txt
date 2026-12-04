idf_component_register(
  SRCS "main.c"
       "generated/ms_modules.c"
       "generated/ms_routes.c"
       "generated/ms_proxy.c"
  INCLUDE_DIRS "generated"
  REQUIRES kernel display_ppu16 audio_midicore net_wifi
)
# module sources are compiled by their own components, listed in the project CMakeLists
set(MS_MODULE_DIRS
    ../modules/display.ppu16
    ../modules/audio.midicore
    ../modules/net.wifi
)
