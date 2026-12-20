#!/usr/bin/env bash
# FireHearth — fetch a local SH-2 cross toolchain (no root needed).
#
# Downloads the Debian sh-elf packages and unpacks them under tools/sh-elf/,
# then creates the bare-name aliases GCC looks for (this GCC build resolves
# the assembler as plain "as", not "sh-elf-as").
#
# This is a MODERN compiler (GCC 13). It is NOT the 1995 Cygnus 2.7-96Q3 or
# Hitachi SHC the game was built with, so it cannot produce byte-identical
# output. It is used to compile the decompiled C for the real target and to
# compare instruction sequences, which catches semantic mistakes. See
# docs/TOOLCHAIN.md.
#
# The packages are taken from the Debian archive and unpacked, never
# installed. apt/dpkg are used when present; on hosts without them (Arch,
# Fedora, ...) the .deb files are fetched with curl and unpacked with
# ar + tar, so the same pinned bytes are used everywhere.
#
# Usage: tools/sh-elf/setup.sh [--check]
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
POOL="https://deb.debian.org/debian/pool/main"

# Pinned exactly, so the baseline measured in docs/TOOLCHAIN.md stays
# reproducible: GCC 13.3.0 is the version those numbers were produced with.
PKGS=(
  "g/gcc-sh-elf/gcc-sh-elf_13.3.0-16+8.2+b3_amd64.deb"
  "b/binutils-sh-elf/binutils-sh-elf_2.44+3+b1_amd64.deb"
  "g/gcc-sh-elf/libnewlib-sh-elf-dev_4.4.0.20231231+8.2_all.deb"
)
SHA256=(
  "cf70128e29e32ccdccb2f4a12b0910b1d1ddd0c4ea762bbdf937999f821581c1"
  "ef52eaa9aee700c9d7be17bc08f86999793d998d419880b88a564f7d7b4e651f"
  "4603e6867fe199583efeb05a22fc56706175f4edbd1ae28de2e6f883b2aa4da1"
)

if [[ "${1:-}" == "--check" ]]; then
  if [[ -x "$HERE/bin/sh-elf-gcc" ]]; then
    echo "toolchain present: $("$HERE/bin/sh-elf-gcc" --version | head -1)"
    exit 0
  fi
  echo "toolchain missing: run tools/sh-elf/setup.sh"
  exit 1
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/deb" "$tmp/root"

echo "== obtaining SH-2 cross packages =="
if command -v apt-get >/dev/null 2>&1 && command -v dpkg-deb >/dev/null 2>&1; then
  # Debian/Ubuntu: let apt resolve the same three packages.
  ( cd "$tmp/deb" && apt-get download gcc-sh-elf binutils-sh-elf \
      libnewlib-sh-elf-dev ) || true
fi
# Fetch whatever apt did not provide (everything, on a non-Debian host).
for i in "${!PKGS[@]}"; do
  name="$(basename "${PKGS[$i]}")"
  [[ -s "$tmp/deb/$name" ]] && continue
  echo "  fetching $name"
  curl -sSL --max-time 600 -o "$tmp/deb/$name" "$POOL/${PKGS[$i]}"
  got="$(sha256sum "$tmp/deb/$name" | cut -d' ' -f1)"
  if [[ "$got" != "${SHA256[$i]}" ]]; then
    echo "error: checksum mismatch for $name" >&2
    echo "  expected ${SHA256[$i]}" >&2
    echo "  got      $got" >&2
    exit 1
  fi
done

echo "== unpacking into $HERE =="
for deb in "$tmp/deb"/*.deb; do
  if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb -x "$deb" "$tmp/root"
  elif ar p "$deb" data.tar.xz >"$tmp/data.tar.xz" 2>/dev/null; then
    tar -xJf "$tmp/data.tar.xz" -C "$tmp/root"
  else
    ar p "$deb" data.tar.gz | tar -xz -C "$tmp/root"
  fi
done

rm -rf "$HERE/bin" "$HERE/libexec" "$HERE/lib-gcc" "$HERE/sysroot"
mkdir -p "$HERE"
cp -a "$tmp/root/usr/bin" "$HERE/bin"
cp -a "$tmp/root/usr/libexec" "$HERE/libexec"
cp -a "$tmp/root/usr/lib/gcc" "$HERE/lib-gcc"
[[ -d "$tmp/root/usr/sh-elf" ]] && cp -a "$tmp/root/usr/sh-elf" "$HERE/sysroot"

# This GCC looks for "as"/"ld" unprefixed when relocated out of /usr.
for t in as ld objcopy objdump nm ranlib ar strip readelf addr2line cpp gcc; do
  [[ -e "$HERE/bin/sh-elf-$t" && ! -e "$HERE/bin/$t" ]] && ln -s "sh-elf-$t" "$HERE/bin/$t"
done

echo
"$HERE/bin/sh-elf-gcc" --version | head -1
echo "assembler: $("$HERE/bin/sh-elf-as" --version | head -1)"
echo
echo "use it with:"
echo "  make verify SH_CC=$HERE/bin/sh-elf-gcc"
