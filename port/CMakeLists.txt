cmake_minimum_required(VERSION 3.16)
project(openscreamer C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# -fno-math-errno: sqrtf() and the like as the processor's own instruction
add_compile_options(-Wall -Wextra -O2 -fno-math-errno)
# Where a routine happens to begin costs or gains up to 4 % of a race: an unrelated change moved
# them, and the same instructions took more cycles.  On a boundary of their own they stay equal.
add_compile_options(-falign-functions=32)

# SDL2, not SDL3
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)

set(OS_SOURCES
  src/main.c
  src/host/clock.c
  src/host/frame.c
  src/host/log.c
  src/host/sdl/clock.c
  src/host/sdl/sound.c
  src/host/sdl/window.c
  src/host/settings.c
  src/common/picture.c
  src/common/art.c
  src/common/text.c
  src/common/needle.c
  src/common/view.c
  src/common/materials.c
  src/common/raster.c
  src/common/backdrop.c
  src/common/path.c
  src/common/track.c
  src/common/track_test.c
  src/common/viewer.c
  src/common/draw_report.c
  src/common/splines.c
  src/common/shadows.c
  src/common/rumble.c
  src/common/draw.c
  src/common/draw_frame.c
  src/launcher/launcher_settings.c
  src/launcher/launcher_pages.c
  src/screamer/s1_draw.c
  src/screamer/s1_draw_smoke.c
  src/screamer/s1_save.c
  src/screamer/s1_sim_markers.c
  src/screamer/s1_sim_player.c
  src/screamer/s1_race.c
  src/screamer/s1_race_order.c
  src/screamer/s1_race_setup.c
  src/screamer/s1_engine.c
  src/screamer/s1_test.c
  src/screamer/s1_sim_collision.c
  src/screamer/s1_sim_ai.c
  src/screamer/s1_sim_props.c
  src/screamer/s1_race_camera.c
  src/screamer/s1_race_attack.c
  src/screamer/s1_hud_cockpit.c
  src/screamer/s1_hud.c
  src/screamer/s1_replay.c
  src/screamer/s1_pause.c
  src/screamer/s1_sound.c
  src/screamer/s1_menu_scene.c
  src/screamer/s1_save_champ.c
  src/screamer/s1_menu_records.c
  src/screamer/s1_menu.c
  src/screamer/s1_menu_intro.c
  src/screamer/s1_race_loading.c
  src/screamer2/s2_world.c
  src/screamer2/s2_draw.c
  src/screamer2/s2_race.c
  src/screamer2/s2_race_order.c
  src/screamer2/s2_race_setup.c
  src/screamer2/s2_engine.c
  src/screamer2/s2_test.c
  src/screamer2/s2_hud.c
  src/screamer2/s2_hud_cockpit.c
  src/screamer2/s2_hud_attract.c
  src/screamer2/s2_pause.c
  src/screamer2/s2_menu_host.c
  src/screamer2/s2_save.c
  src/screamer2/s2_menu_plain.c
  src/common/mesh.c
  src/common/unr.c
  src/common/scene.c
  src/screamer/s1_sim_drive.c
  src/common/sound.c
  src/common/cdaudio.c
  src/common/third_party/decoders.c
  src/common/music.c
  src/common/fmchip.c
  src/common/nuked/opl3.c
  src/host/port.c
  src/engine/options.c
  src/engine/coroutine.c
  src/engine/flow.c
  src/host/sdl/controls.c
  src/host/sdl/keys.c
  src/screamer2/s2_sim.c
  src/screamerrally/sr_sim_car.c
  src/screamerrally/sr_sim_drive.c
  src/screamerrally/sr_world.c
  src/screamerrally/sr_sim_laps.c
  src/screamerrally/sr_world_path.c
  src/screamerrally/sr_sim_ai.c
  src/screamerrally/sr_sim.c
  src/screamerrally/sr_sim_collision.c
  src/screamerrally/sr_menu_scene.c
  src/screamerrally/sr_sim_sparks.c
  src/screamerrally/sr_sim_grid.c
  src/screamerrally/sr_race_battle.c
  src/screamerrally/sr_sim_frame.c src/screamerrally/sr_sound_ambient.c
  src/screamerrally/sr_sim_competition.c
  src/screamerrally/sr_sim_tables.c
  src/screamerrally/sr_menu_state.c
  src/screamerrally/sr_save_choice.c
  src/screamerrally/sr_draw_world.c
  src/screamerrally/sr_hud.c
  src/screamerrally/sr_draw_effects.c
  src/screamerrally/sr_hud_battle_result.c
  src/screamerrally/sr_hud_scores.c
  src/screamerrally/sr_hud_solo_result.c
  src/screamerrally/sr_hud_split.c
  src/screamerrally/sr_hud_timing.c
  src/screamerrally/sr_menu.c
  src/screamerrally/sr_menu_attract_draw.c
  src/screamerrally/sr_menu_banks.c
  src/screamerrally/sr_menu_league_report.c
  src/screamerrally/sr_menu_records.c
  src/screamerrally/sr_menu_scene_host.c
  src/screamerrally/sr_pause_host.c
  src/screamerrally/sr_race.c
  src/screamerrally/sr_engine.c
  src/screamerrally/sr_race_attack.c
  src/screamerrally/sr_race_host.c
  src/screamerrally/sr_race_loading.c
  src/screamerrally/sr_race_order.c
  src/screamerrally/sr_save_host.c
  src/screamerrally/sr_sound.c
)

