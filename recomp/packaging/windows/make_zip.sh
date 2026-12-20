#!/usr/bin/env bash
# Windows zip of the packaged build (no game data, interpreter only): a portable folder.
#   packaging/windows/make_zip.sh OUT_DIR [TOOLCHAIN_FILE]
# Native in MSYS2 MINGW64 (CI), or cross-compiled from Linux with MinGW-w64 and
# packaging/windows/mingw-w64.cmake. SDL3 and the C/C++ runtimes are linked statically.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
TC="${2:-}"
VERSION="$(sed -n 's/^project(FireHearthRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
B="$SRC/build-windows"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_PACKAGE=ON -DFH_FETCH_SDL=ON \
      -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON ${TC:+-DCMAKE_TOOLCHAIN_FILE="$TC"}
cmake --build "$B" --target firehearth ${FH_VERBOSE:+-v}
ls -la "$B" | grep -i '\.exe' || true
EXE="$(find "$B" -maxdepth 2 -iname 'firehearth.exe' | head -1)"
[ -n "$EXE" ] || { echo "firehearth.exe not found in $B"; ls -la "$B"; exit 1; }

# not $B/FireHearth: on MSYS2 that name also means firehearth.exe (case-insensitive, .exe implied)
D="$B/pkg/FireHearth"
rm -rf "$D"
mkdir -p "$D/disc"
cp "$EXE" "$D/FireHearth.exe"
"${STRIP:-strip}" "$D/FireHearth.exe" 2>/dev/null || x86_64-w64-mingw32-strip "$D/FireHearth.exe" 2>/dev/null || true
cp -r "$SRC/assets" "$D/"
sed 's/$/\r/' "$HERE/../README.txt" > "$D/README.txt"
printf 'Keep this file to store settings, save states and disc/ in this folder.\r\n' > "$D/portable.txt"
printf 'Put your Magic Knight Rayearth (USA) .cue/.bin here.\r\n' > "$D/disc/PUT_YOUR_DISC_HERE.txt"
rm -f "$OUT/FireHearth-$VERSION-windows-x64.zip"
(cd "$B/pkg" && if command -v zip >/dev/null; then zip -qr "$OUT/FireHearth-$VERSION-windows-x64.zip" FireHearth;
             else python3 -c "import shutil; shutil.make_archive('$OUT/FireHearth-$VERSION-windows-x64', 'zip', '.', 'FireHearth')"; fi)
echo "$OUT/FireHearth-$VERSION-windows-x64.zip"
