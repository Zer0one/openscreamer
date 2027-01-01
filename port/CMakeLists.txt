cmake_minimum_required(VERSION 3.16)

# THE LIBRETRO CORE'S OLDEST macOS is 11, the first for Apple's ARM64 processors: without a word
# here the core would ask for the system it was built on.  Said before project(), which reads it.
# The program with a window links the SDL2 that is installed, built for its own system: no word for it.
if(CMAKE_HOST_APPLE AND OS_LIBRETRO AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "the oldest macOS the Libretro core runs on" FORCE)
endif()

project(openscreamer C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# -fno-math-errno: sqrtf() and the like as the processor's own instruction
add_compile_options(-Wall -Wextra -O2 -fno-math-errno)
# THE SAME NUMBERS ON EVERY SYSTEM (src/common/maths.h, docs/ENGINE_ARCHITECTURE.md 3.3): a product
# and a sum stay two operations -- joined they round once, and only some processors join them -- and
# a plain char is signed, as on the x86 (gcc for ARM takes it the other way)
add_compile_options(-ffp-contract=off -fsigned-char)
# Where a routine happens to begin costs or gains up to 4 % of a race: an unrelated change moved
# them, and the same instructions took more cycles.  On a boundary of their own they stay equal.
add_compile_options(-falign-functions=32)

# TWO HOSTS (docs/ENGINE_ARCHITECTURE.md 3.3).  The program with a window is SDL's (src/host/sdl).
# -DOS_LIBRETRO=ON builds the Libretro core instead (src/host/libretro): the same engines as one
# shared library, openscreamer_libretro, which needs no SDL.
option(OS_LIBRETRO "Build the Libretro core instead of the program with a window" OFF)
if(NOT OS_LIBRETRO)
  # SDL2, not SDL3
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED sdl2)
endif()

set(OS_SOURCES
  src/host/sdl/main.c
  src/host/clock.c
  src/host/frame.c
  src/host/log.c
  src/host/message.c
  src/host/sdl/clock.c
  src/host/sdl/sound.c
  src/host/sdl/thread.c
  src/host/sdl/window.c
  src/host/sdl/file_window.c
  src/host/session.c
  src/host/settings.c
  src/host/music_disc.c
  src/common/picture.c
  src/common/art.c
  src/common/text.c
  src/common/detail.c
  src/common/own_texts.c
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
  src/launcher/launcher_engine.c
  src/launcher/launcher_settings.c
  src/launcher/launcher_pages.c
  src/launcher/launcher_controls.c
  src/screamer/s1_draw.c
  src/screamer/s1_draw_smoke.c
  src/screamer/s1_draw_world.c
  src/screamer/s1_save.c
  src/screamer/s1_sim_markers.c
  src/screamer/s1_sim_player.c
  src/screamer/s1_race.c
  src/screamer/s1_race_order.c
  src/screamer/s1_race_setup.c
  src/screamer/s1_engine.c
  src/screamer/s1_content.c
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
  src/screamer/s1_link.c
  src/screamer/s1_race_link.c
  src/screamer2/s2_world.c
  src/screamer2/s2_draw.c
  src/screamer2/s2_race.c
  src/screamer2/s2_race_order.c
  src/screamer2/s2_link.c
  src/screamer2/s2_race_setup.c
  src/screamer2/s2_engine.c
  src/screamer2/s2_content.c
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
  src/common/between.c
  src/screamer/s1_sim_drive.c
  src/common/sound.c
  src/common/cdaudio.c
  src/common/third_party/decoders.c
  src/common/music.c
  src/common/fmchip.c
  src/common/emu8000.c
  src/common/music_awe32.c
  src/common/gf1.c
  src/common/gravis_patches.c
  src/common/music_gravis.c
  src/common/third_party/blast/blast.c
  src/common/nuked/opl3.c
  src/host/port.c
  src/host/content_look.c
  src/host/source.c
  src/host/source_chd.c
  src/host/source_archive.c
  src/host/gravis_files.c
  src/engine/options.c
  src/engine/flow.c
  src/engine/releases.c
  src/engine/state.c
  src/host/control_choice.c
  src/host/controls.c
  src/host/sdl/controls.c
  src/host/sdl/keys.c
  src/host/sdl/link.c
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
  src/screamerrally/sr_content.c
  src/screamerrally/sr_race_attack.c
  src/screamerrally/sr_race_host.c
  src/screamerrally/sr_race_loading.c
  src/screamerrally/sr_race_order.c
  src/screamerrally/sr_save_host.c
  src/screamerrally/sr_link.c
  src/screamerrally/sr_sound.c
)

