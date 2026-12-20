#!/usr/bin/env bash
# PortMaster port of the packaged build for aarch64 Linux handhelds (SDL2 from the firmware).
#   packaging/portmaster/make_port.sh OUT_DIR
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(ProjectGauntletRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
ARCH="$(uname -m)"
B="$SRC/build-portmaster"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_SDL2=ON -DFH_PACKAGE=ON -DFH_STATIC_CXX=ON
cmake --build "$B" --target projectgauntlet

P="$B/port"
rm -rf "$P"
mkdir -p "$P/projectgauntlet/disc" "$P/projectgauntlet/bios"
cp "$HERE/ProjectGauntlet.sh" "$P/"
chmod +x "$P/ProjectGauntlet.sh"
install -m755 "$B/projectgauntlet" "$P/projectgauntlet/projectgauntlet.$ARCH"
strip "$P/projectgauntlet/projectgauntlet.$ARCH" || true
cp -r "$SRC/assets" "$P/projectgauntlet/"
cp "$HERE/../README.txt" "$P/projectgauntlet/README.txt"
cp "$HERE/port.json" "$P/projectgauntlet/port.json"
cp "$HERE/../projectgauntlet.png" "$P/projectgauntlet/screenshot.png"
printf 'Keep this file to store settings, save states and disc/ in this folder.\n' > "$P/projectgauntlet/portable.txt"
printf 'Put your Thunder Force V (Japan, T-1811G) .cue/.bin here.\n' > "$P/projectgauntlet/disc/PUT_YOUR_DISC_HERE.txt"
printf 'Optional: your own Saturn BIOS dump (saturn_bios.bin).\n' > "$P/projectgauntlet/bios/PUT_YOUR_BIOS_HERE.txt"
rm -f "$OUT/ProjectGauntlet-$VERSION-portmaster.zip"
(cd "$P" && if command -v zip >/dev/null; then zip -qr "$OUT/ProjectGauntlet-$VERSION-portmaster.zip" ProjectGauntlet.sh projectgauntlet;
            else python3 -c "import shutil; shutil.make_archive('$OUT/ProjectGauntlet-$VERSION-portmaster', 'zip', '.')"; fi)
echo "$OUT/ProjectGauntlet-$VERSION-portmaster.zip"