add_executable(openscreamer ${OS_SOURCES})

# the version (../VERSION + commits since, see tools/version.sh), looked up at every build
add_custom_target(os_version
  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/os_version.h
          -P ${CMAKE_CURRENT_SOURCE_DIR}/version.cmake
  BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/os_version.h)
add_dependencies(openscreamer os_version)

# headers are named by their path from src: "screamerrally/sr_sim.h"
target_include_directories(openscreamer PRIVATE src ${SDL2_INCLUDE_DIRS} ${CMAKE_CURRENT_BINARY_DIR})
target_link_directories(openscreamer PRIVATE ${SDL2_LIBRARY_DIRS})
target_link_libraries(openscreamer PRIVATE ${SDL2_LIBRARIES} m)

# Optional native Glide service. Its C boundary owns no SDL or frontend state.
option(OS_3DFX "Build Screamer 2's native Glide GPU renderers" ${APPLE})
if(OS_3DFX AND APPLE)
  enable_language(OBJC)
  set(GLIDE_LAYOUT "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/glide_state_layout.h")
  set(GLIDE_SHADER "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/glide_shader.metal")
  set(GLIDE_RGB565 "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/glide_rgb565.inc")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GLIDE_LAYOUT} ${GLIDE_SHADER} ${GLIDE_RGB565})
  file(READ ${GLIDE_RGB565} RGB565_SOURCE)
  file(READ ${GLIDE_LAYOUT} SHADER_LAYOUT)
  file(READ ${GLIDE_SHADER} SHADER_SOURCE)
  string(REPLACE "#include \"common/glide/glide_rgb565.inc\"" "${RGB565_SOURCE}" SHADER_SOURCE "${SHADER_SOURCE}")
  set(SHADER_TEXT "${SHADER_LAYOUT}\n${SHADER_SOURCE}")
  string(REPLACE "\\" "\\\\" SHADER_TEXT "${SHADER_TEXT}")
  string(REPLACE "\"" "\\\"" SHADER_TEXT "${SHADER_TEXT}")
  string(REPLACE "\n" "\\n\"\n\"" SHADER_TEXT "${SHADER_TEXT}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/glide_shaders.h" "static const char os_glide_shader[] = \"${SHADER_TEXT}\";\n")
  # GLSL uses the same state indices as the C and Metal implementations.
  string(REGEX MATCH "enum [{][^}]+[}]" GL_ENUM "${SHADER_LAYOUT}")
  string(REGEX MATCHALL "GS_[A-Z_]+" GL_INDICES "${GL_ENUM}")
  string(REGEX MATCH "GS_FLOAT_COUNT[ ]*=[ ]*([0-9]+)" GL_FLOAT_ENUM "${SHADER_LAYOUT}")
  set(GL_PREFIX "#version 410 core\n#define GS_FLOAT_COUNT ${CMAKE_MATCH_1}\n")
  string(REGEX MATCHALL "#define GS_[A-Z0-9_]+ [0-9]+" GL_FLOAT_INDICES "${SHADER_LAYOUT}")
  foreach(GL_DEFINE IN LISTS GL_FLOAT_INDICES)
    string(APPEND GL_PREFIX "${GL_DEFINE}\n")
  endforeach()
  set(GL_INDEX 0)
  foreach(GL_NAME IN LISTS GL_INDICES)
    string(APPEND GL_PREFIX "#define ${GL_NAME} ${GL_INDEX}\n")
    math(EXPR GL_INDEX "${GL_INDEX}+1")
  endforeach()
  set(GL_HEADER "")
  foreach(GL_STAGE vertex fragment)
    if(GL_STAGE STREQUAL "vertex")
      set(GL_EXT vert)
    else()
      set(GL_EXT frag)
    endif()
    set(GL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/glide.${GL_EXT}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GL_PATH})
    file(READ ${GL_PATH} GL_SOURCE)
    string(REPLACE "#include \"common/glide/glide_rgb565.inc\"" "${RGB565_SOURCE}" GL_SOURCE "${GL_SOURCE}")
    set(GL_SOURCE "${GL_PREFIX}${GL_SOURCE}")
    string(REPLACE "\\" "\\\\" GL_SOURCE "${GL_SOURCE}")
    string(REPLACE "\"" "\\\"" GL_SOURCE "${GL_SOURCE}")
    string(REPLACE "\n" "\\n\"\n\"" GL_SOURCE "${GL_SOURCE}")
    string(APPEND GL_HEADER "static const char os_glide_gl_${GL_STAGE}[] = \"${GL_SOURCE}\";\n")
  endforeach()
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/glide_gl_shaders.h" "${GL_HEADER}")
  set(GLIDE_GPU_SOURCES src/common/glide/render_3dfx.c src/screamerrally/sr_draw_glide.c src/screamer2/s2_draw_glide.c src/common/glide/glide_gpu.c src/common/glide/glide_metal.m src/common/glide/glide_opengl.c)
  target_sources(openscreamer PRIVATE ${GLIDE_GPU_SOURCES})
  target_compile_definitions(openscreamer PRIVATE OS_NATIVE_GLIDE=1)
  target_link_libraries(openscreamer PRIVATE "-framework Foundation" "-framework Metal" "-framework OpenGL")