if(OS_LIBRETRO)
  # the core: everything but the SDL host, with the Libretro host in its place; only the API
  # leaves the library (libretro.h marks it)
  list(FILTER OS_SOURCES EXCLUDE REGEX "^src/host/sdl/")
  add_library(openscreamer MODULE ${OS_SOURCES}
    src/host/libretro/libretro.c src/host/libretro/window.c src/host/libretro/clock.c
    src/host/libretro/sound.c src/host/libretro/controls.c src/host/libretro/thread.c
    src/host/libretro/content.c src/host/libretro/options.c src/host/libretro/link.c
    src/host/libretro/disc.c)
  set_target_properties(openscreamer PROPERTIES OUTPUT_NAME openscreamer_libretro PREFIX "" C_VISIBILITY_PRESET hidden)
  if(APPLE)
    set_target_properties(openscreamer PROPERTIES SUFFIX ".dylib")
  endif()
  find_package(Threads REQUIRED)
  target_link_libraries(openscreamer PRIVATE Threads::Threads)
  # the core's info file is written beside it with the version, at every build (os_version below)
  set(OS_INFO -DINFO_IN=${CMAKE_CURRENT_SOURCE_DIR}/src/host/libretro/openscreamer_libretro.info.in
              -DINFO_OUT=${CMAKE_CURRENT_BINARY_DIR}/openscreamer_libretro.info)
  # `ctest` here: the save states' proof on the player's own games (tools/state_check.py --short):
  # states made across a round of Screamer and across a race and the menu of Screamer 2 and of
  # Screamer Rally, each loaded in another process, which must go on as the run that made it; a
  # variable that is state and in no module's list is named.  Skipped where the games are not
  # found ($OPENSCREAMER_GAMES, build/games).
  enable_testing()
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME states COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/state_check.py --short --skip
             --core $<TARGET_FILE:openscreamer> --work ${CMAKE_CURRENT_BINARY_DIR}/state_check)
    set_tests_properties(states PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1200)
  endif()
else()
  add_executable(openscreamer ${OS_SOURCES})
endif()

# the version (../VERSION + commits since, see tools/version.sh), looked up at every build
add_custom_target(os_version
  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/os_version.h ${OS_INFO}
          -P ${CMAKE_CURRENT_SOURCE_DIR}/version.cmake
  BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/os_version.h)
add_dependencies(openscreamer os_version)

# A DISC KEPT AS A CHD (src/host/source_chd.c): libchdr with the three unpackers it brings
# (LZMA, zstd, and miniz, which also reads and writes the zips of the packing tool), as they are in
# src/common/third_party/libchdr; their licences are in ../THIRD-PARTY-NOTICES.md.  miniz with its
# archives, their writing too (tools/pack), and files; no assembly (one build for every processor).
set(MINIZ_ARCHIVE_APIS ON CACHE BOOL "" FORCE)
set(MINIZ_DEFLATE_APIS ON CACHE BOOL "" FORCE)
set(MINIZ_STDIO        ON CACHE BOOL "" FORCE)
set(WITH_LZMA_ASM      OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS  OFF CACHE BOOL "" FORCE)
add_subdirectory(src/common/third_party/libchdr EXCLUDE_FROM_ALL)
foreach(part chdr-static miniz chdr-lzma zstd)
  set_property(TARGET ${part} PROPERTY POSITION_INDEPENDENT_CODE ON)
  set_property(TARGET ${part} PROPERTY C_VISIBILITY_PRESET hidden)      # (in the core only the Libretro API leaves the library)
  target_compile_options(${part} PRIVATE -w)      # (not this project's code: its warnings are not read here)
endforeach()
# (zstd marks its calls to be seen from outside a library whatever the build says: not here)
target_compile_definitions(zstd PRIVATE ZSTDLIB_VISIBLE= ZSTDERRORLIB_VISIBLE= ZSTDLIB_STATIC_API=)
set(OS_DISC_LIBS chdr-static miniz)
set(OS_DISC_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/src/common/third_party/libchdr/include
                     ${CMAKE_CURRENT_SOURCE_DIR}/src/common/third_party/libchdr/deps/miniz-3.1.1)
