cmake_minimum_required(VERSION 3.16)
project(mosaic C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

add_library(mosaic_core STATIC
    core/src/ms_util.c core/src/ms_render.c core/src/ms_audio.c
    core/src/ms_input.c core/src/ms_cart.c core/src/ms_vm.c
    core/src/ms_game.c core/src/ms_core.c core/src/ms_build.c core/src/ms_plat.c
    core/src/ms_game.c core/src/ms_core.c core/src/ms_build.c core/src/ms_aim.c core/src/ms_radial.c core/src/ms_text.c core/src/ms_font.c core/src/ms_font8x8.c core/src/ms_prefs.c core/src/ms_gyro.c core/src/ms_tilt.c core/src/ms_motion.c core/src/ms_enc.c core/src/ms_net.c core/src/ms_host.c
    core/src/ms_link.c core/src/ms_device.c core/src/ms_save.c core/src/ms_rng.c core/src/ms_occ.c core/src/ms_pal.c core/src/ms_mat.c
    core/src/ms_video.c
    core/src/ms_cam.c
    core/src/ms_cull.c
    core/src/ms_r3d.c
    core/src/ms_view.c
    core/src/ms_avatar.c
    codec/mvid_util.c codec/mvid_encode.c codec/mvid_decode.c)
target_include_directories(mosaic_core PUBLIC core/include third_party codec)
if(NOT MSVC)
  target_compile_options(mosaic_core PRIVATE -Wall -Wextra)
endif()
if(NOT WIN32)
  target_link_libraries(mosaic_core PUBLIC m)
endif()
if(NOT MSVC)
  target_compile_options(mosaic_core PRIVATE -Wno-unused-parameter)
endif()

add_executable(mosaic tools/main.c tools/host_main.c tools/net_udp.c tools/save_main.c tools/budget_main.c
               tools/room_main.c)
target_link_libraries(mosaic PRIVATE mosaic_core)
if(WIN32)
  target_link_libraries(mosaic PRIVATE ws2_32)   # net_udp: Winsock
endif()

# 3D gate (LD-001 / PLAT-006): the software renderer harness. Standalone — it
# links math only, so it can be built and run on a host without the console.
add_executable(bench3d tools/bench3d.c)
target_link_libraries(bench3d PRIVATE m)

# Platformer acceptance test (UB-001 / UB-003): drives ms_plat_update on a
# fixed room and checks the physics numbers.
add_executable(track_test tools/track_test.c)
target_link_libraries(track_test PRIVATE mosaic_core)
add_executable(pal_test tools/pal_test.c)
target_link_libraries(pal_test PRIVATE mosaic_core)
add_executable(mat_test tools/mat_test.c)
target_link_libraries(mat_test PRIVATE mosaic_core)
add_executable(occlude_test tools/occlude_test.c)
target_link_libraries(occlude_test PRIVATE mosaic_core)
add_executable(occ_test tools/occ_test.c)
target_link_libraries(occ_test PRIVATE mosaic_core)
add_executable(rng_test tools/rng_test.c)
target_link_libraries(rng_test PRIVATE mosaic_core)
add_executable(save_test tools/save_test.c)
target_link_libraries(save_test PRIVATE mosaic_core)
add_executable(host_test tools/host_test.c)
target_link_libraries(host_test PRIVATE mosaic_core)
add_executable(enc_test tools/enc_test.c)
target_link_libraries(enc_test PRIVATE mosaic_core)
add_executable(net_test tools/net_test.c)
target_link_libraries(net_test PRIVATE mosaic_core)
add_executable(aim_test tools/aim_test.c)
target_link_libraries(aim_test mosaic_core)
add_executable(radial_test tools/radial_test.c)
target_link_libraries(radial_test mosaic_core)
add_executable(text_test tools/text_test.c)
target_link_libraries(text_test mosaic_core)
add_executable(text_demo tools/text_demo.c)
target_link_libraries(text_demo PRIVATE mosaic_core)
add_executable(aim_demo tools/aim_demo.c)
target_link_libraries(aim_demo PRIVATE mosaic_core m)
add_executable(radial_demo tools/radial_demo.c)
target_link_libraries(radial_demo PRIVATE mosaic_core m)
add_executable(parallax_test tools/parallax_test.c)
target_link_libraries(parallax_test PRIVATE mosaic_core)
add_executable(parallax_demo tools/parallax_demo.c)
target_link_libraries(parallax_demo PRIVATE mosaic_core m)
add_executable(fs_gate_test tools/fs_gate_test.c)
target_link_libraries(fs_gate_test PRIVATE mosaic_core)
add_executable(fs_gate_demo tools/fs_gate_demo.c)
target_link_libraries(fs_gate_demo PRIVATE mosaic_core m)
add_executable(shoot_gate_test tools/shoot_gate_test.c)
target_link_libraries(shoot_gate_test PRIVATE mosaic_core)
add_executable(shoot_gate_demo tools/shoot_gate_demo.c)
target_link_libraries(shoot_gate_demo PRIVATE mosaic_core m)
add_executable(avatar_test tools/avatar_test.c)
target_link_libraries(avatar_test PRIVATE mosaic_core)
add_executable(avatar_gate_demo tools/avatar_gate_demo.c)
target_link_libraries(avatar_gate_demo PRIVATE mosaic_core m)
add_executable(gyro_test tools/gyro_test.c)
target_link_libraries(gyro_test PRIVATE mosaic_core)
add_executable(motion_test tools/motion_test.c)
target_link_libraries(motion_test PRIVATE mosaic_core)
add_executable(prefs_test tools/prefs_test.c)
target_link_libraries(prefs_test PRIVATE mosaic_core)
add_executable(music_test tools/music_test.c)
target_link_libraries(music_test PRIVATE mosaic_core)
add_executable(cam_test tools/cam_test.c)
target_link_libraries(cam_test PRIVATE mosaic_core m)
add_executable(cull_test tools/cull_test.c)
target_link_libraries(cull_test PRIVATE mosaic_core)
add_executable(r3d_shot tools/r3d_shot.c)
target_link_libraries(r3d_shot PRIVATE mosaic_core)
add_executable(r3d_fly tools/r3d_fly.c)
target_link_libraries(r3d_fly PRIVATE mosaic_core m)
add_executable(fs_race tools/fs_race.c)
target_link_libraries(fs_race PRIVATE mosaic_core m)

add_executable(fs_gp tools/fs_gp.c)
target_link_libraries(fs_gp PRIVATE mosaic_core m)
add_executable(plat_test tools/plat_test.c)
target_link_libraries(plat_test PRIVATE mosaic_core)

# Native Windows cart emulator. It uses the real Mosaic core/PPU/synth and
# Windows GDI + waveOut only; no SDL or third-party runtime is required.
if(WIN32)
  add_executable(mosaic-play WIN32 tools/mosaic_play_win32/main.c)
  target_link_libraries(mosaic-play PRIVATE mosaic_core comdlg32 gdi32 user32 winmm)
endif()

# MVID codec + `mosaic video` verbs (encode/compose/info/frames/web).
# web_mvid_js.h is generated from web/mvid.js at configure time.
set(GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_DIR}")
add_custom_command(
  OUTPUT "${GENERATED_DIR}/web_mvid_js.h"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_SOURCE_DIR}/web/mvid.js
          -DOUT=${GENERATED_DIR}/web_mvid_js.h
          -P ${CMAKE_SOURCE_DIR}/cmake/embed_web.cmake
  DEPENDS ${CMAKE_SOURCE_DIR}/web/mvid.js)
