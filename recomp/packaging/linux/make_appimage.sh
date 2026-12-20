#!/usr/bin/env bash
# Linux AppImage of the packaged build (no game data, interpreter only).
#   packaging/linux/make_appimage.sh OUT_DIR
# Configures and builds recomp/ with FH_PACKAGE=ON in build-appimage/, lays out an AppDir and
# runs appimagetool (downloaded if it is not on PATH). Build it on an old distribution
# (Ubuntu 22.04 in CI) so the AppImage runs on newer ones; SDL3 is linked statically.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(FireHearthRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
ARCH="$(uname -m)"
B="$SRC/build-appimage"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_PACKAGE=ON -DFH_FETCH_SDL=ON \
      -DFH_STATIC_CXX=ON -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON
cmake --build "$B" --target firehearth

APPDIR="$B/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/firehearth" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
install -m755 "$B/firehearth" "$APPDIR/usr/bin/firehearth"
strip "$APPDIR/usr/bin/firehearth" || true
cp -r "$SRC/assets" "$APPDIR/usr/share/firehearth/"
cp "$HERE/../README.txt" "$APPDIR/usr/share/firehearth/"
cp "$HERE/../firehearth.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/firehearth.png"
cp "$HERE/../firehearth.png" "$APPDIR/firehearth.png"
cat > "$APPDIR/firehearth.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=FireHearth
Comment=Magic Knight Rayearth (Sega Saturn) recompiled for PC; bring your own disc
Exec=firehearth
Icon=firehearth
Categories=Game;
Terminal=false
EOF
cp "$APPDIR/firehearth.desktop" "$APPDIR/usr/share/applications/"
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/firehearth" "$@"
EOF
chmod +x "$APPDIR/AppRun"

TOOL="$(command -v appimagetool || true)"
if [ -z "$TOOL" ]; then
    TOOL="$B/appimagetool-$ARCH.AppImage"
    [ -x "$TOOL" ] || { curl -fsSL -o "$TOOL" \
        "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage"; chmod +x "$TOOL"; }
fi
ARCH="$ARCH" APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" "$APPDIR" "$OUT/FireHearth-$VERSION-linux-$ARCH.AppImage"
echo "$OUT/FireHearth-$VERSION-linux-$ARCH.AppImage"
