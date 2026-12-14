cmake_minimum_required(VERSION 3.16)
project(ogre_native C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Optional: statically recompile a local ROM into the game. The result contains ROM-derived
# code and must not be distributed. The default build needs no ROM.
option(OGRE_RECOMP "Recompile a local ROM into the game (needs OGRE_ROM)" OFF)
set(OGRE_ROM "${CMAKE_SOURCE_DIR}/ogre.sfc" CACHE FILEPATH "Ogre Battle (USA) ROM, used only when OGRE_RECOMP=ON")
set(OGRE_TEST_INSTALL "" CACHE PATH "Install dir (containing data/base) for the optional game integration test")
set(GEN_DIR "${CMAKE_BINARY_DIR}/gen")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

file(MAKE_DIRECTORY "${GEN_DIR}")
execute_process(COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/gen_interp.py" "${GEN_DIR}/interp.c"
                RESULT_VARIABLE r1)
if(r1)
  message(FATAL_ERROR "interpreter generation failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/tools/ops65816.py" "${CMAKE_SOURCE_DIR}/tools/gen_interp.py")

set(RECOMP_SOURCES src/core/recomp_none.c)
if(OGRE_RECOMP)
  if(NOT EXISTS "${OGRE_ROM}")
    message(FATAL_ERROR "OGRE_RECOMP=ON needs the ROM: not found: ${OGRE_ROM} (pass -DOGRE_ROM=/path/to/ogre.sfc)")
  endif()
  file(GLOB COV_FILES "${CMAKE_SOURCE_DIR}/coverage/*.txt")
  file(GLOB OLD_RC "${GEN_DIR}/rc_*.c")
  if(OLD_RC)
    file(REMOVE ${OLD_RC})
  endif()
  execute_process(COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/recomp.py" "${OGRE_ROM}" "${GEN_DIR}" ${COV_FILES}
                  RESULT_VARIABLE r2)
  if(r2)
    message(FATAL_ERROR "recompilation failed")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/tools/recomp.py" "${OGRE_ROM}" ${COV_FILES})
  file(GLOB RECOMP_SOURCES "${GEN_DIR}/rc_*.c")   # includes rc_tables.c
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL2 REQUIRED)

# --- ogre_res: resource pack, ROM validation, INI/CRC, tables, mods. No SDL.
add_library(ogre_res STATIC
  src/res/crc32.c src/res/ini.c src/res/rom.c src/res/pack.c src/res/image.c src/res/fsutil.c src/res/png.c
  src/res/table.c src/res/textcodec.c src/res/lz.c src/res/lzblock.c src/res/gfx.c src/res/tilemap.c src/res/stagemap.c src/res/brr.c src/res/wav.c src/res/audio.c src/res/song.c src/res/music.c src/res/sfx.c src/res/events.c src/res/dialogue.c src/res/schemas.c src/res/itemext.c src/res/attackname.c src/res/classext.c src/res/sprites.c src/res/stageext.c src/res/modsave.c src/res/endrules.c src/res/credits.c src/mod/mod.c src/mod/modcheck.c)
target_include_directories(ogre_res PUBLIC src)

# --- ogre_engine: the emulated machine, the interpreter, native UI hooks.
add_library(ogre_engine STATIC
  src/core/runtime.c src/core/snes.c src/core/dma.c src/core/hooks.c src/core/itemov.c src/core/classov.c src/core/stageov.c src/core/place34.c src/core/endov.c src/core/atkov.c src/core/musicov.c
  src/video/ppu.c src/audio/apu.c
  src/ui/ui.c
  src/game/text_engine.c src/game/world_map.c src/game/scroll_map.c src/game/tarot_deck.c src/game/widget_menu.c src/game/prompts.c src/game/battle_menu.c
  src/game/title_screen.c src/game/save_slots.c src/game/icon_rows.c src/game/name_entry.c src/game/options_screen.c
  src/game/unit_picker.c src/game/music_mode.c src/game/final_screen.c
  "${GEN_DIR}/interp.c"
  ${RECOMP_SOURCES})
target_include_directories(ogre_engine PUBLIC src src/core)
if(NOT WIN32)
  target_link_libraries(ogre_engine PUBLIC m)
endif()

# --- ogre: the game.
add_executable(ogre
  src/platform/main.c src/platform/frontend.c src/platform/headless.c src/platform/savestate.c
  src/platform/paths.c src/platform/osd.c src/platform/pacing.c src/platform/hdfont.c src/platform/hdfont_data.c)