add_custom_target(embed_web_js DEPENDS "${GENERATED_DIR}/web_mvid_js.h")

# MVID codec + `mosaic video` verbs (encode/compose/info/frames/web), linked
# into the main CLI (web_mvid_js.h + embed_web_js target are defined above).
# The codec itself now lives in mosaic_core (ms_video playback + validators).
target_include_directories(mosaic PRIVATE ${GENERATED_DIR})
add_dependencies(mosaic embed_web_js)
target_sources(mosaic PRIVATE
    tools/video_main.c tools/video_web.c tools/audio_ingest.c)

# Flash tool: enumerate USB serial ports, write .mrom images, verify by MD5.
set(FLASH_CORE_SRCS
    tools/flash/ms_esp.c tools/flash/ms_flashjob.c
    tools/flash/ms_mrom.c tools/flash/ms_port.c tools/flash/ms_proto.c
    tools/flash/ms_serial.c tools/flash/ms_build.c
    tools/flash/ms_boards.c)
if(NOT WIN32)
  # The simulated chip (a pty answering the loader protocol) is POSIX-only;
  # the Windows path (Win32 comm API, SetupAPI enumeration) is compiled here
  # but can only be exercised against real hardware or in the web UI.
  list(APPEND FLASH_CORE_SRCS tools/flash/ms_sim.c)