else()
  target_sources(openscreamer PRIVATE src/common/glide/render_3dfx_stub.c)
endif()
if(WIN32)
  # WINDOWS (MinGW-w64, tools/release_windows.sh): no console window, and
  # nothing of the compiler's own to ship beside SDL2.dll.  SDL2 must stay a
  # DLL: linked in, its statics would be among those port.c puts back
  target_link_options(openscreamer PRIVATE -mwindows -static-libgcc)
  target_compile_options(openscreamer PRIVATE ${SDL2_CFLAGS_OTHER})
endif()

# the decoders of the CD's songs as files (src/third_party: stb_vorbis, dr_mp3, dr_wav) are
# others' code, taken as it is: their warnings are not ours to mend
set_source_files_properties(src/common/third_party/decoders.c PROPERTIES COMPILE_OPTIONS "-w")
# Screamer 2's race and menu routines: the game's own, written by hand (src/screamer2/routines/s2_routines.h, docs/NOTES2.md
# S2-8), the sums done on the x87 as the game's are.  S2_REFERENCE (the developer's): instead the
# routines converted to C from the game's program (src/screamer2/routines/s2_gen.inc, made by tools/s2c.py -- NOT in
# the repository, never published), the reference the hand-written ones are checked against.
option(S2_REFERENCE "Screamer 2 from the converted routines (src/screamer2/routines/s2_gen.inc, the developer's reference)" OFF)
target_compile_definitions(openscreamer PRIVATE S2_CONVERTED)
if(S2_REFERENCE)
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/screamer2/routines/s2_gen.inc")
    message(FATAL_ERROR "S2_REFERENCE needs src/screamer2/routines/s2_gen.inc (tools/s2c.py)")
  endif()
  message(STATUS "Screamer 2: the reference -- the routines converted to C (src/screamer2/routines/s2_gen.inc)")
  target_compile_definitions(openscreamer PRIVATE S2_REFERENCE)
  target_sources(openscreamer PRIVATE src/screamer2/routines/s2_exe.c)   # (the menu's data out of the player's STARTL.EXE: the reference's alone)
