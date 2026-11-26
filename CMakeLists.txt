cmake_minimum_required(VERSION 3.16)
project(ogre_native C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(OGRE_ROM "${CMAKE_SOURCE_DIR}/ogre.sfc" CACHE FILEPATH "Path to the Ogre Battle (USA) ROM used for recompilation")
set(GEN_DIR "${CMAKE_BINARY_DIR}/gen")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(NOT EXISTS "${OGRE_ROM}")
  message(FATAL_ERROR "ROM not found: ${OGRE_ROM} (pass -DOGRE_ROM=/path/to/ogre.sfc)")
endif()

# Generate the interpreter and recompile the ROM at configure time.
file(MAKE_DIRECTORY "${GEN_DIR}")
execute_process(COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/gen_interp.py" "${GEN_DIR}/interp.c"
                RESULT_VARIABLE r1)
file(GLOB COV_FILES "${CMAKE_SOURCE_DIR}/coverage/*.txt")
execute_process(COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/recomp.py" "${OGRE_ROM}" "${GEN_DIR}" ${COV_FILES}
                RESULT_VARIABLE r2)
if(r1 OR r2)
  message(FATAL_ERROR "code generation failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/tools/recomp.py" "${CMAKE_SOURCE_DIR}/tools/ops65816.py"
  "${CMAKE_SOURCE_DIR}/tools/gen_interp.py" "${OGRE_ROM}" ${COV_FILES})
file(GLOB GEN_SOURCES "${GEN_DIR}/*.c")

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL2 REQUIRED)

add_executable(ogre
  src/main.c src/osd.c src/hooks.c src/ui/ui.c src/game/text_engine.c src/game/world_map.c src/game/widget_menu.c src/game/prompts.c src/game/battle_menu.c src/game/title_screen.c src/game/save_slots.c src/game/icon_rows.c src/game/name_entry.c src/game/options_screen.c src/runtime.c src/snes.c src/dma.c src/ppu.c src/apu.c
  ${GEN_SOURCES})
target_include_directories(ogre PRIVATE src)
if(TARGET SDL2::SDL2)
  target_link_libraries(ogre PRIVATE SDL2::SDL2)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(ogre PRIVATE SDL2::SDL2main)
  endif()
else()
  target_include_directories(ogre PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(ogre PRIVATE ${SDL2_LIBRARIES})
endif()
if(NOT WIN32)
  target_link_libraries(ogre PRIVATE m)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(ogre PRIVATE -Wall -Wno-unused-variable -Wno-unused-label -Wno-misleading-indentation)
  # generated code is huge; keep optimization moderate for compile time
  set_source_files_properties(${GEN_SOURCES} PROPERTIES COMPILE_OPTIONS "-O1;-Wno-unused-but-set-variable")
endif()
if(MSVC)
  target_compile_definitions(ogre PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(ogre PRIVATE /bigobj)
endif()
if(WIN32)
  set_target_properties(ogre PROPERTIES WIN32_EXECUTABLE ON)
  if(MINGW)
    target_link_options(ogre PRIVATE -static-libgcc)
  endif()
  # ship SDL2.dll next to the executable
  if(TARGET SDL2::SDL2)
    add_custom_command(TARGET ogre POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:ogre>)
  endif()
endif()