endif()
add_library(flash_core STATIC ${FLASH_CORE_SRCS})
target_include_directories(flash_core PUBLIC tools/flash)
if(WIN32)
  target_link_libraries(flash_core PUBLIC setupapi)
endif()
target_compile_options(flash_core PRIVATE -Wall -Wextra)

add_executable(mosaic-flash tools/flash/main.c)
target_link_libraries(mosaic-flash PRIVATE flash_core)
target_compile_options(mosaic-flash PRIVATE -Wall -Wextra)

add_executable(mosaic_flash_test core/tests/test_flash.c)
add_executable(mosaic_build_test core/tests/test_build.c)
target_link_libraries(mosaic_build_test PRIVATE flash_core)
target_compile_options(mosaic_build_test PRIVATE -Wall -Wextra)
target_link_libraries(mosaic_flash_test PRIVATE flash_core)
target_compile_options(mosaic_flash_test PRIVATE -Wall -Wextra)

enable_testing()
if(WIN32)
  add_test(NAME mosaic_play_cart COMMAND mosaic-play --selftest
           "${CMAKE_SOURCE_DIR}/games/star-bunny-32/demo/star-bunny-32.mcart")
endif()
add_executable(mosaic_tests core/tests/test_all.c)
target_link_libraries(mosaic_tests PRIVATE mosaic_core)
add_test(NAME mosaic_build COMMAND mosaic_build_test)
add_test(NAME mosaic_tests COMMAND mosaic_tests)

# Format-conformance suite (SPR2/SPR1, cart16 v2, cross-mount)
add_executable(mosaic_conformance core/tests/test_conformance.c)
target_link_libraries(mosaic_conformance PRIVATE mosaic_core)
add_test(NAME mosaic_conformance COMMAND mosaic_conformance)
# Python tests: python3 is conventional on POSIX; Windows usually ships only
# `python`. Resolve once and skip loudly when neither exists.
find_program(MOSAIC_PYTHON3 NAMES python3 python)
if(NOT MOSAIC_PYTHON3)
  message(WARNING "no python3/python on PATH: cond_compile and docs_commands tests will be skipped")
else()
  set_tests_properties(mosaic_build PROPERTIES ENVIRONMENT "MOSAIC_TEST_PYTHON=${MOSAIC_PYTHON3}")
endif()
add_test(NAME mosaic_cond_compile COMMAND ${MOSAIC_PYTHON3} ${CMAKE_SOURCE_DIR}/tests/cond_compile.py)
add_test(NAME mosaic_docs_commands COMMAND ${MOSAIC_PYTHON3} ${CMAKE_SOURCE_DIR}/tests/docs_commands.py)
add_test(NAME mosaic_room_cli COMMAND ${MOSAIC_PYTHON3} ${CMAKE_SOURCE_DIR}/tests/room_cli.py)
add_test(NAME mosaic_playsfx_node COMMAND ${MOSAIC_PYTHON3} ${CMAKE_SOURCE_DIR}/tests/playsfx_node.py)

