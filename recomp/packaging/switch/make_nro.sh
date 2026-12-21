#!/usr/bin/env bash
# Nintendo Switch (.nro) package of ProjectGauntlet using devkitA64 + Turbo Switch Vulkan
# (https://github.com/kkozhelin/turbo-switch-vulkan, Mesa 26.2.3 NVK static libvulkan.a).
#
# Run inside the devkitpro/devkita64 container (or any host with $DEVKITPRO/cmake/Switch.cmake):
#   recomp/packaging/switch/make_nro.sh [OUT_DIR]
#
# Optional env vars:
#   TURBO_VK_VERSION   Turbo Switch Vulkan release tag (default: v2.0)
#   TURBO_VK_DIR       Pre-extracted turbo-switch-vulkan dir (skips download)
#   VULKAN_HEADERS_DIR Pre-extracted Vulkan-Headers include/ dir (skips download)
#   FH_DISC            Optional path to Thunder Force V (Japan) .cue for local AOT builds
#   JOBS               Parallel ninja jobs (default: nproc, capped at 2 when FH_DISC is set)
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
OUT="$(mkdir -p "${1:-dist}" && cd "${1:-dist}" && pwd)"
VERSION="$(sed -n 's/^project(ProjectGauntletRecomp VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")"

DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
TOOLCHAIN="$DEVKITPRO/cmake/Switch.cmake"
if [ ! -f "$TOOLCHAIN" ]; then
  echo "ERROR: $TOOLCHAIN not found. Run inside devkitpro/devkita64 or install devkitA64." >&2
  exit 1
fi

B="$SRC/build-switch"
DEPS="$B/deps"
mkdir -p "$DEPS"

# 1. Fetch Turbo Switch Vulkan (kkozhelin/turbo-switch-vulkan)
TURBO_VK_VERSION="${TURBO_VK_VERSION:-v2.0}"
TURBO_VK_DIR="${TURBO_VK_DIR:-$DEPS/turbo-switch-vulkan-${TURBO_VK_VERSION}}"
if [ ! -f "$TURBO_VK_DIR/lib/libvulkan.a" ] || [ ! -f "$TURBO_VK_DIR/stubs/switch_elf_stubs.c" ]; then
  echo "[1/4] Downloading Turbo Switch Vulkan ${TURBO_VK_VERSION}..."
  mkdir -p "$TURBO_VK_DIR"
  ZIP="$DEPS/turbo-switch-vulkan-${TURBO_VK_VERSION}-standard.zip"
  curl -fSL "https://github.com/kkozhelin/turbo-switch-vulkan/releases/download/${TURBO_VK_VERSION}/turbo-switch-vulkan-${TURBO_VK_VERSION}-standard.zip" -o "$ZIP"
  if command -v unzip >/dev/null 2>&1; then
    unzip -qo "$ZIP" -d "$TURBO_VK_DIR"
  else
    python3 -c "import zipfile; zipfile.ZipFile('$ZIP').extractall('$TURBO_VK_DIR')"
  fi
fi

# 2. Fetch Khronos Vulkan-Headers (for <vulkan/vulkan.h> + <vulkan/vulkan_vi.h>)
VULKAN_HEADERS_VER="${VULKAN_HEADERS_VER:-v1.4.304}"
VULKAN_HEADERS_DIR="${VULKAN_HEADERS_DIR:-$DEPS/Vulkan-Headers-${VULKAN_HEADERS_VER#v}/include}"
if [ ! -f "$VULKAN_HEADERS_DIR/vulkan/vulkan.h" ]; then
  echo "[2/4] Downloading Khronos Vulkan-Headers ${VULKAN_HEADERS_VER}..."
  TGZ="$DEPS/vulkan-headers-${VULKAN_HEADERS_VER}.tar.gz"
  curl -fSL "https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/${VULKAN_HEADERS_VER}.tar.gz" -o "$TGZ"
  tar -xzf "$TGZ" -C "$DEPS"
fi

# 3. Configure & build Switch ELF with devkitA64 + Turbo Switch Vulkan
echo "[3/4] Building ProjectGauntlet for Nintendo Switch (devkitA64 + Turbo Switch Vulkan)..."
EXTRA_CMAKE=()
if [ -n "${FH_DISC:-}" ]; then
  EXTRA_CMAKE+=("-DFH_DISC=$FH_DISC")
  JOBS="${JOBS:-2}"
