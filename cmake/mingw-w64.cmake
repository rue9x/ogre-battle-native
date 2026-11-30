# Cross-compile for Windows from Linux. Two toolchains work:
#  - mingw-w64 gcc (system package): default.
#  - llvm-mingw clang (user space, tools/fetch_win_toolchain.sh): pass
#    -DOGRE_MINGW_COMPILER=clang -DOGRE_MINGW_ROOT=~/.local/opt/llvm-mingw (or set them in the environment).
# SDL2: -DSDL2_DIR=<SDL2-mingw>/x86_64-w64-mingw32/lib/cmake/SDL2
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(TOOLCHAIN_PREFIX x86_64-w64-mingw32)
foreach(v OGRE_MINGW_COMPILER OGRE_MINGW_ROOT)
  if(NOT DEFINED ${v} AND DEFINED ENV{${v}})
    set(${v} "$ENV{${v}}")
  endif()
endforeach()
if(NOT OGRE_MINGW_COMPILER)
  set(OGRE_MINGW_COMPILER gcc)
endif()
if(OGRE_MINGW_ROOT)
  # llvm-mingw layout: <root>/bin/<prefix>-clang, sysroot <root>/<prefix>
  set(_bin "${OGRE_MINGW_ROOT}/bin/")
  set(CMAKE_FIND_ROOT_PATH "${OGRE_MINGW_ROOT}/${TOOLCHAIN_PREFIX}")
else()
  set(_bin "")
  set(CMAKE_FIND_ROOT_PATH /usr/${TOOLCHAIN_PREFIX})
endif()
set(CMAKE_C_COMPILER ${_bin}${TOOLCHAIN_PREFIX}-${OGRE_MINGW_COMPILER})
set(CMAKE_RC_COMPILER ${_bin}${TOOLCHAIN_PREFIX}-windres)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
