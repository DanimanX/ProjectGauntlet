#!/usr/bin/env bash
# Linux AppImage of the packaged build (no game data, interpreter only).
#   packaging/linux/make_appimage.sh OUT_DIR
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(ProjectGauntletRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
ARCH="$(uname -m)"
B="$SRC/build-appimage"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_PACKAGE=ON -DFH_FETCH_SDL=ON \
      -DFH_STATIC_CXX=ON -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON
cmake --build "$B" --target projectgauntlet

APPDIR="$B/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/projectgauntlet" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
install -m755 "$B/projectgauntlet" "$APPDIR/usr/bin/projectgauntlet"
strip "$APPDIR/usr/bin/projectgauntlet" || true
cp -r "$SRC/assets" "$APPDIR/usr/share/projectgauntlet/"
cp "$HERE/../README.txt" "$APPDIR/usr/share/projectgauntlet/"
cp "$HERE/../projectgauntlet.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/projectgauntlet.png"
cp "$HERE/../projectgauntlet.png" "$APPDIR/projectgauntlet.png"
cat > "$APPDIR/projectgauntlet.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=ProjectGauntlet
Comment=Thunder Force V (Sega Saturn) recompiled for PC; bring your own disc
Exec=projectgauntlet
Icon=projectgauntlet
Categories=Game;
Terminal=false
EOF
cp "$APPDIR/projectgauntlet.desktop" "$APPDIR/usr/share/applications/"
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/projectgauntlet" "$@"
EOF
chmod +x "$APPDIR/AppRun"

TOOL="$(command -v appimagetool || true)"
if [ -z "$TOOL" ]; then
    TOOL="$B/appimagetool-$ARCH.AppImage"
    [ -x "$TOOL" ] || { curl -fsSL -o "$TOOL" \
        "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage"; chmod +x "$TOOL"; }
fi
ARCH="$ARCH" APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" "$APPDIR" "$OUT/ProjectGauntlet-$VERSION-linux-$ARCH.AppImage"
echo "$OUT/ProjectGauntlet-$VERSION-linux-$ARCH.AppImage"