# MVID codec test (lossless round-trip, pan mode, cart packaging, atlas saturation).
add_executable(mosaic_video_test core/tests/test_video.c)
target_link_libraries(mosaic_video_test PRIVATE mosaic_core)
target_compile_options(mosaic_video_test PRIVATE -Wall -Wextra)
add_test(NAME mosaic_video_test COMMAND mosaic_video_test)
# Platformer acceptance test: six verbs + four cell kinds (UB-001 / UB-003).
add_test(NAME mosaic_plat COMMAND plat_test)
add_test(NAME mosaic_aim COMMAND aim_test)
add_test(NAME mosaic_radial COMMAND radial_test)
add_test(NAME mosaic_text COMMAND text_test)
add_test(NAME mosaic_font_import COMMAND ${MOSAIC_PYTHON3} ${CMAKE_SOURCE_DIR}/tools/font_import.py --selftest)
add_test(NAME mosaic_gyro COMMAND gyro_test)
add_test(NAME mosaic_motion COMMAND motion_test)
add_test(NAME mosaic_prefs COMMAND prefs_test)
add_test(NAME mosaic_cam COMMAND cam_test)
add_test(NAME mosaic_cull COMMAND cull_test)
add_test(NAME mosaic_music COMMAND music_test ${CMAKE_SOURCE_DIR}/games/star-bunny-32/demo/star-bunny-32.mcart)
add_test(NAME mosaic_enc COMMAND enc_test)
add_test(NAME mosaic_net COMMAND net_test)
add_test(NAME mosaic_host COMMAND host_test)
add_test(NAME mosaic_save COMMAND save_test)
add_test(NAME mosaic_rng COMMAND rng_test)
add_test(NAME mosaic_occ COMMAND occ_test)
add_test(NAME mosaic_pal COMMAND pal_test)
add_test(NAME mosaic_mat COMMAND mat_test)
add_test(NAME mosaic_occlude COMMAND occlude_test)
add_test(NAME mosaic_track COMMAND track_test)
add_test(NAME mosaic_parallax COMMAND parallax_test)
add_test(NAME mosaic_fs_gate COMMAND fs_gate_test)
add_test(NAME mosaic_shoot_gate COMMAND shoot_gate_test)
add_test(NAME mosaic_avatar COMMAND avatar_test)

# Studio (SDL2 GUI) — see studio/README.md
# SDL2 can come from a config package (Linux/SDL2_DIR) or from an explicit
# tree (-DSDL2_ROOT=/mingw64 on MSYS2/Windows), which avoids depending on a
# CMake config package that mingw packaging does not always ship.
set(MOSAIC_HAVE_SDL2 FALSE)
if(SDL2_ROOT)
  set(SDL2_INCLUDE_DIRS "${SDL2_ROOT}/include/SDL2")
  set(SDL2_LIBRARIES "-L${SDL2_ROOT}/lib;-lmingw32;-lSDL2main;-lSDL2")
  set(MOSAIC_HAVE_SDL2 TRUE)
  message(STATUS "Studio: SDL2 from SDL2_ROOT=${SDL2_ROOT}")
else()
  find_package(SDL2 QUIET)
  if(SDL2_FOUND)
    set(MOSAIC_HAVE_SDL2 TRUE)
    message(STATUS "Studio: SDL2 from package config")
  endif()
endif()

if(MOSAIC_HAVE_SDL2)
  add_executable(mosaic-studio studio/main.c)
  target_include_directories(mosaic-studio PRIVATE ${SDL2_INCLUDE_DIRS} studio third_party/font)
  target_link_libraries(mosaic-studio PRIVATE mosaic_core ${SDL2_LIBRARIES})
else()
  message(STATUS "SDL2 not found — building CLI only (install libsdl2-dev / pass -DSDL2_ROOT=)")
endif()
