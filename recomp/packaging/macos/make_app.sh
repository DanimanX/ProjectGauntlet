#!/usr/bin/env bash
# macOS app bundle of the packaged build (no game data, interpreter only), zipped.
#   packaging/macos/make_app.sh OUT_DIR
# Universal (arm64 + x86_64) with SDL3 linked statically. SDL_GPU on macOS takes Metal
# shaders and FireHearth's GPU renderer is SPIR-V, so the software picture is used there.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(FireHearthRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"
B="$SRC/build-macos"

cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_PACKAGE=ON -DFH_FETCH_SDL=ON \
      -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build "$B" --target firehearth

APP="$B/FireHearth.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
install -m755 "$B/firehearth" "$APP/Contents/MacOS/firehearth"
cp -r "$SRC/assets" "$APP/Contents/Resources/"
cp "$HERE/../README.txt" "$APP/Contents/Resources/"

ICONSET="$B/firehearth.iconset"
rm -rf "$ICONSET"; mkdir -p "$ICONSET"
for s in 16 32 128 256; do
    sips -z $s $s "$HERE/../firehearth.png" --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
    d=$((s * 2)); [ $d -le 256 ] && sips -z $d $d "$HERE/../firehearth.png" --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/firehearth.icns"

cat > "$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>FireHearth</string>
  <key>CFBundleDisplayName</key><string>FireHearth</string>
  <key>CFBundleIdentifier</key><string>org.danimanx.firehearth</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleExecutable</key><string>firehearth</string>
  <key>CFBundleIconFile</key><string>firehearth</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>LSApplicationCategoryType</key><string>public.app-category.games</string>
</dict>
</plist>
EOF
codesign --force --deep -s - "$APP"     # ad-hoc: arm64 Macs refuse unsigned code
(cd "$B" && cp "$HERE/../README.txt" README.txt && \
 ditto -c -k --keepParent FireHearth.app "$OUT/FireHearth-$VERSION-macos-universal.zip" && \
 zip -j "$OUT/FireHearth-$VERSION-macos-universal.zip" README.txt >/dev/null)
echo "$OUT/FireHearth-$VERSION-macos-universal.zip"
