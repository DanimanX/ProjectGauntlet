#!/usr/bin/env bash
# PortMaster port of the packaged build for aarch64 Linux handhelds (SDL2 from the firmware).
#   packaging/portmaster/make_port.sh OUT_DIR
# Run it on aarch64 inside an old distribution so the binary loads on old firmwares
# (Debian bullseye, glibc 2.31, in CI). Needs cmake >= 3.20, ninja, g++ >= 10, libsdl2-dev.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(FireHearthRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
ARCH="$(uname -m)"
B="$SRC/build-portmaster"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_SDL2=ON -DFH_PACKAGE=ON -DFH_STATIC_CXX=ON
cmake --build "$B" --target firehearth

P="$B/port"
rm -rf "$P"
mkdir -p "$P/firehearth/disc" "$P/firehearth/bios"
cp "$HERE/FireHearth.sh" "$P/"
chmod +x "$P/FireHearth.sh"
install -m755 "$B/firehearth" "$P/firehearth/firehearth.$ARCH"
strip "$P/firehearth/firehearth.$ARCH" || true
cp -r "$SRC/assets" "$P/firehearth/"
cp "$HERE/../README.txt" "$P/firehearth/README.txt"
cp "$HERE/port.json" "$P/firehearth/port.json"
cp "$HERE/../firehearth.png" "$P/firehearth/screenshot.png"
printf 'Keep this file to store settings, save states and disc/ in this folder.\n' > "$P/firehearth/portable.txt"
printf 'Put your Magic Knight Rayearth (USA) .cue/.bin here.\n' > "$P/firehearth/disc/PUT_YOUR_DISC_HERE.txt"
printf 'Optional: your own Saturn BIOS dump (saturn_bios.bin).\n' > "$P/firehearth/bios/PUT_YOUR_BIOS_HERE.txt"
rm -f "$OUT/FireHearth-$VERSION-portmaster.zip"
(cd "$P" && if command -v zip >/dev/null; then zip -qr "$OUT/FireHearth-$VERSION-portmaster.zip" FireHearth.sh firehearth;
            else python3 -c "import shutil; shutil.make_archive('$OUT/FireHearth-$VERSION-portmaster', 'zip', '.')"; fi)
echo "$OUT/FireHearth-$VERSION-portmaster.zip"
