#!/usr/bin/env bash
# Build the Windows release zip from Linux with the user-space toolchain, then check it.
# usage: tools/build_win_package.sh [--check-only]   output: build-win/ogre-<version>-windows-x86_64.zip
# Fetches llvm-mingw and SDL2 into ~/.local/opt on first use (tools/fetch_win_toolchain.sh).
# With --check-only (CTest): exit 77 (skip) when the toolchain is absent instead of fetching it.
set -eu
here="$(cd "$(dirname "$0")/.." && pwd)"
opt="${OGRE_OPT:-$HOME/.local/opt}"
bd="$here/build-win"
if [ ! -e "$opt/llvm-mingw/bin/x86_64-w64-mingw32-clang" ] || [ ! -e "$opt/SDL2-mingw/x86_64-w64-mingw32/lib/cmake/SDL2/sdl2-config.cmake" ]; then
  if [ "${1:-}" = "--check-only" ]; then echo "SKIP: no Windows toolchain in $opt"; exit 77; fi
  "$here/tools/fetch_win_toolchain.sh"
fi
mkdir -p "$bd"; log="$bd/build.log"
gen=(); command -v ninja >/dev/null && gen=(-G Ninja)
cmake -S "$here" -B "$bd" "${gen[@]}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$here/cmake/mingw-w64.cmake" \
  -DOGRE_MINGW_COMPILER=clang -DOGRE_MINGW_ROOT="$opt/llvm-mingw" \
  -DSDL2_DIR="$opt/SDL2-mingw/x86_64-w64-mingw32/lib/cmake/SDL2" -DOGRE_RECOMP=OFF > "$log" 2>&1 || { tail -20 "$log"; exit 1; }
cmake --build "$bd" --target ogre ogre-install -j >> "$log" 2>&1 || { tail -20 "$log"; exit 1; }
rm -f "$bd"/ogre-*-windows-*.zip
(cd "$bd" && cmake --build . --target package >> "$log" 2>&1) || { tail -20 "$log"; exit 1; }
zip="$(ls "$bd"/ogre-*-windows-*.zip)"
python3 "$here/tools/check_package.py" "$zip"
echo "$zip"
