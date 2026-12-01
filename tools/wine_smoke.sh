#!/usr/bin/env bash
# Wine smoke test of the Windows cross build: ogre-install.exe installs from the ROM into a scratch
# dir, then ogre.exe boots the installed pack headless (the ROM is not passed to it).
# usage: tools/wine_smoke.sh [build-win-dir | package.zip] [rom]    exit 77 = skipped (CTest SKIP_RETURN_CODE)
# With a release zip the unzipped package is what gets installed and run.
set -u
here="$(cd "$(dirname "$0")/.." && pwd)"
bd="${1:-$here/build-win}"
rom="${2:-${OGRE_ROM:-$here/ogre.sfc}}"
skip() { echo "SKIP: $1"; exit 77; }
command -v wine >/dev/null || skip "wine not installed"
[ -f "$rom" ] || skip "no ROM at $rom"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
zip=""
if [ "${bd##*.}" = zip ]; then
  [ -f "$bd" ] || skip "no zip $bd"
  zip="$bd"; bd="$work/unzipped"; mkdir -p "$bd"
  python3 -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$zip" "$bd"
  [ -f "$bd/ogre.exe" ] || bd="$(dirname "$(find "$bd" -name ogre.exe | head -1)")"
fi
[ -f "$bd/ogre.exe" ] && [ -f "$bd/ogre-install.exe" ] && [ -f "$bd/SDL2.dll" ] || skip "no Windows build in $bd"
export WINEPREFIX="$work/prefix" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
inst="$work/ogre"
mkdir -p "$inst"
cp "$bd/ogre.exe" "$bd/ogre-install.exe" "$bd/SDL2.dll" "$inst/"
# the ROM is copied with a name the installer does not need to know; it is read only by the installer
cp "$rom" "$work/rom.sfc"

echo "== ogre-install.exe"
timeout 600 wine "$inst/ogre-install.exe" --no-gui "$work/rom.sfc" --dest "$inst" > "$work/install.log" 2>&1
rc=$?
echo "exit $rc"; tail -3 "$work/install.log"
[ $rc -eq 0 ] || { echo "FAIL: install"; exit 1; }
[ -d "$inst/data/base" ] || { echo "FAIL: no data/base"; exit 1; }

rm -f "$work/rom.sfc"   # game must not need the ROM
echo "== ogre.exe --headless"
(cd "$inst" && timeout 300 wine ./ogre.exe --headless 600 --shot "599:$work/shot.ppm" > "$work/run.log" 2>&1)
rc=$?
echo "exit $rc"; tail -3 "$work/run.log"
[ $rc -eq 0 ] || { echo "FAIL: run"; exit 1; }
[ -s "$work/shot.ppm" ] || [ -n "$(ls "$work"/shot* 2>/dev/null)" ] || { echo "FAIL: no screenshot"; exit 1; }
echo "PASS"
