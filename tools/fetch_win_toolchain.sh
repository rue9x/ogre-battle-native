#!/usr/bin/env bash
# Fetch a user-space Windows cross toolchain: llvm-mingw (clang) and the SDL2 mingw dev package.
# No sudo, no system packages. Idempotent: skips what is already extracted.
# Env: OGRE_OPT (default ~/.local/opt)
set -euo pipefail
OPT="${OGRE_OPT:-$HOME/.local/opt}"
LLVM_TAG=20261117
LLVM_FILE="llvm-mingw-${LLVM_TAG}-ucrt-ubuntu-22.04-x86_64.tar.xz"
LLVM_SHA=e7a15a49a2ea95e9f3d8a9d0cfabe5052a4b10fb4777cc54de5a8c27b64bb701
SDL_VER=2.32.10
SDL_FILE="SDL2-devel-${SDL_VER}-mingw.tar.gz"
SDL_SHA=83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2

mkdir -p "$OPT"
tmp="$(mktemp -d "$OPT/.fetch.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT

fetch() { # url file sha dest marker
  local url=$1 file=$2 sha=$3 dest=$4 marker=$5
  if [ -e "$dest/$marker" ]; then echo "ok: $dest"; return; fi
  echo "fetch $file"
  curl -fsSL -o "$tmp/$file" "$url"
  echo "$sha  $tmp/$file" | sha256sum -c --quiet - || { echo "checksum mismatch: $file" >&2; exit 1; }
  rm -rf "$dest.new"; mkdir -p "$dest.new"
  tar -xf "$tmp/$file" -C "$dest.new" --strip-components=1
  rm -rf "$dest"; mv "$dest.new" "$dest"
  echo "installed: $dest"
}

fetch "https://github.com/mstorsjo/llvm-mingw/releases/download/${LLVM_TAG}/${LLVM_FILE}" "$LLVM_FILE" "$LLVM_SHA" "$OPT/llvm-mingw" bin/x86_64-w64-mingw32-clang
fetch "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VER}/${SDL_FILE}" "$SDL_FILE" "$SDL_SHA" "$OPT/SDL2-mingw" x86_64-w64-mingw32/lib/cmake/SDL2/sdl2-config.cmake