target_link_libraries(ogre PRIVATE ogre_engine ogre_res)
if(TARGET SDL2::SDL2)
  target_link_libraries(ogre PRIVATE SDL2::SDL2)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(ogre PRIVATE SDL2::SDL2main)
  endif()
else()
  target_include_directories(ogre PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(ogre PRIVATE ${SDL2_LIBRARIES})
endif()

# --- ogre-install: converts the user's ROM into the resource pack. Command line, or (no arguments,
# display present) a small SDL window where the ROM is dropped. The game never reads the ROM.
add_executable(ogre-install src/installer/main.c src/installer/install.c src/installer/gui.c)
target_link_libraries(ogre-install PRIVATE ogre_res)
if(TARGET SDL2::SDL2)
  # no SDL2main: installer main.c does not include SDL.h, so it keeps a plain console main()
  target_link_libraries(ogre-install PRIVATE SDL2::SDL2)
else()
  target_include_directories(ogre-install PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(ogre-install PRIVATE ${SDL2_LIBRARIES})
endif()
target_include_directories(ogre-install PRIVATE src)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  foreach(t ogre ogre-install ogre_res ogre_engine)
    target_compile_options(${t} PRIVATE -Wall -Wno-unused-variable -Wno-unused-label -Wno-misleading-indentation)
  endforeach()
  # generated code is huge; keep optimization moderate for compile time
  set_source_files_properties("${GEN_DIR}/interp.c" ${RECOMP_SOURCES} PROPERTIES COMPILE_OPTIONS "-O1;-Wno-unused-but-set-variable")
endif()
if(MSVC)
  foreach(t ogre ogre-install ogre_res ogre_engine)
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  endforeach()
  target_compile_options(ogre_engine PRIVATE /bigobj)
endif()
if(WIN32)
  set_target_properties(ogre PROPERTIES WIN32_EXECUTABLE ON)
  if(MINGW)
    target_link_options(ogre PRIVATE -static-libgcc)
    target_link_options(ogre-install PRIVATE -static-libgcc)
  endif()
  # ship SDL2.dll next to the executable
  if(TARGET SDL2::SDL2)
    add_custom_command(TARGET ogre POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:ogre>)
  endif()
endif()

# --- install and package (Linux tarball, Windows zip). Flat layout: ogre and ogre-install share a directory,
# which is also the install directory the game looks in (data/, user/, mods/ go beside them).
# Recompiled builds contain ROM-derived code and are never packaged.
if(OGRE_RECOMP)
  install(CODE "message(FATAL_ERROR \"OGRE_RECOMP=ON builds contain ROM-derived code and cannot be installed or packaged\")")
endif()
install(TARGETS ogre ogre-install RUNTIME DESTINATION .)
install(FILES README.md LICENSE recomplauncher.json DESTINATION .)
install(FILES third_party/fonts/DejaVu-LICENSE.txt DESTINATION .)
if(WIN32)
  if(TARGET SDL2::SDL2)
    install(FILES $<TARGET_FILE:SDL2::SDL2> DESTINATION .)
  endif()
else()
  # menu entries: install-desktop-entries.sh fills in this folder's path and copies them to ~/.local/share/applications
  install(FILES packaging/linux/ogre.desktop.in packaging/linux/ogre-install.desktop.in DESTINATION packaging)
  install(PROGRAMS packaging/linux/install-desktop-entries.sh DESTINATION .)
endif()
install(DIRECTORY docs DESTINATION . FILES_MATCHING PATTERN "*.md")
install(DIRECTORY examples DESTINATION . PATTERN "__pycache__" EXCLUDE)
if(WIN32)
  set(CPACK_GENERATOR ZIP)
  set(_ogre_os windows)
else()
  set(CPACK_GENERATOR TGZ)
  set(_ogre_os linux)
endif()
set(CPACK_PACKAGE_NAME ogre)
set(OGRE_VERSION 1.0.1)
set(CPACK_PACKAGE_VERSION ${OGRE_VERSION})
set(CPACK_PACKAGE_FILE_NAME "ogre-${CPACK_PACKAGE_VERSION}-${_ogre_os}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_SOURCE_GENERATOR "")
include(CPack)

# --- tests
enable_testing()
add_subdirectory(tests)
