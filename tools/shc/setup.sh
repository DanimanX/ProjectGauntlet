#!/usr/bin/env bash
# FireHearth — fetch Hitachi SHC (the Saturn-era C compiler) and check the
# runtime that will execute it.
#
#   tools/shc/setup.sh            # download + verify + report
#   tools/shc/setup.sh --check    # report only
#
# SHC ships as 32-bit Windows PE executables (shc.exe, shcgen.exe, shcasm.exe,
# asmsh.exe). They are NOT ELF and cannot be run directly on Linux.
#
# On x86_64 the story is simple: wine runs the PE, and this host does not
# even need the old i386 loader -- modern wine (>= 8.x) executes 32-bit PE
# through WoW64 with only the x86_64 package installed:
#     Arch:   sudo pacman -S wine
#     Debian: sudo dpkg --add-architecture i386 && sudo apt update
#             sudo apt install wine32:i386
#     tools/shc/setup.sh
#     tools/shc/cc.py --help
#
# The check below is a probe, not a path lookup: older versions of this script
# looked for /usr/lib/i386-linux-gnu/wine and reported "wine32 MISSING" on
# hosts where 32-bit PE execution worked perfectly well (measured on wine
# 11.23 / Arch, 2026-12-08).
#
# On aarch64 the PE must be emulated. qemu-user cannot do it (wine's loader
# re-executes itself and reads /proc/self/exe), and wine's WoW64 path fails
# because wine refuses i386 code on a non-x86 kernel. box64 + a 64-bit wine
# is the remaining route and is still being investigated; see
# docs/TOOLCHAIN.md for the exact errors measured here.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
DEST="$HERE/bin"
PREFIX="${SHC_PREFIX:-$ROOT/tools/.wine}"
VERSION="${SHC_VERSION:-shc-v5.0r32}"
URL="https://github.com/decompme/compilers/releases/download/compilers/$VERSION.tar.gz"
# sha256 of the upstream release asset, measured 2026-12-08
SHA256="21f26227e48a2c9325f0aaf954e569b29db8db1dd1174aff32623017d713fdf5"

# Can this host execute a 32-bit Windows PE? Run one and look at the answer.
wine32_probe() {
    local out
    out="$(WINEPREFIX="$PREFIX" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" \
           timeout 180 wine cmd /c 'echo wine32-ok' 2>/dev/null </dev/null)" || return 1
    [[ "$out" == *wine32-ok* ]]
}

report() {
    echo "host arch    : $(uname -m)"
    if [[ -f "$DEST/shc.exe" ]]; then
        echo "shc.exe      : $DEST/shc.exe ($(stat -c%s "$DEST/shc.exe") bytes)"
    else
        echo "shc.exe      : missing (run without --check)"
    fi
    local rc=0
    if command -v wine >/dev/null 2>&1; then
        echo "runtime      : $(wine --version 2>/dev/null | head -1)"
        if wine32_probe; then
            echo "32-bit PE    : runs (probe: wine cmd /c echo)"
        else
            echo "32-bit PE    : FAILS -> this wine cannot start a 32-bit PE."
            echo "               Debian/Ubuntu: sudo dpkg --add-architecture i386"
            echo "                              sudo apt install wine32:i386"
            echo "               Arch:         sudo pacman -S wine (WoW64 build)"
            rc=1
        fi
    else
        echo "runtime      : MISSING -> install wine (see docs/TOOLCHAIN.md)"
        rc=1
    fi
    return "$rc"
}

if [[ "${1:-}" == "--check" ]]; then
    report
    exit $?
fi

mkdir -p "$DEST"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

echo "== fetching $VERSION =="
curl -sSL --max-time 300 -o "$tmp/shc.tar.gz" "$URL"
got="$(sha256sum "$tmp/shc.tar.gz" | cut -d' ' -f1)"
if [[ "$got" != "$SHA256" ]]; then
    echo "error: checksum mismatch for $VERSION" >&2
    echo "  expected $SHA256" >&2
    echo "  got      $got" >&2
    exit 1
fi
echo "checksum OK ($SHA256)"

tar xzf "$tmp/shc.tar.gz" -C "$tmp"
cp -a "$tmp/bin/." "$DEST/"
chmod +x "$DEST"/*.exe 2>/dev/null || true
echo "installed $(ls "$DEST" | wc -l) files into $DEST"
echo
report || true