endif()
# the Linux release: pow / exp / log in their first versions, for glibc 2.27 (src/host/glibc_227.h)
option(OS_GLIBC_227 "Link pow, exp and log to their oldest glibc versions (the Linux release)" OFF)
if(OS_GLIBC_227)
  target_compile_options(openscreamer PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/host/glibc_227.h)
endif()
# the game's words are read both as floats and as whole numbers (F32 / I32 of one address): the
# compiler must not assume the two never meet (it moved a read of a word before the write of it)
set(S2_OPTS "-fno-strict-aliasing")
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
  # Preserve the explicitly ordered sums; an FMA rounds only once.
  list(APPEND S2_OPTS "-ffp-contract=off")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|i[3-6]86")
  list(APPEND S2_OPTS "-mfpmath=387" "-fexcess-precision=standard")
endif()
set_source_files_properties(src/screamer2/s2_sim.c PROPERTIES COMPILE_OPTIONS "${S2_OPTS}")
# Rally's standalone simulation service also uses explicitly ordered double sums.
set_source_files_properties(src/screamerrally/sr_sim_car.c src/screamerrally/sr_sim_drive.c src/screamerrally/sr_sim_laps.c src/screamerrally/sr_world_path.c src/screamerrally/sr_sim_ai.c src/screamerrally/sr_sim.c src/screamerrally/sr_sim_competition.c src/screamerrally/sr_sim_collision.c src/screamerrally/sr_menu_scene.c src/screamerrally/sr_sim_sparks.c src/screamerrally/sr_draw_glide.c src/screamer2/s2_draw_glide.c src/screamerrally/sr_sim_grid.c src/screamerrally/sr_sim_frame.c src/screamerrally/sr_world.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-fno-fast-math")

# Standalone platform checks: no game data, SDL device or frontend is needed.
option(OS_PLATFORM_TESTS "Build Darwin platform regression checks" OFF)
if(OS_PLATFORM_TESTS AND APPLE)
  enable_testing()
  add_executable(os_macos_platform_test tests/macos_platform.c src/engine/options.c src/common/glide/render_3dfx_stub.c)
  target_include_directories(os_macos_platform_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
  target_compile_options(os_macos_platform_test PRIVATE -fcommon)
  add_dependencies(os_macos_platform_test os_version)
  add_test(NAME macos_platform COMMAND os_macos_platform_test)
  add_executable(os_render_formats_test tests/render_formats.c)
  target_include_directories(os_render_formats_test PRIVATE src)
  add_test(NAME render_formats COMMAND os_render_formats_test)
  add_executable(os_mesh_reach_test tests/mesh_reach.c src/common/mesh.c)
  target_include_directories(os_mesh_reach_test PRIVATE src)
  add_test(NAME mesh_reach COMMAND os_mesh_reach_test)
  add_executable(os_coroutine_test tests/coroutine.c src/engine/coroutine.c)
  target_include_directories(os_coroutine_test PRIVATE src)
  add_test(NAME coroutine COMMAND os_coroutine_test)
  add_executable(os_flow_test tests/flow.c src/engine/flow.c src/engine/coroutine.c)
  target_include_directories(os_flow_test PRIVATE src)
  add_test(NAME flow COMMAND os_flow_test)
  add_executable(os_player_input_test tests/player_input.c)
  target_include_directories(os_player_input_test PRIVATE src)
  target_compile_options(os_player_input_test PRIVATE -UNDEBUG)
  add_test(NAME player_input COMMAND os_player_input_test)
  add_executable(os_rally_car_test tests/rally_car.c src/screamerrally/sr_sim_car.c)
  target_include_directories(os_rally_car_test PRIVATE src)
  add_test(NAME rally_car COMMAND os_rally_car_test)
  add_executable(os_rally_drive_test tests/rally_drive.c src/screamerrally/sr_sim_car.c src/screamerrally/sr_sim_drive.c)
  target_include_directories(os_rally_drive_test PRIVATE src)
  add_test(NAME rally_drive COMMAND os_rally_drive_test)
  add_executable(os_rally_race_test tests/rally_race.c src/screamerrally/sr_sim_laps.c)
  target_include_directories(os_rally_race_test PRIVATE src)
  add_test(NAME rally_race COMMAND os_rally_race_test)
  add_executable(os_rally_path_test tests/rally_path.c src/screamerrally/sr_world_path.c)
  target_include_directories(os_rally_path_test PRIVATE src)
  add_test(NAME rally_path COMMAND os_rally_path_test)
  add_executable(os_rally_frontend_test tests/rally_frontend.c src/screamerrally/sr_menu_state.c src/screamerrally/sr_save_choice.c)
  target_include_directories(os_rally_frontend_test PRIVATE src)
  add_test(NAME rally_frontend COMMAND os_rally_frontend_test)
  add_executable(os_rally_session_test tests/rally_session.c src/screamerrally/sr_sim_car.c src/screamerrally/sr_sim_drive.c src/screamerrally/sr_world_path.c src/screamerrally/sr_sim_laps.c src/screamerrally/sr_sim_ai.c src/screamerrally/sr_sim.c src/screamerrally/sr_sim_competition.c src/screamerrally/sr_sim_collision.c src/screamerrally/sr_sim_sparks.c src/screamerrally/sr_sim_frame.c)
  target_include_directories(os_rally_session_test PRIVATE src)
  add_test(NAME rally_session COMMAND os_rally_session_test)
  add_executable(os_rally_turns_test tests/rally_turns.c)
  target_include_directories(os_rally_turns_test PRIVATE src)
  add_test(NAME rally_turns COMMAND os_rally_turns_test)
  if(OS_3DFX)
    add_executable(os_render_3dfx_test tests/render_3dfx.c ${GLIDE_GPU_SOURCES})
    target_include_directories(os_render_3dfx_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(os_render_3dfx_test PRIVATE "-framework Foundation" "-framework Metal" "-framework OpenGL")
    add_test(NAME render_3dfx COMMAND os_render_3dfx_test metal)
    add_test(NAME render_3dfx_opengl COMMAND os_render_3dfx_test opengl)
    set_tests_properties(render_3dfx render_3dfx_opengl PROPERTIES SKIP_RETURN_CODE 77)
    add_executable(os_gpu_backends_test tests/gpu_backends.c ${GLIDE_GPU_SOURCES})
    target_include_directories(os_gpu_backends_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(os_gpu_backends_test PRIVATE "-framework Foundation" "-framework Metal" "-framework OpenGL")
    add_test(NAME gpu_backends COMMAND os_gpu_backends_test)
  endif()
endif()