set(OS_DISC_SOURCES src/host/source.c src/host/source_chd.c src/host/source_archive.c)
set(OS_DISC_ZIP_SOURCES src/host/source_zip.c)      # a disc in a zip: for the tool that packs archives alone, not in the program
target_include_directories(openscreamer PRIVATE ${OS_DISC_INCLUDES})
target_link_libraries(openscreamer PRIVATE ${OS_DISC_LIBS})
if(APPLE AND NOT OS_LIBRETRO)
  # macOS's window for picking a file: the launcher's OPEN DISC IMAGE line (src/host/sdl/file_window.c)
  enable_language(OBJC)
  target_sources(openscreamer PRIVATE src/host/sdl/file_window_macos.m)
  target_link_libraries(openscreamer PRIVATE "-framework AppKit" "-framework UniformTypeIdentifiers")
endif()
if(OS_LIBRETRO)
  # libchdr marks its own calls to be seen from outside whatever the build says, and its header
  # stays as it came: the linker is told what leaves the core
  if(APPLE)
    target_link_options(openscreamer PRIVATE "LINKER:-exported_symbol,_retro_*")
  elseif(NOT WIN32)
    target_link_options(openscreamer PRIVATE "LINKER:--exclude-libs,ALL")
  endif()
endif()

# THE TOOL THAT PACKS DISCS INTO ARCHIVES (src/host/pack/pack.c): the program's own readers and
# its table of releases, the reader of zipped discs that only it has, and the FLAC writer.  No
# window, no engine, nothing of SDL; built beside the program, and beside the core.
set(OS_PACK_SOURCES src/host/pack/pack.c src/common/flac_write.c src/engine/releases.c src/host/content_look.c
    src/screamer/s1_content.c src/screamer2/s2_content.c src/screamerrally/sr_content.c ${OS_DISC_SOURCES} ${OS_DISC_ZIP_SOURCES})
add_executable(openscreamer-pack ${OS_PACK_SOURCES})
target_include_directories(openscreamer-pack PRIVATE src ${OS_DISC_INCLUDES})
target_link_libraries(openscreamer-pack PRIVATE ${OS_DISC_LIBS})
target_compile_options(openscreamer-pack PRIVATE -Wall -Wextra)

# headers are named by their path from src: "screamerrally/sr_sim.h"
target_include_directories(openscreamer PRIVATE src ${SDL2_INCLUDE_DIRS} ${CMAKE_CURRENT_BINARY_DIR})
target_link_directories(openscreamer PRIVATE ${SDL2_LIBRARY_DIRS})
target_link_libraries(openscreamer PRIVATE ${SDL2_LIBRARIES} m)
# what the code prints goes to the host (src/host/message.h); the checks below print by themselves
target_compile_definitions(openscreamer PRIVATE OS_HOST_MESSAGES)