else
  JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
fi

cmake -S "$SRC" -B "$B" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DCMAKE_BUILD_TYPE=Release \
  -DFH_SDL2=ON \
  -DFH_PACKAGE=ON \
  -DFH_SWITCH_VULKAN=ON \
  -DFH_TURBO_VULKAN_DIR="$TURBO_VK_DIR" \
  -DFH_VULKAN_HEADERS_DIR="$VULKAN_HEADERS_DIR" \
  -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG" \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG" \
  "${EXTRA_CMAKE[@]}"

cmake --build "$B" --target projectgauntlet -j"$JOBS"

ELF="$B/projectgauntlet.elf"
[ -f "$ELF" ] || ELF="$B/projectgauntlet"
if [ ! -f "$ELF" ]; then
  echo "ERROR: built Switch ELF not found in $B" >&2
  exit 1
fi

echo "Verifying Turbo Switch Vulkan symbols in ELF:"
"$DEVKITPRO/devkitA64/bin/aarch64-none-elf-nm" "$ELF" \
  | grep -E "vkCreateViSurfaceNN|p2_nvk_fast_|nvk_switch_draw" | head -n 10 || true

# 4. Package NACP + Icon + NRO + ZIP
echo "[4/4] Creating ProjectGauntlet.nro and Switch release zip..."
NACP="$B/ProjectGauntlet.nacp"
"$DEVKITPRO/tools/bin/nacptool" --create "ProjectGauntlet" "DanimanX" "$VERSION" "$NACP"

ICON="$DEVKITPRO/libnx/default_icon.jpg"
if [ -f "$HERE/../projectgauntlet.png" ] && command -v python3 >/dev/null 2>&1; then
  if python3 -c "from PIL import Image; im=Image.open('$HERE/../projectgauntlet.png').convert('RGB').resize((256,256)); im.save('$B/icon.jpg','JPEG',quality=92)" 2>/dev/null; then
    ICON="$B/icon.jpg"
  fi
fi

STRIPPED="$B/projectgauntlet.stripped.elf"
cp "$ELF" "$STRIPPED"
"$DEVKITPRO/devkitA64/bin/aarch64-none-elf-strip" --strip-all "$STRIPPED"

P="$B/pkg"
rm -rf "$P"
mkdir -p "$P/switch/ProjectGauntlet/disc" "$P/switch/ProjectGauntlet/bios" "$P/switch/ProjectGauntlet/states"
"$DEVKITPRO/tools/bin/elf2nro" "$STRIPPED" "$P/switch/ProjectGauntlet/ProjectGauntlet.nro" \
  --nacp="$NACP" \
  --icon="$ICON"

cp -r "$SRC/assets" "$P/switch/ProjectGauntlet/"
cp "$HERE/README.txt" "$P/switch/ProjectGauntlet/README.txt"
cp "$TURBO_VK_DIR/THIRD_PARTY_NOTICES.md" "$P/switch/ProjectGauntlet/TURBO_VULKAN_NOTICES.md" 2>/dev/null || true
printf 'Put your Thunder Force V (Japan, T-1811G) .cue/.bin here.\n' > "$P/switch/ProjectGauntlet/disc/PUT_YOUR_DISC_HERE.txt"
printf 'Optional: your own Saturn BIOS dump (saturn_bios.bin).\n' > "$P/switch/ProjectGauntlet/bios/PUT_YOUR_BIOS_HERE.txt"

ZIP_OUT="$OUT/ProjectGauntlet-$VERSION-switch.zip"
rm -f "$ZIP_OUT"
(cd "$P" && if command -v zip >/dev/null 2>&1; then zip -qr "$ZIP_OUT" switch;
            else python3 -c "import shutil; shutil.make_archive('$OUT/ProjectGauntlet-$VERSION-switch', 'zip', '.', 'switch')"; fi)

ls -lh "$P/switch/ProjectGauntlet/ProjectGauntlet.nro" "$ZIP_OUT"
echo "$ZIP_OUT"
