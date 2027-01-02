#!/usr/bin/env bash
# Build ProjectGauntlet Android APK (arm64-v8a, SDL3 + Sega Saturn toggleable touch controls).
# Usage:
#   recomp/packaging/android/build_apk.sh
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
VERSION="$(sed -n 's/^project(ProjectGauntletRecomp VERSION \([0-9.]*\).*/\1/p' "$ROOT/recomp/CMakeLists.txt")"
VCODE="$(echo "$VERSION" | awk -F. '{printf "%d", $1*10000 + $2*100 + $3}')"
[ "$VCODE" -gt 0 ] || VCODE=1

# Locate JDK 17+
if [ -z "${JAVA_HOME:-}" ] || ! "$JAVA_HOME/bin/java" -version 2>&1 | grep -qE '"(17|21|2[0-9])\.'; then
  if [ -x /usr/libexec/java_home ]; then
    for v in 17 21 23 25; do
      cand="$(/usr/libexec/java_home -v "$v" 2>/dev/null || true)"
      if [ -n "$cand" ] && [ -x "$cand/bin/java" ]; then
        export JAVA_HOME="$cand"
        break
      fi
    done
  fi
  for j in \
    /opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home \
    /opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home \
    /opt/homebrew/opt/openjdk/libexec/openjdk.jdk/Contents/Home \
    /usr/lib/jvm/java-17-openjdk \
    /usr/lib/jvm/java-21-openjdk \
    /usr/lib/jvm/java-17-openjdk-amd64; do
    if [ -x "$j/bin/java" ]; then
      export JAVA_HOME="$j"
      break
    fi
  done
fi
if [ -n "${JAVA_HOME:-}" ]; then
  export PATH="$JAVA_HOME/bin:$PATH"
fi

# Locate Android SDK
if [ -z "${ANDROID_HOME:-}" ] && [ -z "${ANDROID_SDK_ROOT:-}" ]; then
  for s in \
    "$HOME/Library/Android/sdk" \
    "$HOME/Android/Sdk" \
    "/opt/android-sdk" \
    "/PROCESOS/ReplicantSynthAndroid/.toolchain/android-sdk"; do
    if [ -d "$s/platforms" ]; then
      export ANDROID_HOME="$s"
      export ANDROID_SDK_ROOT="$s"
      break
    fi
  done
fi
SDK_DIR="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [ -z "$SDK_DIR" ] || [ ! -d "$SDK_DIR" ]; then
  echo "ERROR: Android SDK not found. Set ANDROID_HOME." >&2
  exit 1
fi
printf 'sdk.dir=%s\n' "$SDK_DIR" > "$HERE/local.properties"

# Unpack SDL3 3.4.0 source if not already cached
SDL3_SRC="${FH_SDL3_SRC:-$ROOT/recomp/build-android/SDL3-3.4.0}"
if [ ! -f "$SDL3_SRC/CMakeLists.txt" ]; then
  echo "[1/3] Downloading SDL3 3.4.0 source..."
  mkdir -p "$(dirname "$SDL3_SRC")"
  curl -sSL https://github.com/libsdl-org/SDL/releases/download/release-3.4.0/SDL3-3.4.0.tar.gz \
    | tar -xz -C "$(dirname "$SDL3_SRC")"
fi

DISC_PATH="${FH_DISC:-$ROOT/baserom/japan/Thunder Force V (Japan).cue}"
GRADLE_ARGS=("-PfhVersionName=$VERSION" "-PfhVersionCode=$VCODE" "-PfhSdl3Src=$SDL3_SRC")
if [ -f "$DISC_PATH" ]; then
  echo "[2/3] Building Android arm64-v8a AOT APK v$VERSION (with local disc AOT)..."
  GRADLE_ARGS+=("-PfhDisc=$DISC_PATH")
else
  echo "[2/3] Building Android arm64-v8a APK v$VERSION (interpreter fallback; set FH_DISC for AOT)..."
fi

cd "$HERE"
./gradlew assembleRelease "${GRADLE_ARGS[@]}"

APK_IN="$HERE/app/build/outputs/apk/release/app-release.apk"
mkdir -p "$ROOT/dist"
APK_OUT="$ROOT/dist/ProjectGauntlet-${VERSION}-android-arm64.apk"
cp "$APK_IN" "$APK_OUT"

echo "[3/3] Built signed Android APK:"
ls -lh "$APK_OUT"