# Optional native Glide service, the program's and the Libretro core's alike. Its C boundary owns no
# SDL or frontend state, and its graphics context is its own.
option(OS_3DFX "Build Screamer 2's native Glide GPU renderers" ${APPLE})
if(OS_3DFX AND APPLE)
  # Metal is the program's alone: the core is for other systems too, and draws in the frontend's OpenGL or Vulkan.
  if(NOT OS_LIBRETRO)
    enable_language(OBJC)
  endif()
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
  # the same two shaders for Vulkan are words in the repository (tools/glide_spirv.py): made from these?
  set(GLIDE_KEY "")
  foreach(GLIDE_PART glide_state_layout.h glide_rgb565.inc glide.vert glide.frag)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/${GLIDE_PART}" GLIDE_TEXT)
    string(APPEND GLIDE_KEY "${GLIDE_TEXT}")
  endforeach()
  string(SHA256 GLIDE_KEY "${GLIDE_KEY}")
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/common/glide/glide_vk_shaders.h" GLIDE_TEXT LIMIT 300)
  if(NOT GLIDE_TEXT MATCHES "${GLIDE_KEY}")
    message(FATAL_ERROR "glide_vk_shaders.h was not made from the shaders as they are: run tools/glide_spirv.py")
  endif()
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
  set(GLIDE_GPU_SOURCES src/common/glide/render_3dfx.c src/common/glide/glide_material.c src/screamerrally/sr_draw_glide.c src/screamer2/s2_draw_glide.c src/common/glide/glide_gpu.c src/common/glide/glide_soft.c src/common/glide/glide_opengl.c src/common/glide/glide_gl_load.c)
  set(GLIDE_GPU_LIBRARIES "")
  if(OS_LIBRETRO)
    list(APPEND GLIDE_GPU_SOURCES src/host/libretro/gl.c)     # the frontend's context, and its functions
    # Vulkan, the core's alone (glide_vk_host.h says why): Khronos' headers are all it needs, no library
    find_path(VULKAN_HEADERS vulkan/vulkan_core.h)
    if(VULKAN_HEADERS)
      list(APPEND GLIDE_GPU_SOURCES src/host/libretro/vk.c src/common/glide/glide_vulkan.c src/common/glide/glide_vk_load.c)
      target_include_directories(openscreamer PRIVATE ${VULKAN_HEADERS})
      set_source_files_properties(src/host/libretro/vk.c PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/host/libretro")   # (the frontend's header asks for <libretro.h>)
      add_compile_definitions(OS_GPU_VULKAN=1)
    else()
      message(STATUS "3Dfx: no Vulkan headers (vulkan/vulkan_core.h): the core is without its Vulkan back end")
    endif()
  else()
    list(APPEND GLIDE_GPU_SOURCES src/common/glide/glide_gl_private.c src/common/glide/glide_metal.m)
    set(GLIDE_GPU_LIBRARIES "-framework Foundation" "-framework Metal" "-framework OpenGL")
    add_compile_definitions(OS_GPU_METAL=1)
  endif()
  target_sources(openscreamer PRIVATE ${GLIDE_GPU_SOURCES} src/common/glide/logo.c)
  target_compile_definitions(openscreamer PRIVATE OS_NATIVE_GLIDE=1)
  target_link_libraries(openscreamer PRIVATE ${GLIDE_GPU_LIBRARIES})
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
# S2-8), the sums at 53 bits as the game's are.  S2_REFERENCE (the developer's): instead the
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
# the game's words are read both as floats and as whole numbers (F32 / I32 of one address): the
# compiler must not assume the two never meet (it moved a read of a word before the write of it)
set_source_files_properties(src/screamer2/s2_sim.c PROPERTIES COMPILE_OPTIONS "-fno-strict-aliasing")

# Standalone platform checks: no game data, SDL device or frontend is needed.
option(OS_PLATFORM_TESTS "Build the platform regression checks (all but `maths`: macOS alone)" OFF)
if(OS_PLATFORM_TESTS)
  enable_testing()
  add_executable(os_maths_test tests/maths.c)
  target_include_directories(os_maths_test PRIVATE src)
  target_link_libraries(os_maths_test PRIVATE m)
  add_test(NAME maths COMMAND os_maths_test)
endif()
if(OS_PLATFORM_TESTS AND APPLE)
  add_executable(os_macos_platform_test tests/macos_platform.c src/engine/options.c src/engine/releases.c src/host/content_look.c ${OS_DISC_SOURCES} src/common/glide/render_3dfx_stub.c)
  target_include_directories(os_macos_platform_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR} ${OS_DISC_INCLUDES})
  target_link_libraries(os_macos_platform_test PRIVATE ${OS_DISC_LIBS})
  target_compile_options(os_macos_platform_test PRIVATE -fcommon)
  add_dependencies(os_macos_platform_test os_version)
  add_test(NAME macos_platform COMMAND os_macos_platform_test)
  add_executable(os_render_formats_test tests/render_formats.c)
  target_include_directories(os_render_formats_test PRIVATE src)
  add_test(NAME render_formats COMMAND os_render_formats_test)
  add_executable(os_mesh_reach_test tests/mesh_reach.c src/common/mesh.c)
  target_include_directories(os_mesh_reach_test PRIVATE src)
  add_test(NAME mesh_reach COMMAND os_mesh_reach_test)
  add_executable(os_between_test tests/between.c src/common/between.c)
  target_include_directories(os_between_test PRIVATE src)
  add_test(NAME between COMMAND os_between_test)
  add_executable(os_state_test tests/state.c src/engine/state.c)
  target_include_directories(os_state_test PRIVATE src)
  add_test(NAME state COMMAND os_state_test)
  add_executable(os_source_test tests/source.c ${OS_DISC_SOURCES} ${OS_DISC_ZIP_SOURCES})
  target_include_directories(os_source_test PRIVATE src ${OS_DISC_INCLUDES})
  target_link_libraries(os_source_test PRIVATE ${OS_DISC_LIBS})
  add_test(NAME source COMMAND os_source_test)
  add_executable(os_pack_test tests/pack.c src/host/pack/pack.c src/common/flac_write.c src/host/content_look.c
      src/screamer/s1_content.c src/screamer2/s2_content.c src/screamerrally/sr_content.c ${OS_DISC_SOURCES} ${OS_DISC_ZIP_SOURCES})
  target_include_directories(os_pack_test PRIVATE src ${OS_DISC_INCLUDES})
  target_link_libraries(os_pack_test PRIVATE ${OS_DISC_LIBS})
  target_compile_definitions(os_pack_test PRIVATE OS_PACK_NO_MAIN)
  add_test(NAME pack COMMAND os_pack_test)
  add_executable(os_releases_test tests/releases.c src/engine/releases.c)
  target_include_directories(os_releases_test PRIVATE src)
  add_test(NAME releases COMMAND os_releases_test)
  add_executable(os_flow_test tests/flow.c src/engine/flow.c src/engine/state.c)
  target_include_directories(os_flow_test PRIVATE src)
  add_test(NAME flow COMMAND os_flow_test)
  add_executable(os_player_input_test tests/player_input.c)
  target_include_directories(os_player_input_test PRIVATE src)
  target_compile_options(os_player_input_test PRIVATE -UNDEBUG)
  add_test(NAME player_input COMMAND os_player_input_test)
  add_executable(os_control_choice_test tests/control_choice.c src/host/control_choice.c)
  target_include_directories(os_control_choice_test PRIVATE src)
  target_compile_options(os_control_choice_test PRIVATE -UNDEBUG)
  add_test(NAME control_choice COMMAND os_control_choice_test)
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
    add_executable(os_render_3dfx_test tests/render_3dfx.c tests/no_threads.c ${GLIDE_GPU_SOURCES})
    target_include_directories(os_render_3dfx_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(os_render_3dfx_test PRIVATE ${GLIDE_GPU_LIBRARIES})
    add_test(NAME render_3dfx COMMAND os_render_3dfx_test metal)
    add_test(NAME render_3dfx_opengl COMMAND os_render_3dfx_test opengl)
    add_test(NAME render_3dfx_cpu COMMAND os_render_3dfx_test cpu)
    set_tests_properties(render_3dfx render_3dfx_opengl PROPERTIES SKIP_RETURN_CODE 77)
    add_executable(os_gpu_backends_test tests/gpu_backends.c tests/no_threads.c ${GLIDE_GPU_SOURCES})
    target_include_directories(os_gpu_backends_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(os_gpu_backends_test PRIVATE ${GLIDE_GPU_LIBRARIES})
    add_test(NAME gpu_backends COMMAND os_gpu_backends_test)
    find_path(VULKAN_HEADERS vulkan/vulkan_core.h)
    if(VULKAN_HEADERS)      # the core's Vulkan drawing, on this computer's Vulkan if it has one (tests/vk_device.h)
      add_executable(os_gpu_backends_vulkan_test tests/gpu_backends.c tests/no_threads.c src/common/glide/glide_vulkan.c src/common/glide/glide_vk_load.c ${GLIDE_GPU_SOURCES})
      target_include_directories(os_gpu_backends_vulkan_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR} ${VULKAN_HEADERS})
      target_compile_definitions(os_gpu_backends_vulkan_test PRIVATE OS_GPU_VULKAN=1)
      target_link_libraries(os_gpu_backends_vulkan_test PRIVATE ${GLIDE_GPU_LIBRARIES})
      add_test(NAME gpu_backends_vulkan COMMAND os_gpu_backends_vulkan_test)
      set_tests_properties(gpu_backends_vulkan PROPERTIES SKIP_RETURN_CODE 77)
    endif()
  endif()
endif()
